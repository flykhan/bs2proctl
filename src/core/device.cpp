#include "core/device.h"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/select.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstring>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace bs2pro {
namespace {

// 读取一个小文件的全部内容并去掉首尾空白。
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

// 列出 /sys/class/hidraw/hidraw*/device/uevent。
std::vector<std::string> hidrawUevents()
{
    std::vector<std::string> result;
    const std::string dir = "/sys/class/hidraw";
    std::ifstream index(dir + "/../");
    (void)index;

    // 用 glob 的等价实现：遍历目录项。
    DIR *dp = opendir(dir.c_str());
    if (dp == nullptr) {
        return result;
    }
    while (const dirent *entry = readdir(dp)) {
        const std::string name = entry->d_name;
        if (name.rfind("hidraw", 0) != 0) {
            continue;
        }
        result.push_back(dir + "/" + name + "/device/uevent");
    }
    closedir(dp);
    return result;
}

// 解析 uevent 里的 HID_ID=bus:vid:pid。
bool parseHidId(const std::string &uevent, std::uint64_t &bus, std::uint64_t &vid, std::uint64_t &pid)
{
    std::ifstream in(uevent);
    if (!in) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("HID_ID=", 0) != 0) {
            continue;
        }
        const std::string value = line.substr(7);
        std::istringstream parts(value);
        std::string b, v, p;
        if (!std::getline(parts, b, ':') || !std::getline(parts, v, ':') || !std::getline(parts, p, ':')) {
            return false;
        }
        try {
            bus = std::stoull(b, nullptr, 16);
            vid = std::stoull(v, nullptr, 16);
            pid = std::stoull(p, nullptr, 16);
        } catch (...) {
            return false;
        }
        return true;
    }
    return false;
}

// 从 uevent 路径推出 /dev/hidrawN。
std::string ueventToDevNode(const std::string &uevent)
{
    // .../hidrawN/device/uevent -> hidrawN
    const std::string suffix = "/device/uevent";
    if (uevent.size() <= suffix.size()) {
        return {};
    }
    const std::string parent = uevent.substr(0, uevent.size() - suffix.size());
    const auto slash = parent.find_last_of('/');
    if (slash == std::string::npos) {
        return {};
    }
    return "/dev/" + parent.substr(slash + 1);
}

} // namespace

std::vector<Node> findDevices()
{
    std::vector<Node> nodes;
    for (const auto &uevent : hidrawUevents()) {
        std::uint64_t bus = 0;
        std::uint64_t vid = 0;
        std::uint64_t pid = 0;
        if (!parseHidId(uevent, bus, vid, pid)) {
            continue;
        }

        Node node;
        if (bus == 0x0005) {
            // 蓝牙 HID 不报 VID/PID。
            node.bus = Bus::Bluetooth;
        } else if (vid == kVendorId && pid == kProductId) {
            node.bus = Bus::Usb;
            node.vid = static_cast<std::uint16_t>(vid);
            node.pid = static_cast<std::uint16_t>(pid);
        } else {
            continue;
        }
        node.path = ueventToDevNode(uevent);
        if (!node.path.empty()) {
            nodes.push_back(std::move(node));
        }
    }

    // USB 优先：延迟更低，也不受蓝牙重连影响。
    std::stable_sort(nodes.begin(), nodes.end(), [](const Node &a, const Node &b) {
        return a.bus == Bus::Usb && b.bus != Bus::Usb;
    });
    return nodes;
}

Bus detectBus(const std::string &path)
{
    for (const auto &uevent : hidrawUevents()) {
        if (ueventToDevNode(uevent) != path) {
            continue;
        }
        std::uint64_t bus = 0;
        std::uint64_t vid = 0;
        std::uint64_t pid = 0;
        if (!parseHidId(uevent, bus, vid, pid)) {
            continue;
        }
        if (bus == 0x0005) {
            return Bus::Bluetooth;
        }
        if (bus == 0x0003) {
            return Bus::Usb;
        }
    }
    return Bus::Unknown;
}

std::unique_ptr<Device> Device::open(const std::string &path, Bus bus)
{
    const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        throw std::runtime_error("打开 " + path + " 失败: " + std::strerror(errno));
    }
    return std::unique_ptr<Device>(new Device(fd, path, bus));
}

Device::~Device()
{
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

void Device::send(std::uint8_t cmd, const Bytes &payload)
{
    const Bytes frame = buildFrame(cmd, payload);
    const Bytes report = wrapReport(frame, bus_);

    std::size_t written = 0;
    while (written < report.size()) {
        const auto n = ::write(fd_, report.data() + written, report.size() - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error("写入设备失败: " + std::string(std::strerror(errno)));
        }
        written += static_cast<std::size_t>(n);
    }
}

std::vector<Frame> Device::readNotifications(int timeoutMs)
{
    Bytes buffer;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs > 0 ? timeoutMs : 0);

    for (;;) {
        int waitMs = timeoutMs;
        if (timeoutMs > 0) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now());
            if (remaining.count() <= 0) {
                break;
            }
            waitMs = static_cast<int>(remaining.count());
        }

        pollfd pfd{};
        pfd.fd = fd_;
        pfd.events = POLLIN;
        const int rc = ::poll(&pfd, 1, waitMs);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error("读取设备失败: " + std::string(std::strerror(errno)));
        }
        if (rc == 0) {
            break;
        }

        std::uint8_t chunk[4096];
        const auto n = ::read(fd_, chunk, sizeof(chunk));
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) {
                continue;
            }
            throw std::runtime_error("读取设备失败: " + std::string(std::strerror(errno)));
        }
        if (n == 0) {
            break;
        }
        buffer.insert(buffer.end(), chunk, chunk + n);

        auto frames = parseFrames(buffer);
        if (!frames.empty()) {
            return frames;
        }
    }
    return parseFrames(buffer);
}

