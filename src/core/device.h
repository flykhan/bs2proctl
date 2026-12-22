// 飞智 BS2 Pro 设备访问（Linux hidraw）。
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/commands.h"
#include "core/protocol.h"

namespace bs2pro {

inline constexpr std::uint16_t kVendorId = 0x37D7;
inline constexpr std::uint16_t kProductId = 0x1002;

// 默认查询超时（毫秒）。
inline constexpr int kDefaultTimeoutMs = 1500;

// 一个候选的 hidraw 节点。
struct Node {
    std::string path;
    Bus bus = Bus::Unknown;
    std::uint16_t vid = 0;
    std::uint16_t pid = 0;
};

// 在 sysfs 里查找 BS2 Pro 的 hidraw 节点。
//
// 蓝牙 HID 设备不报 VID/PID（HID_ID 里都是 0），所以蓝牙节点靠总线类型
// 0x0005 识别。USB 节点排在前面，因为延迟更低、也不受蓝牙重连影响。
std::vector<Node> findDevices();

// 通过 sysfs 推断一个 hidraw 节点所在的总线。
Bus detectBus(const std::string &path);

// 设备句柄。析构时自动关闭。
class Device {
public:
    ~Device();

    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;

    // 打开设备。bus 决定报告格式。
    static std::unique_ptr<Device> open(const std::string &path, Bus bus);

    Bus bus() const { return bus_; }
    const std::string &path() const { return path_; }

    // ---- 查询 ----
    std::string firmwareVersion();
    std::string deviceId();
    int capability();
    std::uint8_t workMode();
    std::pair<int, int> rpmState(); // {实测, 目标}
    std::array<int, 4> gearTable();
    bool rgbStatus();

    // ---- 控制 ----
    // 固件会忽略超出能力等级的档位但仍回 ACK，所以这里先自检。
    void setFixedGear(int gear);
    void enterRealtime();
    void exitRealtime();
    void setRealtimeRpm(int rpm);
    void setRgb(bool on);
    void setGearLight(bool on);

    // 读取设备主动上报（0xEF）。timeoutMs <= 0 表示无限等待。
    std::vector<Frame> readNotifications(int timeoutMs);

private:
    Device(int fd, std::string path, Bus bus)
        : fd_(fd)
        , path_(std::move(path))
        , bus_(bus)
    {
    }

    void send(std::uint8_t cmd, const Bytes &payload = {});
    // 发送查询命令并等待同命令号的应答帧。
    Bytes query(std::uint8_t cmd, int timeoutMs = kDefaultTimeoutMs);

    int fd_ = -1;
    std::string path_;
    Bus bus_ = Bus::Unknown;
};

} // namespace bs2pro
