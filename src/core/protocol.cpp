#include "core/protocol.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace bs2pro {

const char *busName(Bus bus)
{
    switch (bus) {
    case Bus::Usb:
        return "USB";
    case Bus::Bluetooth:
        return "蓝牙";
    case Bus::Unknown:
        break;
    }
    return "未知";
}

std::uint8_t checksum(std::uint8_t cmd, const Bytes &payload)
{
    std::uint16_t sum = static_cast<std::uint16_t>(cmd) + static_cast<std::uint16_t>(2 + payload.size());
    for (const auto byte : payload) {
        sum = static_cast<std::uint16_t>(sum + byte);
    }
    return static_cast<std::uint8_t>(sum & 0xFF);
}

Bytes buildFrame(std::uint8_t cmd, const Bytes &payload)
{
    Bytes frame;
    frame.reserve(5 + payload.size());
    frame.push_back(kMagic0);
    frame.push_back(kMagic1);
    frame.push_back(cmd);
    frame.push_back(static_cast<std::uint8_t>(2 + payload.size()));
    frame.insert(frame.end(), payload.begin(), payload.end());
    frame.push_back(checksum(cmd, payload));
    return frame;
}

Bytes wrapUsbReport(const Bytes &frame)
{
    if (frame.size() > kUsbOutputDataLen) {
        throw std::invalid_argument("帧长超过 USB 输出报告容量");
    }
    Bytes report(1 + kUsbOutputDataLen, 0x00);
    std::copy(frame.begin(), frame.end(), report.begin() + 1);
    return report;
}

Bytes wrapBtReport(const Bytes &frame)
{
    if (frame.size() > kBtOutputDataLen) {
        throw std::invalid_argument("帧长超过蓝牙输出报告容量");
    }
    Bytes report(1 + kBtOutputDataLen, 0x00);
    report[0] = kBtReportId;
    std::copy(frame.begin(), frame.end(), report.begin() + 1);
    return report;
}

Bytes wrapReport(const Bytes &frame, Bus bus)
{
    if (bus == Bus::Bluetooth) {
        return wrapBtReport(frame);
    }
    return wrapUsbReport(frame);
}

std::vector<Frame> parseFrames(const Bytes &data)
{
    std::vector<Frame> frames;
    std::size_t i = 0;
    while (i + 4 <= data.size()) {
        if (data[i] != kMagic0 || data[i + 1] != kMagic1) {
            ++i;
            continue;
        }
        const auto length = static_cast<std::size_t>(data[i + 3]);
        if (length < 2) {
            ++i;
            continue;
        }
        const auto end = i + 2 + length + 1;
        if (end > data.size()) {
            break;
        }

        Frame frame;
        frame.command = data[i + 2];
        frame.payload.assign(data.begin() + static_cast<std::ptrdiff_t>(i + 4),
                             data.begin() + static_cast<std::ptrdiff_t>(end - 1));
        frame.checksum = data[end - 1];
        frame.checksumOk = checksum(frame.command, frame.payload) == frame.checksum;
        frame.raw.assign(data.begin() + static_cast<std::ptrdiff_t>(i),
                         data.begin() + static_cast<std::ptrdiff_t>(end));
        frames.push_back(std::move(frame));
        i = end;
    }
    return frames;
}

std::string toHex(const Bytes &data)
{
    std::ostringstream out;
    out << std::uppercase << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < data.size(); ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << std::setw(2) << static_cast<int>(data[i]);
    }
    return out.str();
}

} // namespace bs2pro
