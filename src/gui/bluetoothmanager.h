// 蓝牙连接管理：用 QtDBus 直接调 BlueZ，不需要解析 bluetoothctl 的输出。
#pragma once

#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <functional>

#include "gui/bluetoothutil.h"

namespace bt {

using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;

} // namespace bt

Q_DECLARE_METATYPE(bt::InterfaceMap)
Q_DECLARE_METATYPE(bt::ObjectMap)

class QTimer;

// 驱动 org.bluez 的适配器 / 设备。
//
// 设计取舍：
//   * 状态靠定时 GetManagedObjects 轮询（一次系统总线调用，毫秒级），
//     不依赖信号订阅，少一堆 QDBusMessage 槽函数的坑；
//   * 动作（配对/连接/断开/移除）走异步调用，不阻塞界面；
//   * 所有错误都翻译成中文建议（见 bt::explainError）。
class BluetoothManager : public QObject {
    Q_OBJECT

public:
    explicit BluetoothManager(QObject *parent = nullptr);

    // 系统总线 + org.bluez 是否可用。
    bool isAvailable() const { return available_; }
    bool busy() const { return busy_; }
    bool discoveryRunning() const { return discoveryRunning_; }

    QVector<bt::AdapterInfo> adapters() const { return adapters_; }
    QVector<bt::DeviceInfo> devices() const { return devices_; }

    // 重新拉取一次全部对象。
    void refresh();

    // 开始扫描，durationMs 后自动停止。
    void startDiscovery(int durationMs = 20000);
    void stopDiscovery();

    void pairDevice(const QString &path);
    void connectDevice(const QString &path);
    void disconnectDevice(const QString &path);
    void removeDevice(const QString &path);
    void setTrusted(const QString &path, bool trusted);

    // 一键：扫描 → 找到 BS2 Pro → 配对 → 信任 → 连接。
    void connectBs2Pro();

signals:
    // 设备/适配器列表有变化。
    void updated();
    void discoveryChanged(bool running);
    void operationStarted(const QString &what);
    void operationFinished(const QString &what, bool ok, const QString &message);
    // 给人看的提示（成功或失败都走这里）。
    void notice(const QString &message);

private:
    using Done = std::function<void(bool ok, const QString &error)>;

    void loadObjects();
    void applyObjects(const bt::ObjectMap &objects);
    void deviceCall(const QString &path, const QString &interface, const QString &method,
                    const QVariantList &args, const QString &what, Done done);
    void setTrustedProperty(const QString &path, bool trusted, Done done);
    void autoStep();
    QString primaryAdapterPath() const;
    QString signature() const;
    void setBusy(bool busy, const QString &what);

    bool available_ = false;
    bool busy_ = false;
    bool discoveryRunning_ = false;
    bool autoActive_ = false;

    QVector<bt::AdapterInfo> adapters_;
    QVector<bt::DeviceInfo> devices_;
    QString signature_;

    QTimer *pollTimer_ = nullptr;
    QTimer *discoveryTimer_ = nullptr;
    QTimer *autoTimer_ = nullptr;
    QElapsedTimer autoClock_;
};
