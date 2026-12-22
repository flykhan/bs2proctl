#include "gui/devicecontroller.h"

#include <chrono>
#include <thread>

#include "core/sensor.h"

DeviceWorker::DeviceWorker(QObject *parent)
    : QObject(parent)
{
}

DeviceWorker::~DeviceWorker()
{
    closeDevice();
}

void DeviceWorker::post(const DeviceCommand &command)
{
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.enqueue(command);
}

void DeviceWorker::closeDevice()
{
    if (device_ && autoRunning_) {
        try {
            device_->exitRealtime();
        } catch (...) {
        }
    }
    autoRunning_ = false;
    device_.reset();
}

void DeviceWorker::ensureDevice()
{
    if (device_) {
        return;
    }
    const auto nodes = bs2pro::findDevices();
    if (nodes.empty()) {
        throw std::runtime_error("没有找到飞智 BS2 Pro（USB 或蓝牙）");
    }
    device_ = bs2pro::Device::open(nodes.front().path, nodes.front().bus);
}

void DeviceWorker::refreshState()
{
    DeviceState state;
    state.autoRunning = autoRunning_;
    state.autoIntervalMs = autoIntervalMs_;
    if (autoRunning_) {
        state.autoTargetRpm = autoLastTarget_;
        state.autoCurve = QString::fromStdString(bs2pro::formatCurve(autoCurve_));
    }

    try {
        ensureDevice();
        state.connected = true;
        state.bus = QString::fromUtf8(bs2pro::busName(device_->bus()));
        state.path = QString::fromStdString(device_->path());

        // 蓝牙断开后 hidraw 节点可能还在，但所有查询都会失败。
        // 用一个“至少有一条查询成功”的计数来判断设备是不是真的还在。
        int answered = 0;

        try {
            state.firmware = QString::fromStdString(device_->firmwareVersion());
            ++answered;
        } catch (const std::exception &e) {
            state.error = QString::fromUtf8(e.what());
        }
        try {
            state.deviceId = QString::fromStdString(device_->deviceId());
            ++answered;
        } catch (...) {
        }
        try {
            state.tier = device_->capability();
            state.maxGear = bs2pro::maxGearForFixedGear(state.tier);
            ++answered;
        } catch (...) {
        }
        try {
            state.workMode = device_->workMode();
            state.modeName = QString::fromStdString(bs2pro::workStateName(state.workMode));
            ++answered;
        } catch (...) {
        }
        try {
            const auto [current, target] = device_->rpmState();
            state.currentRpm = current;
            state.targetRpm = target;
            ++answered;
        } catch (...) {
        }
        try {
            const auto table = device_->gearTable();
            state.gearTable = {table[0], table[1], table[2], table[3]};
            ++answered;
        } catch (...) {
        }
        try {
            state.rgb = device_->rgbStatus();
            ++answered;
        } catch (...) {
        }

        if (answered == 0) {
            throw std::runtime_error("设备没有响应，可能已断开连接");
        }
    } catch (const std::exception &e) {
        state.connected = false;
        state.error = QString::fromUtf8(e.what());
        closeDevice();
    }

    try {
        const auto readings = bs2pro::temperatureCandidates();
        if (!readings.empty()) {
            state.tempC = readings.front().celsius;
            state.tempLabel = QString::fromStdString(readings.front().label);
        }
    } catch (...) {
    }

    emit stateChanged(state);
}

void DeviceWorker::process(const DeviceCommand &command)
{
    switch (command.kind) {
    case DeviceCommand::Refresh:
        refreshState();
        return;

    case DeviceCommand::SetGear: {
        ensureDevice();
        device_->setFixedGear(command.number);
        // 固件刚处理完 0x08 时会丢弃紧跟着到达的 0x25。
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        emit infoMessage(QString("已切到 %1 档").arg(command.number));
        break;
    }
    case DeviceCommand::SetRpm: {
        ensureDevice();
        device_->enterRealtime();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        device_->setRealtimeRpm(command.number);
        emit infoMessage(QString("目标转速 %1 RPM").arg(command.number));
        break;
    }
    case DeviceCommand::ExitRpm: {
        ensureDevice();
        device_->exitRealtime();
        emit infoMessage("已退出实时转速");
        break;
    }
    case DeviceCommand::SetRgb: {
        ensureDevice();
        device_->setRgb(command.flag);
        emit infoMessage(command.flag ? "灯效已开启" : "灯效已关闭");
        break;
    }
    case DeviceCommand::SetLight: {
        ensureDevice();
        device_->setGearLight(command.flag);
        emit infoMessage(command.flag ? "档位灯已开启" : "档位灯已关闭");
        break;
    }
    case DeviceCommand::StartAuto: {
        ensureDevice();
        autoCurve_ = bs2pro::parseCurve(command.text.toStdString());
        autoRunning_ = true;
        autoCurrentRpm_ = -1;
        autoLastTarget_ = -1;
        autoNextTick_ = std::chrono::steady_clock::time_point{};
        device_->enterRealtime();
        emit infoMessage(QString("自动温控已启动：%1").arg(QString::fromStdString(bs2pro::formatCurve(autoCurve_))));
        break;
    }
    case DeviceCommand::StopAuto: {
        if (device_) {
            try {
                device_->exitRealtime();
            } catch (...) {
            }
        }
        autoRunning_ = false;
        autoCurrentRpm_ = -1;
        autoLastTarget_ = -1;
        emit infoMessage("自动温控已停止");
        break;
    }
    case DeviceCommand::Reconnect: {
        closeDevice();
        ensureDevice();
        emit infoMessage("已重新连接设备");
        break;
    }
    }

    refreshState();
}

