// Package bs2pro 提供飞智 BS2 Pro 笔记本压风散热器的高层控制接口。
//
// 设备通过 USB HID（hidraw）通信，无需 root，配合 udev 规则即可让普通
// 用户访问。协议细节见 internal/proto。
package bs2pro

import (
	"fmt"
	"strings"
	"time"

	"github.com/flykhan/bs2proctl/internal/hid"
	"github.com/flykhan/bs2proctl/internal/proto"
)

const (
	// VendorID / ProductID 是 BS2 Pro 的 USB 标识。
	VendorID  uint16 = 0x37D7
	ProductID uint16 = 0x1002

	// DefaultTimeout 是单次查询的默认超时。
	DefaultTimeout = 1500 * time.Millisecond
)

// Device 是一台已连接的 BS2 Pro。
type Device struct {
	hid     *hid.Device
	Tier    int
	HasTier bool
}

// Find 返回系统里所有可用的 BS2 Pro 节点，USB 排在蓝牙前面。
func Find() ([]hid.Node, error) { return hid.Find(VendorID, ProductID) }

// Open 打开设备并顺带读取能力等级。
//
// bus 决定用哪种报告格式：USB 是无编号 31 字节，蓝牙是 Report ID 0x02 + 24 字节。
func Open(path string, bus hid.BusType) (*Device, error) {
	h, err := hid.Open(path, bus)
	if err != nil {
		return nil, err
	}
	d := &Device{hid: h}
	if tier, err := d.Capability(); err == nil {
		d.Tier, d.HasTier = tier, true
	}
	return d, nil
}

// Close 关闭设备。
func (d *Device) Close() error { return d.hid.Close() }

// Path 返回设备节点路径。
func (d *Device) Path() string { return d.hid.Path }

// Bus 返回设备所在的总线（USB 或蓝牙）。
func (d *Device) Bus() hid.BusType { return d.hid.Bus }

// Send 发送一条命令。
func (d *Device) Send(cmd byte, payload ...byte) error {
	frame := proto.Build(cmd, payload...)
	var (
		report []byte
		err    error
	)
	if d.hid.Bus == hid.BusBluetooth {
		report, err = proto.ReportBT(frame)
	} else {
		report, err = proto.Report(frame)
	}
	if err != nil {
		return err
	}
	return d.hid.Write(report)
}

// Query 发送查询命令，等待同命令号且校验通过的应答帧。
// 期间收到的其它帧（例如 0xEF 状态上报）会被丢弃。
func (d *Device) Query(cmd byte, timeout time.Duration) ([]byte, error) {
	if timeout <= 0 {
		timeout = DefaultTimeout
	}
	if err := d.Send(cmd); err != nil {
		return nil, err
	}
	deadline := time.Now().Add(timeout)
	for {
		remaining := time.Until(deadline)
		if remaining <= 0 {
			return nil, fmt.Errorf("等待命令 0x%02X 的应答超时", cmd)
		}
		frames, err := d.Notifications(remaining)
		if err != nil {
			return nil, err
		}
		for _, f := range frames {
			if f.Command == cmd && f.ChecksumOK {
				return f.Payload, nil
			}
		}
	}
}

// Notifications 读取设备上报告，超时返回空切片。
func (d *Device) Notifications(timeout time.Duration) ([]proto.Frame, error) {
	chunk, err := d.hid.Read(timeout)
	if err != nil || chunk == nil {
		return nil, err
	}
	return proto.Parse(chunk), nil
}

// FirmwareVersion 返回固件版本，形如 "0.0.3.5"。
func (d *Device) FirmwareVersion() (string, error) {
	p, err := d.Query(proto.CmdQueryFirmwareVersion, 0)
	if err != nil {
		return "", err
	}
	if len(p) < 4 {
		return "", fmt.Errorf("固件版本应答过短: % X", p)
	}
	return fmt.Sprintf("%d.%d.%d.%d", p[0], p[1], p[2], p[3]), nil
}

