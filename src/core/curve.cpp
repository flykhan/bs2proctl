#include "core/curve.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

namespace bs2pro {

Curve defaultCurve()
{
    return {
        {35.0, 0},
        {45.0, 1700},
        {55.0, 2400},
        {65.0, 3000},
        {75.0, 4000},
        {90.0, 4000},
    };
}

int rpmForTemp(const Curve &curve, double tempC)
{
    if (curve.empty()) {
        return 0;
    }
    if (tempC <= curve.front().tempC) {
        return curve.front().rpm;
    }
    if (tempC >= curve.back().tempC) {
        return curve.back().rpm;
    }
    for (std::size_t i = 1; i < curve.size(); ++i) {
        if (tempC > curve[i].tempC) {
            continue;
        }
        const auto &lo = curve[i - 1];
        const auto &hi = curve[i];
        if (hi.tempC == lo.tempC) {
            return hi.rpm;
        }
        const double ratio = (tempC - lo.tempC) / (hi.tempC - lo.tempC);
        return static_cast<int>(std::lround(static_cast<double>(lo.rpm)
                                            + ratio * static_cast<double>(hi.rpm - lo.rpm)));
    }
    return curve.back().rpm;
}

Curve parseCurve(const std::string &spec)
{
    Curve curve;
    std::string current;
    std::istringstream in(spec);
    while (std::getline(in, current, ',')) {
        // 去掉首尾空白。
        while (!current.empty() && (current.front() == ' ' || current.front() == '\t')) {
            current.erase(current.begin());
        }
        while (!current.empty() && (current.back() == ' ' || current.back() == '\t')) {
            current.pop_back();
        }
        if (current.empty()) {
            continue;
        }

        const auto colon = current.find(':');
        if (colon == std::string::npos) {
            throw std::invalid_argument("曲线点 \"" + current + "\" 无法解析，格式应为 温度:转速");
        }
        try {
            CurvePoint point;
            point.tempC = std::stod(current.substr(0, colon));
            point.rpm = std::stoi(current.substr(colon + 1));
            curve.push_back(point);
        } catch (...) {
            throw std::invalid_argument("曲线点 \"" + current + "\" 无法解析，格式应为 温度:转速");
        }
    }

    if (curve.size() < 2) {
        throw std::invalid_argument("曲线至少需要两个控制点");
    }
    for (std::size_t i = 1; i < curve.size(); ++i) {
        if (curve[i].tempC <= curve[i - 1].tempC) {
            throw std::invalid_argument("曲线控制点的温度必须严格递增");
        }
    }
    return curve;
}

std::string formatCurve(const Curve &curve)
{
    std::ostringstream out;
    for (std::size_t i = 0; i < curve.size(); ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << static_cast<int>(curve[i].tempC) << "℃→" << curve[i].rpm;
    }
    return out.str();
}

} // namespace bs2pro
