package proto

import (
	"bytes"
	"testing"
)

func TestChecksum(t *testing.T) {
	// 真机抓包：查询固件版本 0x01 的帧是 5A A5 01 02 03。
	if got := Checksum(CmdQueryFirmwareVersion, nil); got != 0x03 {
		t.Fatalf("Checksum(0x01) = 0x%02X，期望 0x03", got)
	}
	// 真机抓包：0x08 设置 3 档，应答帧 5A A5 08 03 01 0C。
	if got := Checksum(0x08, []byte{0x01}); got != 0x0C {
		t.Fatalf("Checksum(0x08, 01) = 0x%02X，期望 0x0C", got)
	}
}

func TestBuildMatchesCapture(t *testing.T) {
	got := Build(CmdQueryFirmwareVersion)
	want := []byte{0x5A, 0xA5, 0x01, 0x02, 0x03}
	if !bytes.Equal(got, want) {
		t.Fatalf("Build(0x01) = % X，期望 % X", got, want)
	}
}

func TestReportPadsTo32Bytes(t *testing.T) {
	report, err := Report(Build(CmdQueryFirmwareVersion))
	if err != nil {
		t.Fatal(err)
	}
	if len(report) != 1+OutputDataLen {
		t.Fatalf("报告长度 = %d，期望 %d", len(report), 1+OutputDataLen)
	}
	if report[0] != 0x00 {
		t.Fatalf("报告 ID 占位字节 = 0x%02X，期望 0x00", report[0])
	}
	if !bytes.Equal(report[1:6], []byte{0x5A, 0xA5, 0x01, 0x02, 0x03}) {
		t.Fatalf("帧内容错误: % X", report[1:6])
	}
}

func TestReportRejectsOversizeFrame(t *testing.T) {
	payload := make([]byte, OutputDataLen)
	if _, err := Report(Build(0x01, payload...)); err == nil {
		t.Fatal("超长帧应该被拒绝")
	}
}

func TestParseRealStatusFrame(t *testing.T) {
	// 真机抓包：5A A5 EF 0B 32 02 05 60 09 60 09 97 02 9E
	raw := []byte{0x5A, 0xA5, 0xEF, 0x0B, 0x32, 0x02, 0x05, 0x60, 0x09, 0x60, 0x09, 0x97, 0x02, 0x9E}
	frames := Parse(raw)
	if len(frames) != 1 {
		t.Fatalf("解析出 %d 帧，期望 1 帧", len(frames))
	}
	f := frames[0]
	if f.Command != CmdStatusNotify || !f.ChecksumOK {
		t.Fatalf("帧解析错误: cmd=0x%02X checksumOK=%v", f.Command, f.ChecksumOK)
	}
	st, ok := ParseStatus(f.Payload)
	if !ok {
		t.Fatal("状态负载解析失败")
	}
	if st.CurrentRPM != 2400 || st.TargetRPM != 2400 {
		t.Fatalf("转速解析错误: 实测=%d 目标=%d", st.CurrentRPM, st.TargetRPM)
	}
	if got := SelectedGear(st.GearSetting); got != 2 {
		t.Fatalf("档位解析 = %d，期望 2（0x32 的低 4 位是 0x2）", got)
	}
}

func TestParseSkipsNoise(t *testing.T) {
	noisy := append([]byte{0xFF, 0x00, 0x12}, Build(CmdQueryWorkMode)...)
	frames := Parse(noisy)
	if len(frames) != 1 || frames[0].Command != CmdQueryWorkMode {
		t.Fatalf("噪声中的帧没被正确提取: %+v", frames)
	}
}

func TestSelectedGearMapping(t *testing.T) {
	cases := map[byte]int{0xB0: 1, 0xB2: 2, 0xB4: 3, 0xB6: 4, 0x00: 1, 0x05: 0}
	for setting, want := range cases {
		if got := SelectedGear(setting); got != want {
			t.Errorf("SelectedGear(0x%02X) = %d，期望 %d", setting, got, want)
		}
	}
}

func TestMaxGearForTier(t *testing.T) {
	if got := MaxGearForFixedGear(1); got != 3 {
		t.Errorf("tier 1 的固定档位上限 = %d，期望 3", got)
	}
	if got := MaxGearForFixedGear(2); got != 4 {
		t.Errorf("tier 2 的固定档位上限 = %d，期望 4", got)
	}
	if got := MaxGearForGearRPM(1); got != 2 {
		t.Errorf("tier 1 的 0x26 档位上限 = %d，期望 2", got)
	}
}
