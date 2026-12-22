// CPU 温度读取（Linux sysfs）。
#pragma once

#include <string>
#include <vector>

namespace bs2pro {

// 一个温度读数。
struct TempReading {
    std::string label;
    std::string path;
    double celsius = 0.0;
};

// 列出所有候选温度通道，按优先级排序（越靠前越可信）。
std::vector<TempReading> temperatureCandidates();

// 读取当前 CPU 温度。失败抛出异常。
double cpuTemperature();

} // namespace bs2pro
