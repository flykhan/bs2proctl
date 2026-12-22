// Package hid 是对 Linux hidraw 节点的最小封装，只依赖标准库。
package hid

import (
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// BusType 是 hidraw 节点所在的总线。
type BusType int

const (
	BusUnknown BusType = iota
	BusUSB
	BusBluetooth
)

func (b BusType) String() string {
	switch b {
	case BusUSB:
		return "USB"
	case BusBluetooth:
		return "蓝牙"
	}
	return "未知"
}

// Device 是一个已打开的 hidraw 节点。
type Device struct {
	f    *os.File
	Path string
	Bus  BusType
}

// Node 是一个候选的 hidraw 节点。
type Node struct {
	Path string
	Bus  BusType
	VID  uint16
	PID  uint16
}

// Find 按 VID/PID 在 sysfs 里查找对应的 hidraw 节点。
//
// 蓝牙 HID 设备不报 VID/PID（HID_ID 里都是 0），所以蓝牙节点靠总线类型
// 0x0005 识别。USB 节点排在前面，因为延迟更低、也不受蓝牙重连影响。
func Find(vid, pid uint16) ([]Node, error) {
	uevents, err := filepath.Glob("/sys/class/hidraw/hidraw*/device/uevent")
	if err != nil {
		return nil, err
	}
	var nodes []Node
	for _, uevent := range uevents {
		data, err := os.ReadFile(uevent)
		if err != nil {
			continue
		}
		var node Node
		matched := false
		for _, line := range strings.Split(string(data), "\n") {
			if !strings.HasPrefix(line, "HID_ID=") {
				continue
			}
			parts := strings.Split(strings.TrimPrefix(line, "HID_ID="), ":")
			if len(parts) != 3 {
				continue
			}
			bus, err0 := strconv.ParseUint(parts[0], 16, 32)
			v, err1 := strconv.ParseUint(parts[1], 16, 32)
			p, err2 := strconv.ParseUint(parts[2], 16, 32)
			if err0 != nil || err1 != nil || err2 != nil {
				continue
			}
			switch {
			case bus == 0x0005:
				node.Bus = BusBluetooth
				matched = true
			case uint16(v) == vid && uint16(p) == pid:
				node.Bus = BusUSB
				node.VID, node.PID = uint16(v), uint16(p)
				matched = true
			}
		}
		if matched {
			dir := filepath.Dir(filepath.Dir(uevent))
			node.Path = "/dev/" + filepath.Base(dir)
			nodes = append(nodes, node)
		}
	}
	sort.SliceStable(nodes, func(i, j int) bool {
		return nodes[i].Bus == BusUSB && nodes[j].Bus != BusUSB
	})
	return nodes, nil
}

// Open 打开一个 hidraw 节点。
func Open(path string, bus BusType) (*Device, error) {
	f, err := os.OpenFile(path, os.O_RDWR, 0)
	if err != nil {
		return nil, fmt.Errorf("打开 %s 失败: %w", path, err)
	}
	return &Device{f: f, Path: path, Bus: bus}, nil
}

// DetectBus 扫描 sysfs，找出指定 hidraw 节点所在的总线。
// 找不到返回 BusUnknown（此时按 USB 格式处理）。
func DetectBus(path string) BusType {
	uevents, err := filepath.Glob("/sys/class/hidraw/hidraw*/device/uevent")
	if err != nil {
		return BusUnknown
	}
	for _, uevent := range uevents {
		dir := filepath.Dir(filepath.Dir(uevent))
		if "/dev/"+filepath.Base(dir) != path {
			continue
		}
		data, err := os.ReadFile(uevent)
		if err != nil {
			continue
		}
		for _, line := range strings.Split(string(data), "\n") {
			if !strings.HasPrefix(line, "HID_ID=") {
				continue
			}
			parts := strings.Split(strings.TrimPrefix(line, "HID_ID="), ":")
			if len(parts) != 3 {
				continue
			}
			bus, err := strconv.ParseUint(parts[0], 16, 32)
			if err != nil {
				continue
			}
			switch bus {
			case 0x0005:
				return BusBluetooth
			case 0x0003:
				return BusUSB
			}
		}
	}
	return BusUnknown
}

// Close 关闭设备。
func (d *Device) Close() error { return d.f.Close() }

// Write 写入一个完整的输出报告。
func (d *Device) Write(report []byte) error {
	n, err := d.f.Write(report)
	if err != nil {
		return err
	}
	if n != len(report) {
		return fmt.Errorf("hid: 只写入 %d/%d 字节", n, len(report))
	}
	return nil
}

// Read 读取一个输入报告。timeout > 0 时带超时，超时返回 (nil, nil)。
func (d *Device) Read(timeout time.Duration) ([]byte, error) {
	fd := int(d.f.Fd())
	if timeout > 0 {
		var rset syscall.FdSet
		rset.Bits[fd/64] |= 1 << (uint(fd) % 64)
		tv := syscall.NsecToTimeval(timeout.Nanoseconds())
		n, err := syscall.Select(fd+1, &rset, nil, nil, &tv)
		if err != nil {
			if err == syscall.EINTR {
				return nil, nil
			}
			return nil, err
		}
		if n == 0 {
			return nil, nil
		}
	}
	buf := make([]byte, 4096)
	n, err := d.f.Read(buf)
	if err != nil {
		if err == syscall.EAGAIN {
			return nil, nil
		}
		return nil, err
	}
	return buf[:n], nil
}