void DeviceWorker::run()
{
    // 先立即刷新一次，让界面尽快显示状态。
    refreshState();

    auto lastPoll = std::chrono::steady_clock::now();

    while (!stop_.load()) {
        DeviceCommand command;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!queue_.isEmpty()) {
                command = queue_.dequeue();
            } else {
                command.kind = DeviceCommand::Refresh;
            }
        }

        if (command.kind != DeviceCommand::Refresh) {
            try {
                process(command);
            } catch (const std::exception &e) {
                emit errorOccurred(QString::fromUtf8(e.what()));
            }
            lastPoll = std::chrono::steady_clock::now();
            continue;
        }

        // 自动温控：按间隔更新转速。
        if (autoRunning_ && device_) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= autoNextTick_) {
                try {
                    const double temp = bs2pro::cpuTemperature();
                    const int target = bs2pro::rpmForTemp(autoCurve_, temp);
                    const bool changed =
                        autoCurrentRpm_ < 0 || std::abs(target - autoCurrentRpm_) >= autoHysteresis_;
                    if (changed) {
                        device_->setRealtimeRpm(target);
                        autoCurrentRpm_ = target;
                        emit infoMessage(QString("自动温控：%1℃ → %2 RPM")
                                             .arg(temp, 0, 'f', 1)
                                             .arg(target));
                        // 立刻回读一次：界面上"设备目标转速"马上跟着变，
                        // 不用等下一个 2 秒轮询。
                        refreshState();
                    }
                    autoLastTarget_ = target;
                    emit autoTick(temp, target, changed);
                } catch (const std::exception &e) {
                    emit errorOccurred(QString::fromUtf8(e.what()));
                }
                autoNextTick_ = now + std::chrono::milliseconds(autoIntervalMs_);
            }
        }

        // 每 2 秒刷新一次状态。
        const auto sincePoll = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - lastPoll);
        if (sincePoll.count() >= 2000) {
            refreshState();
            lastPoll = std::chrono::steady_clock::now();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

DeviceController::DeviceController(QObject *parent)
    : QObject(parent)
{
    worker_ = new DeviceWorker;
    worker_->moveToThread(&thread_);

    connect(&thread_, &QThread::started, worker_, &DeviceWorker::run);
    connect(worker_, &DeviceWorker::stateChanged, this, &DeviceController::stateChanged);
    connect(worker_, &DeviceWorker::errorOccurred, this, &DeviceController::errorOccurred);
    connect(worker_, &DeviceWorker::infoMessage, this, &DeviceController::infoMessage);
    connect(worker_, &DeviceWorker::autoTick, this, &DeviceController::autoTick);

    thread_.start();
}

DeviceController::~DeviceController()
{
    if (worker_) {
        worker_->stop();
    }
    thread_.quit();
    // run() 可能正卡在设备查询里（单次查询超时 1.5s），给足时间。
    if (!thread_.wait(5000)) {
        qWarning("DeviceWorker 线程没在 5 秒内退出");
    }
    delete worker_;
    worker_ = nullptr;
}

void DeviceController::post(const DeviceCommand &command)
{
    // 直接调用：DeviceWorker::post() 内部有 std::mutex，跨线程调用是安全的。
    //
    // 这里曾经用 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 把 functor
    // 投到 worker 线程的事件循环——那是错的：DeviceWorker::run() 是个永不返回的
    // while 循环，从不回到事件循环，所有命令都被静默丢弃（读状态正常是因为
    // run() 自己会调 refreshState()，跟命令队列无关）。
    if (worker_) {
        worker_->post(command);
    }
}
