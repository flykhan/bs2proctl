// Package hid 是对 Linux hidraw 节点的最小封装，只依赖标准库。
package hid

import (
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// Device 是一个已打开的 hidraw 节点。
type Device struct {
	f    *os.File
	Path string
}

// Find 按 VID/PID 在 sysfs 里查找对应的 hidraw 节点。
func Find(vid, pid uint16) ([]string, error) {
	uevents, err := filepath.Glob("/sys/class/hidraw/hidraw*/device/uevent")
	if err != nil {
		return nil, err
	}
	var nodes []string
	for _, uevent := range uevents {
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
			v, err1 := strconv.ParseUint(parts[1], 16, 32)
			p, err2 := strconv.ParseUint(parts[2], 16, 32)
			if err1 != nil || err2 != nil {
				continue
			}
			if uint16(v) == vid && uint16(p) == pid {
				dir := filepath.Dir(filepath.Dir(uevent))
				nodes = append(nodes, "/dev/"+filepath.Base(dir))
			}
		}
	}
	return nodes, nil
}

// Open 打开一个 hidraw 节点。
func Open(path string) (*Device, error) {
	f, err := os.OpenFile(path, os.O_RDWR, 0)
	if err != nil {
		return nil, fmt.Errorf("打开 %s 失败: %w", path, err)
	}
	return &Device{f: f, Path: path}, nil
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
