package daemon

import "testing"

func TestRPMForTemp(t *testing.T) {
	curve := []Point{
		{TempC: 35, RPM: 0},
		{TempC: 45, RPM: 1700},
		{TempC: 55, RPM: 2400},
		{TempC: 65, RPM: 3000},
		{TempC: 75, RPM: 4000},
	}
	cases := []struct {
		temp float64
		want int
	}{
		{20, 0},    // 低于起点，取第一个点
		{35, 0},    // 正好在起点
		{40, 850},  // 35→45 的中点
		{55, 2400}, // 正好在控制点
		{70, 3500}, // 65→75 的中点
		{100, 4000},// 高于终点，取最后一个点
	}
	for _, c := range cases {
		if got := RPMForTemp(curve, c.temp); got != c.want {
			t.Errorf("RPMForTemp(%.0f) = %d，期望 %d", c.temp, got, c.want)
		}
	}
}

func TestParseCurve(t *testing.T) {
	curve, err := ParseCurve("35:0, 45:1700,55:2400")
	if err != nil {
		t.Fatal(err)
	}
	if len(curve) != 3 || curve[1].TempC != 45 || curve[1].RPM != 1700 {
		t.Fatalf("解析结果错误: %+v", curve)
	}
}

func TestParseCurveRejectsBadInput(t *testing.T) {
	for _, spec := range []string{"", "45:1700", "55:2400,45:1700", "abc"} {
		if _, err := ParseCurve(spec); err == nil {
			t.Errorf("ParseCurve(%q) 应该报错", spec)
		}
	}
}