// DeviceID 返回 6 字节设备标识，形如 "0F:6C:66:E5:66:E4"。
func (d *Device) DeviceID() (string, error) {
	p, err := d.Query(proto.CmdQueryDeviceID, 0)
	if err != nil {
		return "", err
	}
	if len(p) < 6 {
		return "", fmt.Errorf("设备标识应答过短: % X", p)
	}
	parts := make([]string, 6)
	for i := range 6 {
		parts[i] = fmt.Sprintf("%02X", p[i])
	}
	return strings.Join(parts, ":"), nil
}

// Capability 返回控制器能力等级（0x07）。
func (d *Device) Capability() (int, error) {
	p, err := d.Query(proto.CmdQueryCapability, 0)
	if err != nil {
		return 0, err
	}
	if len(p) < 1 {
		return 0, fmt.Errorf("能力等级应答过短: % X", p)
	}
	return int(p[0]), nil
}

// WorkMode 返回 0x25 的工作状态字节。
func (d *Device) WorkMode() (byte, error) {
	p, err := d.Query(proto.CmdQueryWorkMode, 0)
	if err != nil {
		return 0, err
	}
	if len(p) < 1 {
		return 0, fmt.Errorf("工作状态应答过短: % X", p)
	}
	return p[0], nil
}

// RPMState 返回实测转速与目标转速。
func (d *Device) RPMState() (current, target int, err error) {
	p, err := d.Query(proto.CmdQueryRPMState, 0)
	if err != nil {
		return 0, 0, err
	}
	if len(p) < 4 {
		return 0, 0, fmt.Errorf("转速应答过短: % X", p)
	}
	return int(uint16(p[0]) | uint16(p[1])<<8), int(uint16(p[2]) | uint16(p[3])<<8), nil
}

// GearTable 返回四个档位的 RPM。
func (d *Device) GearTable() ([4]int, error) {
	var table [4]int
	p, err := d.Query(proto.CmdQueryGearTable, 0)
	if err != nil {
		return table, err
	}
	if len(p) < 8 {
		return table, fmt.Errorf("档位表应答过短: % X", p)
	}
	for i := range 4 {
		table[i] = int(uint16(p[i*2]) | uint16(p[i*2+1])<<8)
	}
	return table, nil
}

// RGBStatus 返回灯效是否开启。
func (d *Device) RGBStatus() (bool, error) {
	p, err := d.Query(proto.CmdRGBStatus, 0)
	if err != nil {
		return false, err
	}
	if len(p) < 1 {
		return false, fmt.Errorf("灯效应答过短: % X", p)
	}
	return p[0] != 0, nil
}

// SetFixedGear 切换到固定档位（1..4）。
//
// 固件会忽略超出能力等级允许范围的档位，但仍然回 ACK，所以这里先做自检，
// 避免用户以为设置成功了。
func (d *Device) SetFixedGear(gear int) error {
	if gear < 1 || gear > 4 {
		return fmt.Errorf("档位必须是 1..4，收到 %d", gear)
	}
	if d.HasTier {
		if max := proto.MaxGearForFixedGear(d.Tier); gear > max {
			return fmt.Errorf("控制器能力等级 %d 最高只支持 %d 档，%d 档会被固件忽略", d.Tier, max, gear)
		}
	}
	return d.Send(proto.CmdSetFixedGear, byte(gear))
}

// EnterRealtime 进入实时转速模式。
func (d *Device) EnterRealtime() error { return d.Send(proto.CmdEnterRealtime) }

// ExitRealtime 退出实时转速模式。
func (d *Device) ExitRealtime() error { return d.Send(proto.CmdExitRealtime) }

// SetRealtimeRPM 设定实时转速模式下的目标转速。
func (d *Device) SetRealtimeRPM(rpm int) error {
	if rpm < 0 || rpm > 0xFFFF {
		return fmt.Errorf("转速必须在 0..65535 之间，收到 %d", rpm)
	}
	return d.Send(proto.CmdSetRealtimeRPM, byte(rpm), byte(rpm>>8))
}

// SetRGB 开关灯效。
func (d *Device) SetRGB(on bool) error {
	if on {
		return d.Send(proto.CmdRGBEnable, 1)
	}
	return d.Send(proto.CmdRGBEnable, 0)
}

// SetGearLight 开关档位灯。
func (d *Device) SetGearLight(on bool) error {
	if on {
		return d.Send(proto.CmdGearLight, 1)
	}
	return d.Send(proto.CmdGearLight, 0)
}
