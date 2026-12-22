#include "gui/bluetoothmanager.h"

#include <algorithm>

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QTimer>

namespace {

constexpr auto kService = "org.bluez";
constexpr auto kObjectManager = "org.freedesktop.DBus.ObjectManager";
constexpr auto kAdapterIface = "org.bluez.Adapter1";
constexpr auto kDeviceIface = "org.bluez.Device1";

bool g_typesRegistered = false;

void ensureTypes()
{
    if (g_typesRegistered) {
        return;
    }
    qDBusRegisterMetaType<bt::InterfaceMap>();
    qDBusRegisterMetaType<bt::ObjectMap>();
    g_typesRegistered = true;
}

QString pathOf(const QVariant &value)
{
    return value.value<QDBusObjectPath>().path();
}

} // namespace

BluetoothManager::BluetoothManager(QObject *parent)
    : QObject(parent)
{
    ensureTypes();

    const QDBusConnection bus = QDBusConnection::systemBus();
    available_ = bus.isConnected();
    if (available_) {
        QDBusInterface manager(kService, QStringLiteral("/"), QString::fromLatin1(kObjectManager), bus);
        available_ = manager.isValid();
    }

    pollTimer_ = new QTimer(this);
    pollTimer_->setInterval(2500);
    connect(pollTimer_, &QTimer::timeout, this, &BluetoothManager::refresh);

    discoveryTimer_ = new QTimer(this);
    discoveryTimer_->setSingleShot(true);
    connect(discoveryTimer_, &QTimer::timeout, this, &BluetoothManager::stopDiscovery);

    autoTimer_ = new QTimer(this);
    autoTimer_->setInterval(1000);
    connect(autoTimer_, &QTimer::timeout, this, &BluetoothManager::autoStep);

    if (available_) {
        pollTimer_->start();
        refresh();
    }
}

void BluetoothManager::refresh()
{
    if (!available_) {
        return;
    }
    loadObjects();
}

void BluetoothManager::loadObjects()
{
    QDBusInterface manager(kService, QStringLiteral("/"), QString::fromLatin1(kObjectManager),
                           QDBusConnection::systemBus());
    if (!manager.isValid()) {
        available_ = false;
        pollTimer_->stop();
        emit notice(QStringLiteral("蓝牙服务不可用：org.bluez 没有响应，确认 bluetoothd 在跑。"));
        return;
    }

    QDBusPendingReply<bt::ObjectMap> reply = manager.asyncCall(QStringLiteral("GetManagedObjects"));
    auto *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, reply](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (reply.isError()) {
                    return;
                }
                applyObjects(reply.value());
            });
}

void BluetoothManager::applyObjects(const bt::ObjectMap &objects)
{
    QVector<bt::AdapterInfo> adapters;
    QVector<bt::DeviceInfo> devices;

    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QString path = it.key().path();
        const bt::InterfaceMap &interfaces = it.value();

        const auto adapterIt = interfaces.constFind(QString::fromLatin1(kAdapterIface));
        if (adapterIt != interfaces.constEnd()) {
            const QVariantMap adapter = adapterIt.value();
            bt::AdapterInfo info;
            info.path = path;
            info.name = adapter.value(QStringLiteral("Name")).toString();
            info.powered = adapter.value(QStringLiteral("Powered")).toBool();
            info.discovering = adapter.value(QStringLiteral("Discovering")).toBool();
            adapters.push_back(info);
        }

        const auto deviceIt = interfaces.constFind(QString::fromLatin1(kDeviceIface));
        if (deviceIt != interfaces.constEnd()) {
            const QVariantMap device = deviceIt.value();
            bt::DeviceInfo info;
            info.path = path;
            info.adapterPath = pathOf(device.value(QStringLiteral("Adapter")));
            info.mac = device.value(QStringLiteral("Address")).toString();
            info.name = device.value(QStringLiteral("Name")).toString();
            if (info.name.isEmpty()) {
                info.name = device.value(QStringLiteral("Alias")).toString();
            }
            info.paired = device.value(QStringLiteral("Paired")).toBool();
            info.connected = device.value(QStringLiteral("Connected")).toBool();
            info.trusted = device.value(QStringLiteral("Trusted")).toBool();
            info.blocked = device.value(QStringLiteral("Blocked")).toBool();
            info.servicesResolved = device.value(QStringLiteral("ServicesResolved")).toBool();
            const QVariant rssi = device.value(QStringLiteral("RSSI"));
            info.hasRssi = rssi.isValid();
            info.rssi = rssi.toInt();
            devices.push_back(info);
        }
    }

    std::sort(devices.begin(), devices.end(), [](const bt::DeviceInfo &a, const bt::DeviceInfo &b) {
        if (a.isBs2Pro() != b.isBs2Pro()) {
            return a.isBs2Pro();
        }
        if (a.connected != b.connected) {
            return a.connected;
        }
        if (a.paired != b.paired) {
            return a.paired;
        }
        return a.name < b.name;
    });

    adapters_ = adapters;
    devices_ = devices;

    const QString current = signature();
    if (current != signature_) {
        signature_ = current;
        emit updated();
    }
}

