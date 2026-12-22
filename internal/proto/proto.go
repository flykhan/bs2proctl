// Package proto 实现飞智 BS2 Pro 的 HID 帧协议。
//
// 一帧的结构：
//
//	5A A5 | cmd | len | payload... | checksum
//
// len = 2 + len(payload)，checksum = (cmd + len + sum(payload)) & 0xFF。
//
// 帧本身在 USB 和蓝牙上是完全一样的，区别只在外面包的报告：
//
//   - USB：描述符没有 Report ID 项，是「无编号报告」，输出 31 字节、输入 32 字节。
//     通过 hidraw 写入时前面补一个 0x00 占位报告 ID，内核在发起 USB 传输前会剥掉。
//   - 蓝牙：描述符带 Report ID，输入 0x01、输出 0x02，各 24 字节。
//     写入时第一个字节就是 0x02。
//
// 两种报告格式用错会导致命令全部超时，所以发送方必须知道当前走的是哪条链路。
package proto

import (
	"errors"
	"fmt"
)

const (
	// Magic0 / Magic1 是帧头。
	Magic0 byte = 0x5A
	Magic1 byte = 0xA5

	// OutputDataLen 是 USB 输出报告的数据长度（描述符 Report Count = 31）。
	OutputDataLen = 31
	// InputReportLen 是 USB 输入报告长度（描述符 Report Count = 32）。
	InputReportLen = 32

	// BluetoothOutputDataLen 是蓝牙输出报告的数据长度
	// （蓝牙描述符 Report Count = 24）。
	BluetoothOutputDataLen = 24
	// BluetoothReportID 是蓝牙输出报告使用的报告 ID。
	BluetoothReportID = 0x02
)

// ErrShortFrame 表示字节流里没有完整的帧。
var ErrShortFrame = errors.New("proto: 帧不完整")

// Frame 是一帧解析后的协议帧。
type Frame struct {
	Command    byte
	Payload    []byte
	Checksum   byte
	ChecksumOK bool
	Raw        []byte
}

// Checksum 计算校验和。
func Checksum(cmd byte, payload []byte) byte {
	sum := uint16(cmd) + uint16(2+len(payload))
	for _, b := range payload {
		sum += uint16(b)
	}
	return byte(sum & 0xFF)
}

// Build 组装一帧协议帧。
func Build(cmd byte, payload ...byte) []byte {
	frame := make([]byte, 0, 5+len(payload))
	frame = append(frame, Magic0, Magic1, cmd, byte(2+len(payload)))
	frame = append(frame, payload...)
	frame = append(frame, Checksum(cmd, payload))
	return frame
}

// Report 把协议帧包装成 USB hidraw 可写的输出报告（0x00 报告 ID + 31 字节数据）。
func Report(frame []byte) ([]byte, error) {
	if len(frame) > OutputDataLen {
		return nil, fmt.Errorf("proto: 帧长 %d 超过输出报告容量 %d", len(frame), OutputDataLen)
	}
	report := make([]byte, 1+OutputDataLen)
	copy(report[1:], frame)
	return report, nil
}

// ReportBT 把协议帧包装成蓝牙 hidraw 可写的输出报告（0x02 报告 ID + 24 字节数据）。
func ReportBT(frame []byte) ([]byte, error) {
	if len(frame) > BluetoothOutputDataLen {
		return nil, fmt.Errorf("proto: 帧长 %d 超过蓝牙输出报告容量 %d", len(frame), BluetoothOutputDataLen)
	}
	report := make([]byte, 1+BluetoothOutputDataLen)
	report[0] = BluetoothReportID
	copy(report[1:], frame)
	return report, nil
}

// Parse 从字节流中解析出所有完整帧，跳过噪声字节。
func Parse(buf []byte) []Frame {
	var frames []Frame
	for i := 0; i+4 <= len(buf); {
		if buf[i] != Magic0 || buf[i+1] != Magic1 {
			i++
			continue
		}
		length := int(buf[i+3])
		if length < 2 {
			i++
			continue
		}
		end := i + 2 + length + 1
		if end > len(buf) {
			break
		}
		raw := buf[i:end]
		payload := raw[4 : len(raw)-1]
		frames = append(frames, Frame{
			Command:    raw[2],
			Payload:    payload,
			Checksum:   raw[len(raw)-1],
			ChecksumOK: Checksum(raw[2], payload) == raw[len(raw)-1],
			Raw:        raw,
		})
		i = end
	}
	return frames
}
