// bs2pro —— 飞智 BS2 Pro 散热器 Linux 控制工具（命令行）。
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <sys/wait.h>

#include "core/commands.h"
#include "core/curve.h"
#include "core/device.h"
#include "core/protocol.h"
#include "core/sensor.h"

#ifndef BS2PRO_VERSION
#define BS2PRO_VERSION "0.3.0"
#endif

namespace {

struct Options {
    std::string command;
    std::vector<std::string> args;
    std::string devPath;
    std::string bus = "auto";
    bool json = false;
    int timeoutMs = bs2pro::kDefaultTimeoutMs;
};

void printUsage(std::ostream &out)
{
    out << R"(bs2pro —— 飞智 BS2 Pro 散热器 Linux 控制工具

用法:
  bs2pro <命令> [参数]
  bs2pro-gui               启动图形界面

命令:
  info                读取固件版本 / 设备标识 / 能力等级
  status              读取工作状态 / 转速 / 档位表 / 灯效
  gear <1-4>          切换固定档位
  rpm <RPM>           进入实时转速模式并设定目标转速
  rpm-exit            退出实时转速模式
  auto                按 CPU 温度自动调速（前台运行）
  monitor             持续打印设备状态上报
  rgb <on|off>        灯效开关
  light <on|off>      档位灯开关
  sensors             列出可用的 CPU 温度传感器

选项:
  --dev <路径>        指定 hidraw 节点
  --bus <auto|usb|bt> 强制连接方式（默认自动识别）
  --json              以 JSON 输出
  --timeout <毫秒>    单次查询超时（默认 1500）

示例:
  bs2pro status
  bs2pro gear 3
  bs2pro rpm 2800
  bs2pro auto --curve "35:0,45:1700,55:2400,65:3000,75:4000"
)";
}

bs2pro::Bus parseBus(const std::string &value)
{
    if (value == "usb") {
        return bs2pro::Bus::Usb;
    }
    if (value == "bt" || value == "bluetooth" || value == "ble") {
        return bs2pro::Bus::Bluetooth;
    }
    return bs2pro::Bus::Unknown;
}

std::unique_ptr<bs2pro::Device> openDevice(const Options &options)
{
    const bs2pro::Bus wantBus = parseBus(options.bus);

    if (!options.devPath.empty()) {
        bs2pro::Bus bus = bs2pro::detectBus(options.devPath);
        if (wantBus != bs2pro::Bus::Unknown) {
            bus = wantBus;
        }
        return bs2pro::Device::open(options.devPath, bus);
    }

    const auto nodes = bs2pro::findDevices();
    for (const auto &node : nodes) {
        if (wantBus != bs2pro::Bus::Unknown && node.bus != wantBus) {
            continue;
        }
        return bs2pro::Device::open(node.path, node.bus);
    }
    throw std::runtime_error("没有找到飞智 BS2 Pro（USB 或蓝牙）");
}

std::string onOff(bool value)
{
    return value ? "开启" : "关闭";
}

std::string jsonEscape(const std::string &value)
{
    std::string out;
    for (const char c : value) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        default:
            out += c;
        }
    }
    return out;
}

int cmdInfo(bs2pro::Device &device, const Options &options)
{
    const std::string firmware = device.firmwareVersion();
    std::string id;
    int tier = 0;
    try {
        id = device.deviceId();
    } catch (...) {
    }
    try {
        tier = device.capability();
    } catch (...) {
    }
    const int maxGear = bs2pro::maxGearForFixedGear(tier);

    if (options.json) {
        std::cout << "{\n"
                  << "  \"firmware\": \"" << jsonEscape(firmware) << "\",\n"
                  << "  \"deviceId\": \"" << jsonEscape(id) << "\",\n"
                  << "  \"capabilityTier\": " << tier << ",\n"
                  << "  \"maxFixedGear\": " << maxGear << "\n"
                  << "}\n";
        return 0;
    }

    std::cout << "固件版本     " << firmware << '\n'
              << "设备标识     " << id << '\n'
              << "能力等级     " << tier << '\n'
              << "固定档位上限 " << maxGear << " 档\n";
    return 0;
}

