// Command bs2pro 是飞智 BS2 Pro 笔记本压风散热器的 Linux 控制工具。
package main

import (
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"log/slog"
	"os"
	"os/signal"
	"strings"
	"syscall"
	"time"

	"github.com/flykhan/bs2proctl/internal/bs2pro"
	"github.com/flykhan/bs2proctl/internal/daemon"
	"github.com/flykhan/bs2proctl/internal/hid"
	"github.com/flykhan/bs2proctl/internal/proto"
	"github.com/flykhan/bs2proctl/internal/sensor"
)

const version = "0.2.0"

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "错误:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) == 0 {
		usage()
		return nil
	}
	cmd, rest := args[0], args[1:]
	switch cmd {
	case "-h", "--help", "help":
		usage()
		return nil
	case "-v", "--version", "version":
		fmt.Println("bs2pro", version)
		return nil
	case "auto":
		return cmdAuto(rest)
	case "sensors":
		return cmdSensors(rest)
	}

	fs := flag.NewFlagSet(cmd, flag.ContinueOnError)
	devPath := fs.String("dev", "", "hidraw 节点，默认自动探测")
	busFlag := fs.String("bus", "auto", "连接方式：auto / usb / bt")
	jsonOut := fs.Bool("json", false, "以 JSON 输出")
	timeout := fs.Duration("timeout", bs2pro.DefaultTimeout, "单次查询超时")
	if err := fs.Parse(reorderArgs(rest)); err != nil {
		return err
	}

	dev, err := openDevice(*devPath, *busFlag)
	if err != nil {
		return err
	}
	defer dev.Close()

	switch cmd {
	case "info":
		return cmdInfo(dev, *jsonOut)
	case "status":
		return cmdStatus(dev, *jsonOut)
	case "gear":
		if len(fs.Args()) != 1 {
			return errors.New("用法: bs2pro gear <1-4>")
		}
		return cmdGear(dev, fs.Args()[0])
	case "rpm":
		if len(fs.Args()) != 1 {
			return errors.New("用法: bs2pro rpm <RPM>")
		}
		return cmdRPM(dev, fs.Args()[0])
	case "rpm-exit":
		return cmdRPMExit(dev)
	case "rgb":
		return cmdSwitch(fs.Args(), func(on bool) error { return dev.SetRGB(on) }, "灯效")
	case "light":
		return cmdSwitch(fs.Args(), func(on bool) error { return dev.SetGearLight(on) }, "档位灯")
	case "monitor":
		return cmdMonitor(dev, *timeout)
	}
	return fmt.Errorf("未知命令 %q", cmd)
}

func usage() {
	fmt.Print(`bs2pro —— 飞智 BS2 Pro 散热器 Linux 控制工具

用法:
  bs2pro <命令> [参数]

命令:
  info                读取固件版本 / 设备标识 / 能力等级
  status              读取工作状态 / 转速 / 档位表 / 灯效
  gear <1-4>          切换固定档位
  rpm <RPM>           进入实时转速模式并设定目标转速
  rpm-exit            退出实时转速模式
  auto                按 CPU 温度自动调速（前台运行）
  monitor             持续打印设备状态上报
  rgb <on|off>        灯效开关
  light <on|off>      档位灯开关
  sensors             列出可用的 CPU 温度传感器

选项:
  --dev <路径>        指定 hidraw 节点
  --bus <auto|usb|bt> 强制连接方式（默认自动识别）
  --json              以 JSON 输出
  --timeout <时长>    单次查询超时（默认 1.5s）

示例:
  bs2pro status
  bs2pro gear 3
  bs2pro rpm 2800
  bs2pro auto --curve "35:0,45:1700,55:2400,65:3000,75:4000"
`)
}

// valueFlags 是需要取值的选项。reorderArgs 靠它区分「选项的值」和位置参数。
var valueFlags = map[string]bool{
	"dev": true, "bus": true, "timeout": true,
	"curve": true, "interval": true, "hysteresis": true,
}

// reorderArgs 把选项及其取值移到位置参数之前。
//
// Go 的 flag 包遇到第一个非选项参数就停止解析，于是
// "bs2pro gear 3 --dev /dev/hidraw5" 里的 --dev 会被当成位置参数。
// 这个函数让两种写法都能用。
func reorderArgs(args []string) []string {
	var flags, positional []string
	for i := 0; i < len(args); i++ {
		arg := args[i]
		if !strings.HasPrefix(arg, "-") || arg == "-" {
			positional = append(positional, arg)
			continue
		}
		flags = append(flags, arg)
		name := strings.TrimLeft(arg, "-")
		if strings.ContainsRune(name, '=') {
			continue
		}
		if valueFlags[name] && i+1 < len(args) {
			i++
			flags = append(flags, args[i])
		}
	}
	return append(flags, positional...)
}