QString BluetoothManager::signature() const
{
    QString out;
    for (const auto &adapter : adapters_) {
        out += QStringLiteral("A%1|%2|%3;").arg(adapter.path).arg(adapter.powered).arg(adapter.discovering);
    }
    for (const auto &device : devices_) {
        out += QStringLiteral("D%1|%2|%3|%4|%5|%6|%7|%8;")
                   .arg(device.path, device.name, device.mac)
                   .arg(device.paired)
                   .arg(device.connected)
                   .arg(device.trusted)
                   .arg(device.blocked)
                   .arg(device.rssi);
    }
    return out;
}

QString BluetoothManager::primaryAdapterPath() const
{
    for (const auto &adapter : adapters_) {
        if (adapter.powered) {
            return adapter.path;
        }
    }
    return adapters_.isEmpty() ? QString() : adapters_.front().path;
}

void BluetoothManager::setBusy(bool busy, const QString &what)
{
    if (busy_ == busy) {
        return;
    }
    busy_ = busy;
    if (busy) {
        emit operationStarted(what);
    }
}

void BluetoothManager::startDiscovery(int durationMs)
{
    if (!available_) {
        emit notice(QStringLiteral("蓝牙服务不可用，没法扫描。"));
        return;
    }
    const QString adapterPath = primaryAdapterPath();
    if (adapterPath.isEmpty()) {
        emit notice(QStringLiteral("没有找到蓝牙适配器。"));
        return;
    }

    QDBusInterface adapter(kService, adapterPath, QString::fromLatin1(kAdapterIface),
                           QDBusConnection::systemBus());
    QDBusPendingReply<> reply = adapter.asyncCall(QStringLiteral("StartDiscovery"));
    auto *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, reply, durationMs](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (reply.isError()) {
                    emit notice(bt::explainError(reply.error().name(), reply.error().message()));
                    return;
                }
                discoveryRunning_ = true;
                emit discoveryChanged(true);
                discoveryTimer_->start(qMax(3000, durationMs));
                emit notice(QStringLiteral("正在扫描附近的蓝牙设备…"));
            });
}

void BluetoothManager::stopDiscovery()
{
    if (!available_) {
        return;
    }
    const QString adapterPath = primaryAdapterPath();
    if (adapterPath.isEmpty()) {
        return;
    }
    discoveryTimer_->stop();

    QDBusInterface adapter(kService, adapterPath, QString::fromLatin1(kAdapterIface),
                           QDBusConnection::systemBus());
    QDBusPendingReply<> reply = adapter.asyncCall(QStringLiteral("StopDiscovery"));
    auto *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (discoveryRunning_) {
                    discoveryRunning_ = false;
                    emit discoveryChanged(false);
                }
            });
}

void BluetoothManager::deviceCall(const QString &path, const QString &interface,
                                  const QString &method, const QVariantList &args,
                                  const QString &what, Done done)
{
    if (!available_) {
        const QString message = QStringLiteral("蓝牙服务不可用：请确认 bluetoothd 正在运行。");
        emit notice(message);
        if (done) {
            done(false, message);
        }
        return;
    }

    QDBusInterface target(kService, path, interface, QDBusConnection::systemBus());
    if (!target.isValid()) {
        const QString message = QStringLiteral("这个设备已经从蓝牙列表里消失了，重新扫描一次。");
        emit operationFinished(what, false, message);
        if (done) {
            done(false, message);
        }
        return;
    }

    setBusy(true, what);

    QDBusPendingReply<> reply = args.isEmpty() ? target.asyncCall(method)
                                               : target.asyncCall(method, args.at(0));
    auto *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, reply, what, done](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                setBusy(false, QString());
                if (reply.isError()) {
                    const QString message =
                        bt::explainError(reply.error().name(), reply.error().message());
                    emit operationFinished(what, false, message);
                    emit notice(message);
                    if (done) {
                        done(false, message);
                    }
                    return;
                }
                emit operationFinished(what, true, QString());
                if (done) {
                    done(true, QString());
                }
            });
}

void BluetoothManager::pairDevice(const QString &path)
{
    deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Pair"), {},
               QStringLiteral("配对"), nullptr);
}

