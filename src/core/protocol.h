// 飞智 BS2 Pro 帧协议。
//
// 帧结构：
//     5A A5 | cmd | len | payload... | checksum
//     len = 2 + len(payload)
//     checksum = (cmd + len + sum(payload)) & 0xFF
//
// 帧本身在 USB 和蓝牙上完全一样，区别只在外面包的报告：
//   - USB：描述符没有 Report ID 项，是「无编号报告」，输出 31 字节、输入 32 字节。
//     通过 hidraw 写入时前面补一个 0x00 占位报告 ID，内核在发起 USB 传输前会剥掉。
//   - 蓝牙：描述符带 Report ID，输入 0x01、输出 0x02，各 24 字节。
//     写入时第一个字节就是 0x02。
//
// 两种报告格式用错会导致命令全部超时，所以发送方必须知道当前走的是哪条链路。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bs2pro {

using Bytes = std::vector<std::uint8_t>;

inline constexpr std::uint8_t kMagic0 = 0x5A;
inline constexpr std::uint8_t kMagic1 = 0xA5;

// USB 报告尺寸（描述符 Report Count = 31 / 32）。
inline constexpr std::size_t kUsbOutputDataLen = 31;
inline constexpr std::size_t kUsbInputReportLen = 32;

// 蓝牙报告尺寸（描述符 Report Count = 24）。
inline constexpr std::size_t kBtOutputDataLen = 24;
inline constexpr std::uint8_t kBtReportId = 0x02;

// 总线类型。
enum class Bus {
    Unknown,
    Usb,
    Bluetooth,
};

const char *busName(Bus bus);

// 一帧解析后的协议帧。
struct Frame {
    std::uint8_t command = 0;
    Bytes payload;
    std::uint8_t checksum = 0;
    bool checksumOk = false;
    Bytes raw;
};

// 计算校验和。
std::uint8_t checksum(std::uint8_t cmd, const Bytes &payload);

// 组装一帧。
Bytes buildFrame(std::uint8_t cmd, const Bytes &payload = {});

// 把帧包装成 USB 输出报告（0x00 + 31 字节）。
Bytes wrapUsbReport(const Bytes &frame);

// 把帧包装成蓝牙输出报告（0x02 + 24 字节）。
Bytes wrapBtReport(const Bytes &frame);

// 按总线类型包装输出报告。
Bytes wrapReport(const Bytes &frame, Bus bus);

// 从字节流中解析出所有完整帧，跳过噪声字节。
std::vector<Frame> parseFrames(const Bytes &data);

// 十六进制转字符串，便于日志和调试。
std::string toHex(const Bytes &data);

} // namespace bs2pro
