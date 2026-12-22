// Package sensor 从 sysfs 读取 CPU 温度。
//
// 优先使用 hwmon 的 coretemp / k10temp / zenpower 的 Package 或 Tdie 通道，
// 退化到任意 hwmon 温度通道，最后退化到 thermal_zone。
package sensor

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
)

// ErrNoSensor 表示找不到任何 CPU 温度传感器。
var ErrNoSensor = errors.New("没有找到 CPU 温度传感器")

// Reading 是一个温度读数，单位为毫摄氏度。
type Reading struct {
	Label  string
	Path   string
	MilliC int
}

// Candidates 返回所有候选温度通道，按优先级排序（越靠前越可信）。
func Candidates() ([]Reading, error) {
	var out []Reading

	hwmons, _ := filepath.Glob("/sys/class/hwmon/hwmon*")
	for _, hwmon := range hwmons {
		name := readTrimmed(filepath.Join(hwmon, "name"))
		inputs, _ := filepath.Glob(filepath.Join(hwmon, "temp*_input"))
		sort.Strings(inputs)
		for _, input := range inputs {
			milli, err := readMilliC(input)
			if err != nil {
				continue
			}
			base := strings.TrimSuffix(filepath.Base(input), "_input")
			label := readTrimmed(filepath.Join(hwmon, base+"_label"))
			if label == "" {
				label = name + "/" + base
			}
			out = append(out, Reading{Label: label, Path: input, MilliC: milli})
		}
	}

	zones, _ := filepath.Glob("/sys/class/thermal/thermal_zone*")
	for _, zone := range zones {
		kind := readTrimmed(filepath.Join(zone, "type"))
		if kind == "" {
			continue
		}
		milli, err := readMilliC(filepath.Join(zone, "temp"))
		if err != nil {
			continue
		}
		out = append(out, Reading{Label: kind, Path: zone, MilliC: milli})
	}

	if len(out) == 0 {
		return nil, ErrNoSensor
	}
	sort.SliceStable(out, func(i, j int) bool {
		return priority(out[i].Label) > priority(out[j].Label)
	})
	return out, nil
}

// CPUTemp 返回当前 CPU 温度（摄氏度）。
func CPUTemp() (float64, error) {
	readings, err := Candidates()
	if err != nil {
		return 0, err
	}
	return float64(readings[0].MilliC) / 1000.0, nil
}

// priority 给传感器标签打分，分数越高越优先。
func priority(label string) int {
	l := strings.ToLower(label)
	switch {
	case strings.Contains(l, "package"):
		return 100
	case strings.Contains(l, "tdie"), strings.Contains(l, "tdctl"):
		return 90
	case strings.Contains(l, "coretemp"), strings.Contains(l, "k10temp"),
		strings.Contains(l, "zenpower"), strings.Contains(l, "cpu"):
		return 80
	case strings.Contains(l, "x86_pkg_temp"):
		return 70
	case strings.Contains(l, "acpitz"):
		return 10
	}
	return 50
}

func readTrimmed(path string) string {
	data, err := os.ReadFile(path)
	if err != nil {
		return ""
	}
	return strings.TrimSpace(string(data))
}

func readMilliC(path string) (int, error) {
	raw := readTrimmed(path)
	if raw == "" {
		return 0, fmt.Errorf("sensor: %s 为空", path)
	}
	value, err := strconv.Atoi(raw)
	if err != nil {
		return 0, fmt.Errorf("sensor: %s 不是整数: %w", path, err)
	}
	// 有些平台直接给摄氏度，有些给毫摄氏度。
	if value < 1000 {
		value *= 1000
	}
	return value, nil
}
