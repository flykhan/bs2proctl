// 基于 CPU 温度的风扇曲线。
#pragma once

#include <string>
#include <vector>

namespace bs2pro {

// 曲线上的一个控制点：温度（℃）→ 转速（RPM）。
struct CurvePoint {
    double tempC = 0.0;
    int rpm = 0;
};

using Curve = std::vector<CurvePoint>;

// 出厂曲线，对齐 BS2 Pro 的四档转速表。
Curve defaultCurve();

// 用线性插值把温度映射成目标转速。
int rpmForTemp(const Curve &curve, double tempC);

// 解析 "35:0,45:1700,55:2400" 形式的曲线。
Curve parseCurve(const std::string &spec);

// 把曲线格式化成可读字符串。
std::string formatCurve(const Curve &curve);

} // namespace bs2pro