void BluetoothManager::connectDevice(const QString &path)
{
    deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Connect"), {},
               QStringLiteral("连接"), nullptr);
}

void BluetoothManager::disconnectDevice(const QString &path)
{
    deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Disconnect"), {},
               QStringLiteral("断开"), nullptr);
}

void BluetoothManager::setTrusted(const QString &path, bool trusted)
{
    setTrustedProperty(path, trusted, nullptr);
}

void BluetoothManager::setTrustedProperty(const QString &path, bool trusted, Done done)
{
    if (!available_) {
        if (done) {
            done(false, QStringLiteral("蓝牙服务不可用。"));
        }
        return;
    }

    QDBusInterface properties(kService, path, QStringLiteral("org.freedesktop.DBus.Properties"),
                              QDBusConnection::systemBus());
    if (!properties.isValid()) {
        if (done) {
            done(false, QStringLiteral("设备已经不在了。"));
        }
        return;
    }

    QDBusPendingReply<> reply = properties.asyncCall(
        QStringLiteral("Set"), QString::fromLatin1(kDeviceIface), QStringLiteral("Trusted"),
        QVariant::fromValue(QDBusVariant(trusted)));
    auto *watcher = new QDBusPendingCallWatcher(reply, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [reply, done](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (done) {
                    done(!reply.isError(), reply.error().message());
                }
            });
}

void BluetoothManager::removeDevice(const QString &path)
{
    QString adapterPath;
    for (const auto &device : devices_) {
        if (device.path == path && !device.adapterPath.isEmpty()) {
            adapterPath = device.adapterPath;
            break;
        }
    }
    if (adapterPath.isEmpty()) {
        adapterPath = primaryAdapterPath();
    }
    if (adapterPath.isEmpty()) {
        emit notice(QStringLiteral("没有找到蓝牙适配器。"));
        return;
    }

    deviceCall(adapterPath, QString::fromLatin1(kAdapterIface), QStringLiteral("RemoveDevice"),
               {QVariant::fromValue(QDBusObjectPath(path))}, QStringLiteral("移除设备"), nullptr);
}

void BluetoothManager::connectBs2Pro()
{
    if (autoActive_) {
        return;
    }
    autoActive_ = true;
    autoClock_.start();
    emit notice(QStringLiteral("正在寻找飞智 BS2 Pro…"));
    autoTimer_->start();
    autoStep();
}

void BluetoothManager::autoStep()
{
    if (!autoActive_) {
        return;
    }
    if (autoClock_.elapsed() > 60000) {
        autoActive_ = false;
        autoTimer_->stop();
        stopDiscovery();
        const QString message = QStringLiteral(
            "自动连接超时：没找到飞智 BS2 Pro。\n"
            "确认散热器已通电并在广播；如果扫描能看到设备却配对失败，"
            "说明它卡在白名单状态，需要断电复位 + 长按电源键 10 秒。");
        emit notice(message);
        emit operationFinished(QStringLiteral("一键连接"), false, message);
        return;
    }

    const bt::DeviceInfo *target = nullptr;
    for (const auto &device : devices_) {
        if (device.isBs2Pro()) {
            target = &device;
            break;
        }
    }

    if (target == nullptr) {
        if (!discoveryRunning_ && autoClock_.elapsed() > 3000) {
            startDiscovery(15000);
        }
        return;
    }

    const QString path = target->path;
    const QString mac = target->mac;
    const bool paired = target->paired;
    const bool connected = target->connected;

    autoActive_ = false;
    autoTimer_->stop();
    stopDiscovery();

    if (connected) {
        emit notice(QStringLiteral("BS2 Pro 已经连上了（%1），去“风扇”页就能控制。").arg(mac));
        emit operationFinished(QStringLiteral("一键连接"), true, QString());
        return;
    }
    if (paired) {
        emit notice(QStringLiteral("找到 BS2 Pro（%1），正在连接…").arg(mac));
        deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Connect"), {},
                   QStringLiteral("连接 BS2 Pro"), nullptr);
        return;
    }

    emit notice(QStringLiteral("找到 BS2 Pro（%1），正在配对…").arg(mac));
    deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Pair"), {},
               QStringLiteral("配对 BS2 Pro"),
               [this, path](bool ok, const QString &error) {
                   if (!ok) {
                       Q_UNUSED(error);
                       return;
                   }
                   setTrustedProperty(path, true, [this, path](bool trusted, const QString &why) {
                       Q_UNUSED(trusted);
                       Q_UNUSED(why);
                       deviceCall(path, QString::fromLatin1(kDeviceIface), QStringLiteral("Connect"), {},
                                  QStringLiteral("连接 BS2 Pro"), nullptr);
                   });
               });
}