Bytes Device::query(std::uint8_t cmd, int timeoutMs)
{
    send(cmd);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0) {
            break;
        }
        for (const auto &frame : readNotifications(static_cast<int>(remaining.count()))) {
            if (frame.command == cmd && frame.checksumOk) {
                return frame.payload;
            }
        }
    }
    throw std::runtime_error("等待命令 0x" + toHex({cmd}) + " 的应答超时");
}

std::string Device::firmwareVersion()
{
    const Bytes p = query(cmd::kQueryFirmwareVersion);
    if (p.size() < 4) {
        throw std::runtime_error("固件版本应答过短");
    }
    std::ostringstream out;
    out << static_cast<int>(p[0]) << '.' << static_cast<int>(p[1]) << '.'
        << static_cast<int>(p[2]) << '.' << static_cast<int>(p[3]);
    return out.str();
}

std::string Device::deviceId()
{
    const Bytes p = query(cmd::kQueryDeviceId);
    if (p.size() < 6) {
        throw std::runtime_error("设备标识应答过短");
    }
    std::ostringstream out;
    out << std::uppercase << std::hex << std::setfill('0');
    for (int i = 0; i < 6; ++i) {
        if (i != 0) {
            out << ':';
        }
        out << std::setw(2) << static_cast<int>(p[static_cast<std::size_t>(i)]);
    }
    return out.str();
}

int Device::capability()
{
    const Bytes p = query(cmd::kQueryCapability);
    if (p.empty()) {
        throw std::runtime_error("能力等级应答过短");
    }
    return p[0];
}

std::uint8_t Device::workMode()
{
    const Bytes p = query(cmd::kQueryWorkMode);
    if (p.empty()) {
        throw std::runtime_error("工作状态应答过短");
    }
    return p[0];
}

std::pair<int, int> Device::rpmState()
{
    const Bytes p = query(cmd::kQueryRpmState);
    if (p.size() < 4) {
        throw std::runtime_error("转速应答过短");
    }
    const int current = static_cast<int>(p[0]) | (static_cast<int>(p[1]) << 8);
    const int target = static_cast<int>(p[2]) | (static_cast<int>(p[3]) << 8);
    return {current, target};
}

std::array<int, 4> Device::gearTable()
{
    const Bytes p = query(cmd::kQueryGearTable);
    if (p.size() < 8) {
        throw std::runtime_error("档位表应答过短");
    }
    std::array<int, 4> table{};
    for (std::size_t i = 0; i < 4; ++i) {
        table[i] = static_cast<int>(p[i * 2]) | (static_cast<int>(p[i * 2 + 1]) << 8);
    }
    return table;
}

bool Device::rgbStatus()
{
    const Bytes p = query(cmd::kRgbStatus);
    if (p.empty()) {
        throw std::runtime_error("灯效应答过短");
    }
    return p[0] != 0;
}

void Device::setFixedGear(int gear)
{
    if (gear < 1 || gear > 4) {
        throw std::invalid_argument("档位必须是 1..4");
    }
    try {
        const int tier = capability();
        if (const int maxGear = maxGearForFixedGear(tier); gear > maxGear) {
            throw std::runtime_error("控制器能力等级 " + std::to_string(tier) +
                                     " 最高只支持 " + std::to_string(maxGear) +
                                     " 档，" + std::to_string(gear) + " 档会被固件忽略");
        }
    } catch (const std::runtime_error &e) {
        // 能力等级查询失败时仍然尝试下发，让固件自己决定。
        if (std::string(e.what()).find("能力等级") != std::string::npos) {
            throw;
        }
    }
    send(cmd::kSetFixedGear, {static_cast<std::uint8_t>(gear)});
}

void Device::enterRealtime()
{
    send(cmd::kEnterRealtime);
}

void Device::exitRealtime()
{
    send(cmd::kExitRealtime);
}

void Device::setRealtimeRpm(int rpm)
{
    if (rpm < 0 || rpm > 0xFFFF) {
        throw std::invalid_argument("转速必须在 0..65535 之间");
    }
    send(cmd::kSetRealtimeRpm, {static_cast<std::uint8_t>(rpm & 0xFF),
                                static_cast<std::uint8_t>((rpm >> 8) & 0xFF)});
}

void Device::setRgb(bool on)
{
    send(cmd::kRgbEnable, {static_cast<std::uint8_t>(on ? 1 : 0)});
}

void Device::setGearLight(bool on)
{
    send(cmd::kGearLight, {static_cast<std::uint8_t>(on ? 1 : 0)});
}

} // namespace bs2pro