func openDevice(devPath, busFlag string) (*bs2pro.Device, error) {
	path, bus := devPath, hid.BusUnknown

	// 先解析 --bus，因为它也影响节点选择。
	wantBus := hid.BusUnknown
	switch strings.ToLower(busFlag) {
	case "", "auto":
	case "usb":
		wantBus = hid.BusUSB
	case "bt", "bluetooth", "ble":
		wantBus = hid.BusBluetooth
	default:
		return nil, fmt.Errorf("未知的 --bus 值 %q（可用：auto / usb / bt）", busFlag)
	}

	if path == "" {
		nodes, err := bs2pro.Find()
		if err != nil {
			return nil, err
		}
		var chosen *hid.Node
		for i := range nodes {
			if wantBus != hid.BusUnknown && nodes[i].Bus != wantBus {
				continue
			}
			chosen = &nodes[i]
			break
		}
		if chosen == nil {
			return nil, errors.New("没有找到飞智 BS2 Pro\n" +
				"请确认设备已连接（USB 或蓝牙配对），并已安装 udev 规则（见 README）")
		}
		path, bus = chosen.Path, chosen.Bus
		if len(nodes) > 1 {
			fmt.Fprintf(os.Stderr, "发现多个节点，使用 %s（%s）\n", path, bus)
		}
	} else {
		bus = hid.DetectBus(path)
	}

	if wantBus != hid.BusUnknown {
		bus = wantBus
	}

	return bs2pro.Open(path, bus)
}

func cmdInfo(dev *bs2pro.Device, jsonOut bool) error {
	fw, err := dev.FirmwareVersion()
	if err != nil {
		return err
	}
	id, _ := dev.DeviceID()
	tier, _ := dev.Capability()
	maxGear := proto.MaxGearForFixedGear(tier)

	if jsonOut {
		return printJSON(map[string]any{
			"firmware": fw, "deviceId": id, "capabilityTier": tier,
			"maxFixedGear": maxGear,
		})
	}
	fmt.Printf("固件版本     %s\n", fw)
	fmt.Printf("设备标识     %s\n", id)
	fmt.Printf("能力等级     %d\n", tier)
	fmt.Printf("固定档位上限 %d 档\n", maxGear)
	return nil
}

func cmdStatus(dev *bs2pro.Device, jsonOut bool) error {
	mode, err := dev.WorkMode()
	if err != nil {
		return err
	}
	current, target, err := dev.RPMState()
	if err != nil {
		return err
	}
	table, _ := dev.GearTable()
	rgb, _ := dev.RGBStatus()

	if jsonOut {
		return printJSON(map[string]any{
			"workMode":     mode,
			"workModeName": proto.WorkStateName(mode),
			"currentRpm":   current,
			"targetRpm":    target,
			"gearTable":    table,
			"rgb":          rgb,
		})
	}
	fmt.Printf("工作状态     %s\n", proto.WorkStateName(mode))
	fmt.Printf("转速         实测 %d RPM，目标 %d RPM\n", current, target)
	fmt.Printf("档位表       静音 %d，标准 %d，性能 %d，极速 %d\n",
		table[0], table[1], table[2], table[3])
	fmt.Printf("灯效         %s\n", onOff(rgb))
	return nil
}

func cmdGear(dev *bs2pro.Device, arg string) error {
	var gear int
	if _, err := fmt.Sscanf(arg, "%d", &gear); err != nil {
		return fmt.Errorf("档位必须是 1..4，收到 %q", arg)
	}
	if err := dev.SetFixedGear(gear); err != nil {
		return err
	}
	mode, _ := queryWorkMode(dev)
	_, target, _ := dev.RPMState()
	fmt.Printf("已切到 %s（%d 档）\n", proto.GearName(gear), gear)
	fmt.Printf("工作状态     %s\n", proto.WorkStateName(mode))
	fmt.Printf("目标转速     %d RPM\n", target)
	return nil
}

// queryWorkMode 在档位切换后查询工作状态。
//
// 固件刚处理完 0x08 时会丢弃紧跟着到达的 0x25（实测：0x08 之后立刻发 0x25
// 完全不应答，间隔 50ms 以上才正常），所以这里必须等一会儿再问，并且重试。
func queryWorkMode(dev *bs2pro.Device) (byte, error) {
	var lastErr error
	for range 4 {
		time.Sleep(120 * time.Millisecond)
		mode, err := dev.WorkMode()
		if err == nil && mode != 0 {
			return mode, nil
		}
		if err != nil {
			lastErr = err
		}
	}
	if lastErr != nil {
		return 0, lastErr
	}
	return 0, errors.New("工作状态查询没有有效应答")
}