int cmdStatus(bs2pro::Device &device, const Options &options)
{
    const auto mode = device.workMode();
    const auto [current, target] = device.rpmState();
    auto table = device.gearTable();
    bool rgb = false;
    try {
        rgb = device.rgbStatus();
    } catch (...) {
    }

    if (options.json) {
        std::cout << "{\n"
                  << "  \"workMode\": " << static_cast<int>(mode) << ",\n"
                  << "  \"workModeName\": \"" << jsonEscape(bs2pro::workStateName(mode)) << "\",\n"
                  << "  \"currentRpm\": " << current << ",\n"
                  << "  \"targetRpm\": " << target << ",\n"
                  << "  \"gearTable\": [" << table[0] << ", " << table[1] << ", " << table[2] << ", " << table[3] << "],\n"
                  << "  \"rgb\": " << (rgb ? "true" : "false") << "\n"
                  << "}\n";
        return 0;
    }

    std::cout << "工作状态     " << bs2pro::workStateName(mode) << '\n'
              << "转速         实测 " << current << " RPM，目标 " << target << " RPM\n"
              << "档位表       静音 " << table[0] << "，标准 " << table[1]
              << "，性能 " << table[2] << "，极速 " << table[3] << '\n'
              << "灯效         " << onOff(rgb) << '\n';
    return 0;
}

int cmdGear(bs2pro::Device &device, const Options &options)
{
    if (options.args.empty()) {
        throw std::invalid_argument("用法: bs2pro gear <1-4>");
    }
    const int gear = std::stoi(options.args[0]);
    device.setFixedGear(gear);

    std::uint8_t mode = 0;
    int target = 0;
    // 固件刚处理完 0x08 时会丢弃紧跟着到达的 0x25，等一会儿再查。
    for (int attempt = 0; attempt < 4; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        try {
            mode = device.workMode();
            if (mode != 0) {
                break;
            }
        } catch (...) {
        }
    }
    try {
        target = device.rpmState().second;
    } catch (...) {
    }

    std::cout << "已切到 " << bs2pro::gearName(gear) << "（" << gear << " 档）\n"
              << "工作状态     " << bs2pro::workStateName(mode) << '\n'
              << "目标转速     " << target << " RPM\n";
    return 0;
}

int cmdRpm(bs2pro::Device &device, const Options &options)
{
    if (options.args.empty()) {
        throw std::invalid_argument("用法: bs2pro rpm <RPM>");
    }
    const int rpm = std::stoi(options.args[0]);
    device.enterRealtime();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    device.setRealtimeRpm(rpm);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    int current = 0;
    int target = 0;
    try {
        std::tie(current, target) = device.rpmState();
    } catch (...) {
    }
    std::cout << "已进入实时转速模式，目标 " << rpm << " RPM\n"
              << "转速         实测 " << current << " RPM，目标 " << target << " RPM\n";
    return 0;
}

int cmdRpmExit(bs2pro::Device &device)
{
    device.exitRealtime();
    std::uint8_t mode = 0;
    for (int attempt = 0; attempt < 4; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        try {
            mode = device.workMode();
            if (mode != 0) {
                break;
            }
        } catch (...) {
        }
    }
    std::cout << "已退出实时转速模式，当前 " << bs2pro::workStateName(mode) << '\n';
    return 0;
}

int cmdSwitch(bs2pro::Device &device, const Options &options, const std::string &label,
              void (bs2pro::Device::*apply)(bool))
{
    if (options.args.size() != 1 || (options.args[0] != "on" && options.args[0] != "off")) {
        throw std::invalid_argument("用法: bs2pro " + label + " <on|off>");
    }
    const bool on = options.args[0] == "on";
    (device.*apply)(on);
    std::cout << label << "已" << (on ? "开启" : "关闭") << '\n';
    return 0;
}

int cmdMonitor(bs2pro::Device &device, const Options &options)
{
    std::cout << "监听设备状态上报，Ctrl-C 退出…\n";
    for (;;) {
        for (const auto &frame : device.readNotifications(options.timeoutMs)) {
            if (frame.command != bs2pro::cmd::kStatusNotify) {
                continue;
            }
            bs2pro::Status status;
            if (!status.parse(frame.payload)) {
                continue;
            }
            std::cout << "模式=" << (status.isRealtime() ? "自动/实时" : "手动/固定")
                      << " 档位=" << bs2pro::gearName(bs2pro::selectedGear(status.gearSetting))
                      << " 实测=" << status.currentRpm << " RPM"
                      << " 目标=" << status.targetRpm << " RPM\n";
            std::cout.flush();
        }
    }
}

