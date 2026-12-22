package proto

import (
	"encoding/binary"
	"fmt"
)

// 命令字。含义逆向自 THRM 项目（github.com/TIANLI0/THRM），
// 并在 BS2 Pro 真机（固件 0.0.3.5）上逐条验证。
const (
	CmdQueryFirmwareVersion byte = 0x01 // 查询固件版本
	CmdQueryConfigState     byte = 0x02 // 查询初始化状态
	CmdInitializeController byte = 0x03 // 初始化控制器并选中 1 档
	CmdQueryDeviceID        byte = 0x04 // 查询 6 字节设备标识
	CmdQueryCapability      byte = 0x07 // 查询控制器能力等级
	CmdSetFixedGear         byte = 0x08 // 设置固定档位
	CmdQueryRuntimeProfile  byte = 0x09 // 查询运行配置字节
	CmdSetRealtimeRPM       byte = 0x21 // 设置实时目标转速
	CmdQueryRPMState        byte = 0x22 // 查询实测/目标转速
	CmdEnterRealtime        byte = 0x23 // 进入实时转速模式
	CmdExitRealtime         byte = 0x24 // 退出实时转速模式
	CmdQueryWorkMode        byte = 0x25 // 查询工作状态与当前档位
	CmdSetGearRPM           byte = 0x26 // 设置某个档位的 RPM
	CmdQueryGearTable       byte = 0x27 // 查询四档 RPM 表
	CmdRGBStatus            byte = 0x45 // 查询灯效开关
	CmdRGBEnable            byte = 0x46 // 灯效开关
	CmdGearLight            byte = 0x48 // 档位灯开关
	CmdStatusNotify         byte = 0xEF // 设备主动上报的状态
)

// GearName 返回档位的中文名。
func GearName(gear int) string {
	switch gear {
	case 1:
		return "静音"
	case 2:
		return "标准"
	case 3:
		return "性能"
	case 4:
		return "极速"
	}
	return "未知"
}

// WorkStateName 把 0x25 的返回值翻译成可读状态。
func WorkStateName(state byte) string {
	switch state {
	case 1, 2, 3, 4:
		return fmt.Sprintf("固定 %d 档（%s）", state, GearName(int(state)))
	case 5:
		return "自动/实时转速"
	}
	return fmt.Sprintf("未知(0x%02X)", state)
}

// MaxGearForFixedGear 返回 0x08 命令真正会生效的最高档位。
//
// 固件会忽略超出能力等级允许范围的档位，但仍然回 ACK，所以主机侧必须先
// 自检。tier 来自 0x07 查询结果。
func MaxGearForFixedGear(tier int) int {
	if tier == 1 {
		return 3
	}
	return 4
}

// MaxGearForGearRPM 返回 0x26 命令真正会生效的最高档位。
func MaxGearForGearRPM(tier int) int {
	switch tier {
	case 1:
		return 2
	case 2:
		return 3
	default:
		return 4
	}
}

// Status 是 0xEF 状态上报解析后的结果。
type Status struct {
	GearSetting byte
	Mode        byte
	Reserved    byte
	CurrentRPM  int
	TargetRPM   int
	Extra       []byte
}

// ParseStatus 解析 0xEF 状态上报的负载。
func ParseStatus(payload []byte) (Status, bool) {
	if len(payload) < 7 {
		return Status{}, false
	}
	return Status{
		GearSetting: payload[0],
		Mode:        payload[1],
		Reserved:    payload[2],
		CurrentRPM:  int(binary.LittleEndian.Uint16(payload[3:5])),
		TargetRPM:   int(binary.LittleEndian.Uint16(payload[5:7])),
		Extra:       payload[7:],
	}, true
}

// SelectedGear 从状态上报的档位字节里解出 1..4 的档位号，0 表示未知。
//
// 实测固件 0.0.3.5 的编码是低 4 位 = (档位-1)*2，即 0x0/0x2/0x4/0x6 分别
// 对应 1/2/3/4 档；高 4 位是能力相关的位域，本机实测恒为 0xB。
func SelectedGear(gearSetting byte) int {
	switch gearSetting & 0x0F {
	case 0x0:
		return 1
	case 0x2:
		return 2
	case 0x4:
		return 3
	case 0x6:
		return 4
	}
	return 0
}

// IsRealtimeMode 判断状态上报是否处于实时转速模式。
func (s Status) IsRealtimeMode() bool { return s.Mode&0x01 != 0 }