func cmdRPM(dev *bs2pro.Device, arg string) error {
	var rpm int
	if _, err := fmt.Sscanf(arg, "%d", &rpm); err != nil {
		return fmt.Errorf("转速必须是数字，收到 %q", arg)
	}
	if err := dev.EnterRealtime(); err != nil {
		return err
	}
	time.Sleep(100 * time.Millisecond)
	if err := dev.SetRealtimeRPM(rpm); err != nil {
		return err
	}
	time.Sleep(200 * time.Millisecond)
	current, target, _ := dev.RPMState()
	fmt.Printf("已进入实时转速模式，目标 %d RPM\n", rpm)
	fmt.Printf("转速         实测 %d RPM，目标 %d RPM\n", current, target)
	return nil
}

func cmdRPMExit(dev *bs2pro.Device) error {
	if err := dev.ExitRealtime(); err != nil {
		return err
	}
	mode, _ := queryWorkMode(dev)
	fmt.Printf("已退出实时转速模式，当前 %s\n", proto.WorkStateName(mode))
	return nil
}

func cmdSwitch(args []string, apply func(bool) error, label string) error {
	if len(args) != 1 || (args[0] != "on" && args[0] != "off") {
		return fmt.Errorf("用法: bs2pro %s <on|off>", label)
	}
	on := args[0] == "on"
	if err := apply(on); err != nil {
		return err
	}
	state := "关闭"
	if on {
		state = "开启"
	}
	fmt.Printf("%s已%s\n", label, state)
	return nil
}

func cmdMonitor(dev *bs2pro.Device, timeout time.Duration) error {
	fmt.Println("监听设备状态上报，Ctrl-C 退出…")
	for {
		frames, err := dev.Notifications(timeout)
		if err != nil {
			return err
		}
		for _, f := range frames {
			if f.Command != proto.CmdStatusNotify {
				continue
			}
			st, ok := proto.ParseStatus(f.Payload)
			if !ok {
				continue
			}
			mode := "手动/固定"
			if st.IsRealtimeMode() {
				mode = "自动/实时"
			}
			fmt.Printf("[%s] 模式=%s 档位=%s 实测=%d RPM 目标=%d RPM\n",
				time.Now().Format("15:04:05"), mode,
				proto.GearName(proto.SelectedGear(st.GearSetting)),
				st.CurrentRPM, st.TargetRPM)
		}
	}
}

func cmdAuto(args []string) error {
	fs := flag.NewFlagSet("auto", flag.ContinueOnError)
	devPath := fs.String("dev", "", "hidraw 节点，默认自动探测")
	curve := fs.String("curve", "", "温度曲线，如 35:0,45:1700,55:2400")
	interval := fs.Duration("interval", 5*time.Second, "轮询间隔")
	hysteresis := fs.Int("hysteresis", 100, "转速死区（RPM）")
	if err := fs.Parse(args); err != nil {
		return err
	}

	cfg := daemon.DefaultConfig()
	cfg.PollInterval = *interval
	cfg.HysteresisRPM = *hysteresis
	if *curve != "" {
		parsed, err := daemon.ParseCurve(*curve)
		if err != nil {
			return err
		}
		cfg.Curve = parsed
	}

	logger := slog.New(slog.NewTextHandler(os.Stderr, &slog.HandlerOptions{Level: slog.LevelInfo}))
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	var open func() (*bs2pro.Device, error)
	if *devPath != "" {
		open = func() (*bs2pro.Device, error) {
			return bs2pro.Open(*devPath, hid.DetectBus(*devPath))
		}
	}
	return daemon.New(cfg, logger, open, nil).Run(ctx)
}

func cmdSensors(args []string) error {
	fs := flag.NewFlagSet("sensors", flag.ContinueOnError)
	jsonOut := fs.Bool("json", false, "以 JSON 输出")
	if err := fs.Parse(args); err != nil {
		return err
	}
	readings, err := sensor.Candidates()
	if err != nil {
		return err
	}
	if *jsonOut {
		type item struct {
			Label string  `json:"label"`
			Path  string  `json:"path"`
			TempC float64 `json:"tempC"`
		}
		items := make([]item, 0, len(readings))
		for _, r := range readings {
			items = append(items, item{r.Label, r.Path, float64(r.MilliC) / 1000})
		}
		return printJSON(items)
	}
	for i, r := range readings {
		mark := " "
		if i == 0 {
			mark = "*"
		}
		fmt.Printf("%s %-28s %6.1f℃  %s\n", mark, r.Label, float64(r.MilliC)/1000, r.Path)
	}
	return nil
}

func printJSON(v any) error {
	enc := json.NewEncoder(os.Stdout)
	enc.SetIndent("", "  ")
	return enc.Encode(v)
}

func onOff(b bool) string {
	if b {
		return "开启"
	}
	return "关闭"
}

var _ = strings.TrimSpace
