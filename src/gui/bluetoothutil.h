// 蓝牙相关的纯数据与文案，不依赖 D-Bus，方便单独做单元测试。
#pragma once

#include <QString>
#include <QStringList>

namespace bt {

// 一个 BlueZ 设备。
struct DeviceInfo {
    QString path;         // /org/bluez/hci0/dev_XX_XX_...
    QString adapterPath;  // /org/bluez/hci0
    QString mac;
    QString name;
    bool paired = false;
    bool connected = false;
    bool trusted = false;
    bool blocked = false;
    bool servicesResolved = false;
    int rssi = 0;
    bool hasRssi = false;

    // 飞智 BS2 Pro 的广播名是 "FlyDigi BS2PRO"（复位后 MAC 会变，名字不会）。
    bool isBs2Pro() const
    {
        const QString lower = name.toLower();
        return lower.contains(QStringLiteral("flydigi"))
            || lower.contains(QStringLiteral("bs2pro"))
            || lower.contains(QStringLiteral("bs2 pro"));
    }

    // 列表里显示的一行字。
    QString displayName() const
    {
        QString text = name.isEmpty() ? mac : name;
        QStringList flags;
        if (connected) {
            flags << QStringLiteral("已连接");
        }
        if (paired) {
            flags << QStringLiteral("已配对");
        }
        if (trusted) {
            flags << QStringLiteral("已信任");
        }
        if (blocked) {
            flags << QStringLiteral("已屏蔽");
        }
        if (!flags.isEmpty()) {
            text += QStringLiteral("  ·  ") + flags.join(QStringLiteral(" · "));
        }
        if (hasRssi && rssi != 0) {
            text += QStringLiteral("  ·  %1 dBm").arg(rssi);
        }
        return text;
    }
};

// 一个 BlueZ 适配器。
struct AdapterInfo {
    QString path;
    QString name;
    bool powered = false;
    bool discovering = false;
};

// 把 BlueZ 的 D-Bus 错误翻译成用户能照着做的建议。
inline QString explainError(const QString &errorName, const QString &errorMessage)
{
    const QString text = errorMessage.trimmed();

    if (errorName.endsWith(QStringLiteral(".ConnectionAttemptFailed"))
        || text.contains(QStringLiteral("ConnectionAttemptFailed"))) {
        return QStringLiteral(
            "配对失败：设备卡在白名单广播状态（只接受已绑定主机，主机侧删掉密钥也没用）。\n"
            "处理办法：\n"
            "  1. 给散热器断电复位——拔掉充电器/USB，再插上；\n"
            "  2. 长按电源键约 10 秒，清掉设备本体的配对列表（档位灯会闪烁）；\n"
            "  3. 回到这里重新扫描并配对。\n"
            "复位后 MAC 可能会变，以扫描到的为准。");
    }
    if (errorName.endsWith(QStringLiteral(".AlreadyExists"))
        || errorName.endsWith(QStringLiteral(".AlreadyPaired"))) {
        return QStringLiteral("这台设备已经配对过了，直接点“连接”即可。");
    }
    if (errorName.endsWith(QStringLiteral(".AlreadyConnected"))) {
        return QStringLiteral("设备已经连上了，不需要重复连接。");
    }
    if (errorName.contains(QStringLiteral("AuthenticationFailed"))
        || errorName.contains(QStringLiteral("AuthenticationCanceled"))
        || errorName.contains(QStringLiteral("AuthenticationRejected"))
        || errorName.contains(QStringLiteral("AuthenticationTimeout"))) {
        return QStringLiteral(
            "配对认证失败：设备拒绝了这次配对。\n"
            "先点“移除”删掉这条配对记录，再重新扫描配对。");
    }
    if (errorName.endsWith(QStringLiteral(".InProgress"))) {
        return QStringLiteral("上一步还没结束，等几秒再试。");
    }
    if (errorName.endsWith(QStringLiteral(".DoesNotExist"))) {
        return QStringLiteral("设备已经不在了（可能断电或走远了），重新扫描一次。");
    }
    if (errorName.endsWith(QStringLiteral(".NotReady"))) {
        return QStringLiteral("蓝牙适配器还没准备好，先确认蓝牙已开启。");
    }
    if (errorName.endsWith(QStringLiteral(".NotPermitted"))) {
        return QStringLiteral("系统拒绝了这次操作，检查 polkit/权限设置。");
    }
    if (errorName.endsWith(QStringLiteral(".NotCapable"))) {
        return QStringLiteral("当前蓝牙适配器不支持这个操作。");
    }
    if (errorName.endsWith(QStringLiteral(".Failed")) || errorName.endsWith(QStringLiteral(".NotAvailable"))) {
        if (text.contains(QStringLiteral("not available"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("unreachable"), Qt::CaseInsensitive)) {
            return QStringLiteral(
                "连不上设备：它可能已经断电、走远了，或者正被别的设备占用。\n"
                "确认散热器通电且不在别的电脑上连接，然后重试。");
        }
        return QStringLiteral("操作失败：%1").arg(text.isEmpty() ? errorName : text);
    }
    if (!text.isEmpty()) {
        return QStringLiteral("%1（%2）").arg(text, errorName);
    }
    return QStringLiteral("蓝牙操作失败：%1").arg(errorName);
}

} // namespace bt
