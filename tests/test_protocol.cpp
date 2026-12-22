// 协议层单元测试（无 Qt 依赖，纯断言）。
#include "core/commands.h"
#include "core/protocol.h"

#include <cstdio>
#include <cstdlib>

namespace {

int failures = 0;

void check(bool condition, const char *what)
{
    if (!condition) {
        std::fprintf(stderr, "  FAIL: %s\n", what);
        ++failures;
    }
}

void testChecksum()
{
    // 真机抓包：查询固件版本 0x01 的帧是 5A A5 01 02 03。
    check(bs2pro::checksum(0x01, {}) == 0x03, "checksum(0x01) 应为 0x03");
    // 真机抓包：0x08 设置 3 档，应答帧 5A A5 08 03 01 0C。
    check(bs2pro::checksum(0x08, {0x01}) == 0x0C, "checksum(0x08, 01) 应为 0x0C");
}

void testBuild()
{
    const auto frame = bs2pro::buildFrame(bs2pro::cmd::kQueryFirmwareVersion);
    const bs2pro::Bytes want{0x5A, 0xA5, 0x01, 0x02, 0x03};
    check(frame == want, "buildFrame(0x01) 应与抓包一致");
}

void testUsbReport()
{
    const auto report = bs2pro::wrapUsbReport(bs2pro::buildFrame(0x01));
    check(report.size() == 1 + bs2pro::kUsbOutputDataLen, "USB 报告应为 32 字节");
    check(report[0] == 0x00, "USB 报告 ID 占位应为 0x00");
    check(report[1] == 0x5A && report[2] == 0xA5, "USB 报告应以帧头开始");
}

void testBtReport()
{
    const auto report = bs2pro::wrapBtReport(bs2pro::buildFrame(0x01));
    check(report.size() == 1 + bs2pro::kBtOutputDataLen, "蓝牙报告应为 25 字节");
    check(report[0] == bs2pro::kBtReportId, "蓝牙报告 ID 应为 0x02");
    check(report[1] == 0x5A && report[2] == 0xA5, "蓝牙报告应以帧头开始");
}

void testParseStatusFrame()
{
    // 真机抓包：5A A5 EF 0B 32 02 05 60 09 60 09 97 02 9E
    const bs2pro::Bytes raw{0x5A, 0xA5, 0xEF, 0x0B, 0x32, 0x02, 0x05,
                            0x60, 0x09, 0x60, 0x09, 0x97, 0x02, 0x9E};
    const auto frames = bs2pro::parseFrames(raw);
    check(frames.size() == 1, "应解析出 1 帧");
    if (frames.empty()) {
        return;
    }
    check(frames[0].command == bs2pro::cmd::kStatusNotify, "命令应为 0xEF");
    check(frames[0].checksumOk, "校验和应正确");

    bs2pro::Status status;
    check(status.parse(frames[0].payload), "状态负载应可解析");
    check(status.currentRpm == 2400, "实测转速应为 2400");
    check(status.targetRpm == 2400, "目标转速应为 2400");
    check(bs2pro::selectedGear(status.gearSetting) == 2, "档位应为 2");
}

void testParseBluetoothReply()
{
    // 真机抓包：蓝牙侧固件版本应答 5A A5 01 06 00 00 03 05 0F
    const bs2pro::Bytes raw{0x5A, 0xA5, 0x01, 0x06, 0x00, 0x00, 0x03, 0x05, 0x0F};
    const auto frames = bs2pro::parseFrames(raw);
    check(frames.size() == 1, "蓝牙应答应解析出 1 帧");
    if (frames.empty()) {
        return;
    }
    check(frames[0].checksumOk, "蓝牙应答校验和应正确");
    check(frames[0].payload.size() == 4, "负载应为 4 字节");
    check(frames[0].payload[2] == 0x03 && frames[0].payload[3] == 0x05, "版本应为 0.0.3.5");
}

void testMaxGear()
{
    check(bs2pro::maxGearForFixedGear(1) == 3, "tier 1 固定档位上限应为 3");
    check(bs2pro::maxGearForFixedGear(2) == 4, "tier 2 固定档位上限应为 4");
    check(bs2pro::maxGearForGearRpm(1) == 2, "tier 1 的 0x26 上限应为 2");
}

void testSelectedGear()
{
    check(bs2pro::selectedGear(0xB0) == 1, "0xB0 应为 1 档");
    check(bs2pro::selectedGear(0xB2) == 2, "0xB2 应为 2 档");
    check(bs2pro::selectedGear(0xB4) == 3, "0xB4 应为 3 档");
    check(bs2pro::selectedGear(0xB6) == 4, "0xB6 应为 4 档");
    check(bs2pro::selectedGear(0x05) == 0, "0x05 应为未知");
}

} // namespace

int main()
{
    testChecksum();
    testBuild();
    testUsbReport();
    testBtReport();
    testParseStatusFrame();
    testParseBluetoothReply();
    testMaxGear();
    testSelectedGear();

    if (failures != 0) {
        std::fprintf(stderr, "%d 项测试失败\n", failures);
        return 1;
    }
    std::printf("协议测试全部通过\n");
    return 0;
}
