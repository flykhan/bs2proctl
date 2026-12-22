// 飞智 BS2 Pro 命令字与应答解析。
//
// 命令含义逆向自 THRM 项目（github.com/TIANLI0/THRM），
// 并在 BS2 Pro 真机（固件 0.0.3.5）上逐条验证。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/protocol.h"

namespace bs2pro {

// 命令字。
namespace cmd {
inline constexpr std::uint8_t kQueryFirmwareVersion = 0x01;
inline constexpr std::uint8_t kQueryConfigState = 0x02;
inline constexpr std::uint8_t kInitializeController = 0x03;
inline constexpr std::uint8_t kQueryDeviceId = 0x04;
inline constexpr std::uint8_t kQueryCapability = 0x07;
inline constexpr std::uint8_t kSetFixedGear = 0x08;
inline constexpr std::uint8_t kQueryRuntimeProfile = 0x09;
inline constexpr std::uint8_t kSetRealtimeRpm = 0x21;
inline constexpr std::uint8_t kQueryRpmState = 0x22;
inline constexpr std::uint8_t kEnterRealtime = 0x23;
inline constexpr std::uint8_t kExitRealtime = 0x24;
inline constexpr std::uint8_t kQueryWorkMode = 0x25;
inline constexpr std::uint8_t kSetGearRpm = 0x26;
inline constexpr std::uint8_t kQueryGearTable = 0x27;
inline constexpr std::uint8_t kRgbStatus = 0x45;
inline constexpr std::uint8_t kRgbEnable = 0x46;
inline constexpr std::uint8_t kGearLight = 0x48;
inline constexpr std::uint8_t kStatusNotify = 0xEF;
} // namespace cmd

// 档位名称。
const char *gearName(int gear);

// 把 0x25 的返回值翻译成可读状态。
std::string workStateName(std::uint8_t state);

// 0x08 命令真正会生效的最高档位。
//
// 固件会忽略超出能力等级允许范围的档位，但仍然回 ACK，所以主机侧必须先自检。
int maxGearForFixedGear(int tier);

// 0x26 命令真正会生效的最高档位。
int maxGearForGearRpm(int tier);

// 0xEF 状态上报。
struct Status {
    std::uint8_t gearSetting = 0;
    std::uint8_t mode = 0;
    std::uint8_t reserved = 0;
    int currentRpm = 0;
    int targetRpm = 0;
    Bytes extra;

    bool parse(const Bytes &payload);
    bool isRealtime() const { return (mode & 0x01) != 0; }
};

// 从档位字节解出 1..4 的档位号，0 表示未知。
//
// 实测固件 0.0.3.5 的编码是低 4 位 = (档位-1)*2，即 0x0/0x2/0x4/0x6 分别
// 对应 1/2/3/4 档；高 4 位是能力相关的位域，本机实测恒为 0xB。
int selectedGear(std::uint8_t gearSetting);

} // namespace bs2pro