int cmdSensors(const Options &options)
{
    const auto readings = bs2pro::temperatureCandidates();
    if (readings.empty()) {
        throw std::runtime_error("没有找到 CPU 温度传感器");
    }

    if (options.json) {
        std::cout << "[\n";
        for (std::size_t i = 0; i < readings.size(); ++i) {
            std::cout << "  {\"label\": \"" << jsonEscape(readings[i].label)
                      << "\", \"path\": \"" << jsonEscape(readings[i].path)
                      << "\", \"tempC\": " << readings[i].celsius << "}"
                      << (i + 1 == readings.size() ? "" : ",") << '\n';
        }
        std::cout << "]\n";
        return 0;
    }

    for (std::size_t i = 0; i < readings.size(); ++i) {
        std::printf("%s %-28s %6.1f℃  %s\n", i == 0 ? "*" : " ",
                    readings[i].label.c_str(), readings[i].celsius, readings[i].path.c_str());
    }
    return 0;
}

int cmdAuto(bs2pro::Device &device, const Options &options)
{
    bs2pro::Curve curve = bs2pro::defaultCurve();
    int intervalMs = 5000;
    int hysteresis = 100;

    for (std::size_t i = 0; i < options.args.size(); ++i) {
        if (options.args[i] == "--curve" && i + 1 < options.args.size()) {
            curve = bs2pro::parseCurve(options.args[++i]);
        } else if (options.args[i] == "--interval" && i + 1 < options.args.size()) {
            intervalMs = std::stoi(options.args[++i]) * 1000;
        } else if (options.args[i] == "--hysteresis" && i + 1 < options.args.size()) {
            hysteresis = std::stoi(options.args[++i]);
        }
    }

    std::cerr << "自动温控启动 曲线=\"" << bs2pro::formatCurve(curve)
              << "\" 轮询=" << intervalMs / 1000 << "s 死区=" << hysteresis << '\n';

    device.enterRealtime();
    int current = -1;
    for (;;) {
        const double temp = bs2pro::cpuTemperature();
        const int target = bs2pro::rpmForTemp(curve, temp);
        if (current < 0 || std::abs(target - current) >= hysteresis) {
            device.setRealtimeRpm(target);
            current = target;
            std::cerr << "转速已更新 温度=" << temp << "℃ 目标=" << target << '\n';
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
    }
}

} // namespace

int main(int argc, char **argv)
{
    Options options;
    std::vector<std::string> positional;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(std::cout);
            return 0;
        }
        if (arg == "--version" || arg == "-V") {
            std::cout << "bs2pro " << BS2PRO_VERSION << '\n';
            return 0;
        }
        if (arg == "--dev" && i + 1 < argc) {
            options.devPath = argv[++i];
            continue;
        }
        if (arg.rfind("--dev=", 0) == 0) {
            options.devPath = arg.substr(6);
            continue;
        }
        if (arg == "--bus" && i + 1 < argc) {
            options.bus = argv[++i];
            continue;
        }
        if (arg.rfind("--bus=", 0) == 0) {
            options.bus = arg.substr(6);
            continue;
        }
        if (arg == "--json") {
            options.json = true;
            continue;
        }
        if (arg == "--timeout" && i + 1 < argc) {
            options.timeoutMs = std::stoi(argv[++i]);
            continue;
        }
        positional.push_back(arg);
    }

    if (positional.empty()) {
        printUsage(std::cout);
        return 0;
    }

    options.command = positional.front();
    options.args.assign(positional.begin() + 1, positional.end());

    if (options.command == "gui") {
        // 图形界面是独立的可执行文件，这里帮忙转发过去。
        const int rc = std::system("bs2pro-gui");
        return rc == -1 ? 1 : WEXITSTATUS(rc);
    }

    try {
        if (options.command == "sensors") {
            return cmdSensors(options);
        }

        const auto device = openDevice(options);
        if (options.command == "info") {
            return cmdInfo(*device, options);
        }
        if (options.command == "status") {
            return cmdStatus(*device, options);
        }
        if (options.command == "gear") {
            return cmdGear(*device, options);
        }
        if (options.command == "rpm") {
            return cmdRpm(*device, options);
        }
        if (options.command == "rpm-exit") {
            return cmdRpmExit(*device);
        }
        if (options.command == "rgb") {
            return cmdSwitch(*device, options, "灯效", &bs2pro::Device::setRgb);
        }
        if (options.command == "light") {
            return cmdSwitch(*device, options, "档位灯", &bs2pro::Device::setGearLight);
        }
        if (options.command == "monitor") {
            return cmdMonitor(*device, options);
        }
        if (options.command == "auto") {
            return cmdAuto(*device, options);
        }
        std::cerr << "未知命令: " << options.command << '\n';
        return 2;
    } catch (const std::exception &e) {
        std::cerr << "错误: " << e.what() << '\n';
        return 1;
    }
}
