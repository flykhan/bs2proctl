// 回归测试：DeviceController::post() 必须真的把命令送到 worker 线程。
//
// 曾经的 bug：post() 用 QMetaObject::invokeMethod(..., Qt::QueuedConnection)
// 把 functor 投到 worker 线程的事件循环，但 DeviceWorker::run() 是个永不返回的
// while 循环，从不回到事件循环，所以所有命令都被静默丢弃——读状态正常只是因为
// run() 自己会调 refreshState()，跟命令队列无关。
//
// 这个测试不需要真实设备：DeviceCommand::StopAuto 不碰硬件，worker 会直接回一条
// infoMessage。如果 post() 是坏的，这条消息永远不会来。
#include <QCoreApplication>
#include <QEventLoop>
#include <QStringList>
#include <QTimer>
#include <cstdio>

#include "gui/devicecontroller.h"

namespace {

int failures = 0;

void check(bool ok, const QString &what)
{
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toUtf8().constData());
    if (!ok) {
        ++failures;
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    std::printf("post() 命令投递回归测试\n");

    QStringList messages;
    QStringList errors;

    DeviceController controller;
    QObject::connect(&controller, &DeviceController::infoMessage, &app,
                     [&messages](const QString &message) { messages << message; });
    QObject::connect(&controller, &DeviceController::errorOccurred, &app,
                     [&errors](const QString &message) { errors << message; });

    // 连续投 3 条 StopAuto，验证投递 + 串行执行。
    for (int i = 0; i < 3; ++i) {
        DeviceCommand command;
        command.kind = DeviceCommand::StopAuto;
        controller.post(command);
    }

    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    QObject::connect(
        &controller, &DeviceController::infoMessage, &loop,
        [&loop, &messages](const QString &) {
            if (messages.size() >= 3) {
                loop.quit();
            }
        },
        Qt::QueuedConnection);
    loop.exec();

    check(messages.size() >= 3,
          QString("3 条 StopAuto 全部送达（收到 %1 条）").arg(messages.size()));
    check(messages.size() >= 1 && messages.first().contains(QString::fromUtf8("自动温控已停止")),
          "回执内容正确");

    // Reconnect 走的是 closeDevice() + ensureDevice()：有设备就重开成功，
    // 没设备就报可读错误。两种情况都算通过，关键是命令真的被执行了、没有卡住。
    messages.clear();
    errors.clear();
    DeviceCommand reconnect;
    reconnect.kind = DeviceCommand::Reconnect;
    controller.post(reconnect);

    QEventLoop loop2;
    QTimer::singleShot(5000, &loop2, &QEventLoop::quit);
    QObject::connect(&controller, &DeviceController::errorOccurred, &loop2,
                     [&loop2](const QString &) { loop2.quit(); }, Qt::QueuedConnection);
    QObject::connect(&controller, &DeviceController::infoMessage, &loop2,
                     [&loop2](const QString &) { loop2.quit(); }, Qt::QueuedConnection);
    loop2.exec();

    const bool reconnected =
        !errors.isEmpty() || (!messages.isEmpty() && messages.last().contains(QString::fromUtf8("重新连接")));
    check(reconnected, "Reconnect 命令真的被执行了（有设备重开成功 / 无设备报可读错误）");
    if (!errors.isEmpty()) {
        std::printf("       错误信息：%s\n", errors.first().toUtf8().constData());
    }
    if (!messages.isEmpty()) {
        std::printf("       回执：%s\n", messages.last().toUtf8().constData());
    }

    std::printf(failures == 0 ? "全部通过\n" : "%d 项失败\n", failures);
    return failures == 0 ? 0 : 1;
}
