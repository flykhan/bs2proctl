#include "core/commands.h"

namespace bs2pro {

const char *gearName(int gear)
{
    switch (gear) {
    case 1:
        return "静音";
    case 2:
        return "标准";
    case 3:
        return "性能";
    case 4:
        return "极速";
    default:
        break;
    }
    return "未知";
}

std::string workStateName(std::uint8_t state)
{
    switch (state) {
    case 1:
    case 2:
    case 3:
    case 4:
        return std::string("固定 ") + std::to_string(state) + " 档（" + gearName(state) + "）";
    case 5:
        return "自动/实时转速";
    default:
        break;
    }
    return "未知(0x" + [] (std::uint8_t v) {
        const char *digits = "0123456789ABCDEF";
        std::string s(2, '0');
        s[0] = digits[(v >> 4) & 0x0F];
        s[1] = digits[v & 0x0F];
        return s;
    }(state) + ")";
}

int maxGearForFixedGear(int tier)
{
    return tier == 1 ? 3 : 4;
}

int maxGearForGearRpm(int tier)
{
    switch (tier) {
    case 1:
        return 2;
    case 2:
        return 3;
    default:
        return 4;
    }
}

bool Status::parse(const Bytes &payload)
{
    if (payload.size() < 7) {
        return false;
    }
    gearSetting = payload[0];
    mode = payload[1];
    reserved = payload[2];
    currentRpm = static_cast<int>(payload[3]) | (static_cast<int>(payload[4]) << 8);
    targetRpm = static_cast<int>(payload[5]) | (static_cast<int>(payload[6]) << 8);
    extra.assign(payload.begin() + 7, payload.end());
    return true;
}

int selectedGear(std::uint8_t gearSetting)
{
    switch (gearSetting & 0x0F) {
    case 0x0:
        return 1;
    case 0x2:
        return 2;
    case 0x4:
        return 3;
    case 0x6:
        return 4;
    default:
        return 0;
    }
}

} // namespace bs2pro
