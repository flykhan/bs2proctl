// 蓝牙错误文案与设备识别的纯逻辑测试（不碰 D-Bus，也不需要蓝牙硬件）。
#include <QByteArray>
#include <QString>
#include <cstdio>

#include "gui/bluetoothutil.h"

namespace {

int failures = 0;

void check(bool ok, const char *what)
{
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++failures;
    }
}

} // namespace

int main()
{
    std::printf("蓝牙文案 / 设备识别测试\n");

    const QString whitelist =
        bt::explainError(QStringLiteral("org.bluez.Error.ConnectionAttemptFailed"),
                         QStringLiteral("Failed to pair"));
    check(whitelist.contains(QString::fromUtf8("白名单")),
          "ConnectionAttemptFailed → 白名单复位提示");
    check(whitelist.contains(QString::fromUtf8("断电")),
          "白名单提示包含断电复位");
    check(whitelist.contains(QString::fromUtf8("10 秒")),
          "白名单提示包含长按 10 秒");

    check(bt::explainError(QStringLiteral("org.bluez.Error.AlreadyExists"), QString())
              .contains(QString::fromUtf8("已经配对")),
          "AlreadyExists → 提示直接连接");
    check(bt::explainError(QStringLiteral("org.bluez.Error.DoesNotExist"), QString())
              .contains(QString::fromUtf8("重新扫描")),
          "DoesNotExist → 提示重新扫描");
    check(bt::explainError(QStringLiteral("org.bluez.Error.AuthenticationFailed"), QString())
              .contains(QString::fromUtf8("移除")),
          "认证失败 → 提示先移除再配对");
    check(!bt::explainError(QStringLiteral("org.bluez.Error.Failed"),
                            QStringLiteral("Operation already in progress"))
               .isEmpty(),
          "未知错误也有可读文案");

    bt::DeviceInfo bs2;
    bs2.name = QStringLiteral("FlyDigi BS2PRO");
    check(bs2.isBs2Pro(), "FlyDigi BS2PRO 被识别为 BS2 Pro");

    bt::DeviceInfo other;
    other.name = QStringLiteral("EDIFIER BLE");
    check(!other.isBs2Pro(), "EDIFIER BLE 不会被误判成 BS2 Pro");

    bt::DeviceInfo unnamed;
    check(!unnamed.isBs2Pro(), "空名字不会被误判");

    bt::DeviceInfo listed;
    listed.name = QStringLiteral("FlyDigi BS2PRO");
    listed.mac = QStringLiteral("E5:66:E5:66:6C:0F");
    listed.paired = true;
    listed.connected = true;
    listed.trusted = true;
    listed.hasRssi = true;
    listed.rssi = -45;
    const QString text = listed.displayName();
    check(text.contains(QString::fromUtf8("已连接")) && text.contains(QString::fromUtf8("已配对"))
              && text.contains(QStringLiteral("-45 dBm")),
          "displayName 带上连接状态与信号强度");

    std::printf(failures == 0 ? "全部通过\n" : "%d 项失败\n", failures);
    return failures == 0 ? 0 : 1;
}
