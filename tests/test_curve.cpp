// 风扇曲线单元测试。
#include "core/curve.h"

#include <cmath>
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

void checkNear(int actual, int expected, const char *what)
{
    if (std::abs(actual - expected) > 1) {
        std::fprintf(stderr, "  FAIL: %s（实际 %d，期望 %d）\n", what, actual, expected);
        ++failures;
    }
}

void testDefaultCurve()
{
    const auto curve = bs2pro::defaultCurve();
    check(curve.size() == 6, "默认曲线应有 6 个控制点");
    checkNear(bs2pro::rpmForTemp(curve, 20.0), 0, "低于起点应取第一个点");
    checkNear(bs2pro::rpmForTemp(curve, 35.0), 0, "正好在起点");
    checkNear(bs2pro::rpmForTemp(curve, 40.0), 850, "35→45 的中点");
    checkNear(bs2pro::rpmForTemp(curve, 55.0), 2400, "正好在控制点");
    checkNear(bs2pro::rpmForTemp(curve, 70.0), 3500, "65→75 的中点");
    checkNear(bs2pro::rpmForTemp(curve, 100.0), 4000, "高于终点应取最后一个点");
}

void testParseCurve()
{
    const auto curve = bs2pro::parseCurve("35:0, 45:1700,55:2400");
    check(curve.size() == 3, "应解析出 3 个控制点");
    check(curve[1].tempC == 45.0 && curve[1].rpm == 1700, "第二个点应为 45:1700");
}

void testParseCurveRejects()
{
    bool threw = false;
    try {
        bs2pro::parseCurve("");
    } catch (...) {
        threw = true;
    }
    check(threw, "空曲线应报错");

    threw = false;
    try {
        bs2pro::parseCurve("45:1700");
    } catch (...) {
        threw = true;
    }
    check(threw, "单点曲线应报错");

    threw = false;
    try {
        bs2pro::parseCurve("55:2400,45:1700");
    } catch (...) {
        threw = true;
    }
    check(threw, "温度递减应报错");

    threw = false;
    try {
        bs2pro::parseCurve("abc");
    } catch (...) {
        threw = true;
    }
    check(threw, "非法格式应报错");
}

void testFormatCurve()
{
    const auto curve = bs2pro::parseCurve("35:0,45:1700");
    const auto text = bs2pro::formatCurve(curve);
    check(text.find("35") != std::string::npos, "格式化应包含温度");
    check(text.find("1700") != std::string::npos, "格式化应包含转速");
}

} // namespace

int main()
{
    testDefaultCurve();
    testParseCurve();
    testParseCurveRejects();
    testFormatCurve();

    if (failures != 0) {
        std::fprintf(stderr, "%d 项测试失败\n", failures);
        return 1;
    }
    std::printf("曲线测试全部通过\n");
    return 0;
}
