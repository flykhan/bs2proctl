// GUI 与设备之间的桥梁：在后台线程里轮询状态、串行执行命令。
#pragma once

#include <QMetaType>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QThread>
#include <QVector>

#include <atomic>
#include <memory>
#include <mutex>

#include "core/curve.h"
#include "core/device.h"

// 界面需要的完整状态。
struct DeviceState {
    bool connected = false;
    QString bus;
    QString path;
    QString error;
    QString firmware;
    QString deviceId;
    int tier = 0;
    int maxGear = 0;
    int workMode = 0;
    QString modeName;
    int currentRpm = 0;
    int targetRpm = 0;
    QVector<int> gearTable{0, 0, 0, 0};
    bool rgb = false;
    bool autoRunning = false;
    double tempC = 0.0;
    QString tempLabel;
    // 自动温控的实时反馈。autoTargetRpm < 0 表示还没算过。
    double autoTargetRpm = -1.0;
    int autoIntervalMs = 5000;
    QString autoCurve;
};

Q_DECLARE_METATYPE(DeviceState)

// 发给工作线程的命令。
struct DeviceCommand {
    enum Kind {
        Refresh,
        SetGear,
        SetRpm,
        ExitRpm,
        SetRgb,
        SetLight,
        StartAuto,
        StopAuto,
        Reconnect,
    };

    Kind kind = Refresh;
    int number = 0;
    bool flag = false;
    QString text;
};

// 后台工作线程：串行访问 HID，避免并发写入导致应答错配。
class DeviceWorker : public QObject {
    Q_OBJECT

public:
    explicit DeviceWorker(QObject *parent = nullptr);
    ~DeviceWorker() override;

    // 线程安全地投递一条命令。
    void post(const DeviceCommand &command);

    // 请求工作线程退出。
    void stop() { stop_.store(true); }

public slots:
    void run();

signals:
    void stateChanged(const DeviceState &state);
    void errorOccurred(const QString &message);
    void infoMessage(const QString &message);
    // 自动温控每轮评估都会发一次，applied 表示这一轮是否真的下发了新转速。
    void autoTick(double tempC, int targetRpm, bool applied);

private:
    void process(const DeviceCommand &command);
    void refreshState();
    void ensureDevice();
    void closeDevice();

    std::mutex mutex_;
    QQueue<DeviceCommand> queue_;
    std::atomic<bool> stop_{false};

    std::unique_ptr<bs2pro::Device> device_;
    bs2pro::Bus bus_ = bs2pro::Bus::Unknown;

    // 自动温控状态。
    bool autoRunning_ = false;
    bs2pro::Curve autoCurve_;
    int autoIntervalMs_ = 5000;
    int autoHysteresis_ = 100;
    int autoCurrentRpm_ = -1;
    int autoLastTarget_ = -1;
    std::chrono::steady_clock::time_point autoNextTick_{};
};

// 管理线程生命周期。
class DeviceController : public QObject {
    Q_OBJECT

public:
    explicit DeviceController(QObject *parent = nullptr);
    ~DeviceController() override;

    void post(const DeviceCommand &command);

signals:
    void stateChanged(const DeviceState &state);
    void errorOccurred(const QString &message);
    void infoMessage(const QString &message);
    void autoTick(double tempC, int targetRpm, bool applied);

private:
    QThread thread_;
    DeviceWorker *worker_ = nullptr;
};
