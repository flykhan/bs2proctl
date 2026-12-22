// Package daemon 实现基于 CPU 温度的自动风扇曲线。
package daemon

import (
	"context"
	"errors"
	"fmt"
	"log/slog"
	"math"
	"os"
	"strings"
	"time"

	"github.com/flykhan/bs2proctl/internal/bs2pro"
	"github.com/flykhan/bs2proctl/internal/sensor"
)

// Point 是曲线上的一个控制点：温度（℃）→ 转速（RPM）。
type Point struct {
	TempC float64
	RPM   int
}

// DefaultCurve 是出厂曲线，对齐 BS2 Pro 的四档转速表。
var DefaultCurve = []Point{
	{TempC: 35, RPM: 0},
	{TempC: 45, RPM: 1700},
	{TempC: 55, RPM: 2400},
	{TempC: 65, RPM: 3000},
	{TempC: 75, RPM: 4000},
	{TempC: 90, RPM: 4000},
}

// Config 是守护进程的配置。
type Config struct {
	Curve        []Point
	PollInterval time.Duration
	// HysteresisRPM 是触发一次写入所需的最小转速变化，避免频繁抖动。
	HysteresisRPM int
	// ResumeTimeout 是设备掉线后的重连轮询间隔。
	ResumeTimeout time.Duration
}

// DefaultConfig 返回默认配置。
func DefaultConfig() Config {
	return Config{
		Curve:         DefaultCurve,
		PollInterval:  5 * time.Second,
		HysteresisRPM: 100,
		ResumeTimeout: 5 * time.Second,
	}
}

// RPMForTemp 用线性插值把温度映射成目标转速。
func RPMForTemp(curve []Point, tempC float64) int {
	if len(curve) == 0 {
		return 0
	}
	if tempC <= curve[0].TempC {
		return curve[0].RPM
	}
	last := curve[len(curve)-1]
	if tempC >= last.TempC {
		return last.RPM
	}
	for i := 1; i < len(curve); i++ {
		if tempC > curve[i].TempC {
			continue
		}
		lo, hi := curve[i-1], curve[i]
		if hi.TempC == lo.TempC {
			return hi.RPM
		}
		ratio := (tempC - lo.TempC) / (hi.TempC - lo.TempC)
		return int(math.Round(float64(lo.RPM) + ratio*float64(hi.RPM-lo.RPM)))
	}
	return last.RPM
}

// ParseCurve 解析 "35:0,45:1700,55:2400" 形式的曲线。
func ParseCurve(spec string) ([]Point, error) {
	var curve []Point
	for _, part := range strings.Split(spec, ",") {
		part = strings.TrimSpace(part)
		if part == "" {
			continue
		}
		var p Point
		if _, err := fmt.Sscanf(part, "%g:%d", &p.TempC, &p.RPM); err != nil {
			return nil, fmt.Errorf("曲线点 %q 无法解析，格式应为 温度:转速", part)
		}
		curve = append(curve, p)
	}
	if len(curve) < 2 {
		return nil, errors.New("曲线至少需要两个控制点")
	}
	for i := 1; i < len(curve); i++ {
		if curve[i].TempC <= curve[i-1].TempC {
			return nil, errors.New("曲线控制点的温度必须严格递增")
		}
	}
	return curve, nil
}

// Daemon 是自动温控守护进程。
type Daemon struct {
	cfg    Config
	log    *slog.Logger
	open   func() (*bs2pro.Device, error)
	temp   func() (float64, error)
}

// New 创建一个守护进程。open 和 temp 可注入，便于测试。
func New(cfg Config, log *slog.Logger, open func() (*bs2pro.Device, error), temp func() (float64, error)) *Daemon {
	if log == nil {
		log = slog.Default()
	}
	if open == nil {
		open = openFirst
	}
	if temp == nil {
		temp = sensor.CPUTemp
	}
	return &Daemon{cfg: cfg, log: log, open: open, temp: temp}
}

func openFirst() (*bs2pro.Device, error) {
	nodes, err := bs2pro.Find()
	if err != nil {
		return nil, err
	}
	if len(nodes) == 0 {
		return nil, errors.New("没有找到飞智 BS2 Pro（USB 或蓝牙）")
	}
	return bs2pro.Open(nodes[0].Path, nodes[0].Bus)
}

// Run 持续运行，直到 ctx 被取消。
func (d *Daemon) Run(ctx context.Context) error {
	d.log.Info("自动温控启动", "曲线", formatCurve(d.cfg.Curve),
		"轮询", d.cfg.PollInterval, "死区", d.cfg.HysteresisRPM)

	ticker := time.NewTicker(d.cfg.PollInterval)
	defer ticker.Stop()

	var (
		dev      *bs2pro.Device
		current  = -1
		lastTemp float64
	)

	closeDev := func() {
		if dev != nil {
			_ = dev.ExitRealtime()
			_ = dev.Close()
			dev = nil
		}
	}
	defer closeDev()

	for {
		if dev == nil {
			var err error
			dev, err = d.open()
			if err != nil {
				d.log.Warn("设备不可用，稍后重试", "错误", err)
				if !sleepCtx(ctx, d.cfg.ResumeTimeout) {
					return nil
				}
				continue
			}
			if err := dev.EnterRealtime(); err != nil {
				d.log.Error("进入实时转速模式失败", "错误", err)
				closeDev()
				continue
			}
			current = -1
			d.log.Info("设备已连接", "节点", dev.Path())
		}

		temp, err := d.temp()
		if err != nil {
			d.log.Warn("读取温度失败", "错误", err)
		} else {
			lastTemp = temp
			target := RPMForTemp(d.cfg.Curve, temp)
			if current < 0 || abs(target-current) >= d.cfg.HysteresisRPM {
				if err := dev.SetRealtimeRPM(target); err != nil {
					d.log.Error("设置转速失败，尝试重连", "错误", err)
					closeDev()
					continue
				}
				current = target
				d.log.Info("转速已更新", "温度", fmt.Sprintf("%.1f℃", temp), "目标", target)
			}
		}

		select {
		case <-ctx.Done():
			d.log.Info("退出自动温控", "最后温度", fmt.Sprintf("%.1f℃", lastTemp))
			return nil
		case <-ticker.C:
		}
	}
}

func sleepCtx(ctx context.Context, d time.Duration) bool {
	t := time.NewTimer(d)
	defer t.Stop()
	select {
	case <-ctx.Done():
		return false
	case <-t.C:
		return true
	}
}

func abs(v int) int {
	if v < 0 {
		return -v
	}
	return v
}

func formatCurve(curve []Point) string {
	parts := make([]string, 0, len(curve))
	for _, p := range curve {
		parts = append(parts, fmt.Sprintf("%.0f℃→%d", p.TempC, p.RPM))
	}
	return strings.Join(parts, " ")
}

// WriteExampleConfig 输出一份示例配置。
func WriteExampleConfig() string {
	return strings.Join([]string{
		"# bs2proctl 自动温控配置示例",
		"# 曲线格式：温度:转速，用逗号分隔，温度必须递增",
		"curve = " + curveString(DefaultCurve),
		"poll_interval = 5s",
		"hysteresis_rpm = 100",
		"",
	}, "\n")
}

func curveString(curve []Point) string {
	parts := make([]string, 0, len(curve))
	for _, p := range curve {
		parts = append(parts, fmt.Sprintf("%.0f:%d", p.TempC, p.RPM))
	}
	return strings.Join(parts, ",")
}

var _ = os.Getenv
