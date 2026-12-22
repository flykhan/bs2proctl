#include "core/sensor.h"

#include <dirent.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace bs2pro {
namespace {

std::string readTrimmed(const std::string &path)
{
    std::ifstream in(path);
    if (!in) {
        return {};
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string value = ss.str();
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r' || value.back() == ' ')) {
        value.pop_back();
    }
    return value;
}

std::vector<std::string> listDir(const std::string &dir, const std::string &prefix)
{
    std::vector<std::string> out;
    DIR *dp = opendir(dir.c_str());
    if (dp == nullptr) {
        return out;
    }
    while (const dirent *entry = readdir(dp)) {
        const std::string name = entry->d_name;
        if (name.rfind(prefix, 0) == 0) {
            out.push_back(dir + "/" + name);
        }
    }
    closedir(dp);
    std::sort(out.begin(), out.end());
    return out;
}

bool readMilliC(const std::string &path, int &milli)
{
    const std::string raw = readTrimmed(path);
    if (raw.empty()) {
        return false;
    }
    try {
        int value = std::stoi(raw);
        // 有些平台直接给摄氏度，有些给毫摄氏度。
        if (value < 1000) {
            value *= 1000;
        }
        milli = value;
    } catch (...) {
        return false;
    }
    return true;
}

// 给传感器标签打分，分数越高越优先。
int priority(const std::string &label)
{
    std::string lower;
    lower.reserve(label.size());
    for (const char c : label) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }

    if (lower.find("package") != std::string::npos) {
        return 100;
    }
    if (lower.find("tdie") != std::string::npos || lower.find("tdctl") != std::string::npos) {
        return 90;
    }
    if (lower.find("coretemp") != std::string::npos || lower.find("k10temp") != std::string::npos
        || lower.find("zenpower") != std::string::npos || lower.find("cpu") != std::string::npos) {
        return 80;
    }
    if (lower.find("x86_pkg_temp") != std::string::npos) {
        return 70;
    }
    if (lower.find("acpitz") != std::string::npos) {
        return 10;
    }
    return 50;
}

} // namespace

std::vector<TempReading> temperatureCandidates()
{
    std::vector<TempReading> out;

    for (const auto &hwmon : listDir("/sys/class/hwmon", "hwmon")) {
        const std::string name = readTrimmed(hwmon + "/name");
        for (const auto &input : listDir(hwmon, "temp")) {
            if (input.size() < 5 || input.compare(input.size() - 5, 5, "_input") != 0) {
                continue;
            }
            int milli = 0;
            if (!readMilliC(input, milli)) {
                continue;
            }
            const std::string base = input.substr(hwmon.size() + 1);
            const std::string labelPath = hwmon + "/" + base.substr(0, base.size() - 6) + "_label";
            std::string label = readTrimmed(labelPath);
            if (label.empty()) {
                label = name + "/" + base;
            }
            out.push_back({label, input, static_cast<double>(milli) / 1000.0});
        }
    }

    for (const auto &zone : listDir("/sys/class/thermal", "thermal_zone")) {
        const std::string kind = readTrimmed(zone + "/type");
        if (kind.empty()) {
            continue;
        }
        int milli = 0;
        if (!readMilliC(zone + "/temp", milli)) {
            continue;
        }
        out.push_back({kind, zone, static_cast<double>(milli) / 1000.0});
    }

    std::stable_sort(out.begin(), out.end(), [](const TempReading &a, const TempReading &b) {
        return priority(a.label) > priority(b.label);
    });
    return out;
}

double cpuTemperature()
{
    const auto readings = temperatureCandidates();
    if (readings.empty()) {
        throw std::runtime_error("没有找到 CPU 温度传感器");
    }
    return readings.front().celsius;
}

} // namespace bs2pro
