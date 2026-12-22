// bs2pro-gui —— 飞智 BS2 Pro 控制台图形界面。
#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include <QTextStream>
#include <QTimer>

#include <unistd.h>

#include "gui/mainwindow.h"

#ifndef BS2PRO_VERSION
#define BS2PRO_VERSION "0.3.0"
#endif

namespace {

// 从内嵌资源里拼出多尺寸图标，让任务栏/托盘/Alt-Tab 都能拿到合适分辨率。
QIcon applicationIcon()
{
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
        icon.addFile(QString(":/icons/bs2pro-%1.png").arg(size));
    }
    return icon;
}

} // namespace

int main(int argc, char *argv[])
{
    enum class Mode { Normal, SelfTest, BluetoothSelfTest };
    Mode mode = Mode::Normal;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "--help" || arg == "-h") {
            QTextStream out(stdout);
            out << "用法 / Usage: bs2pro-gui [选项/options]\n\n"
                   "飞智 BS2 Pro 散热器图形控制界面。\n\n"
                   "选项 / Options:\n"
                   "  -h, --help     显示此帮助信息 / Show this help\n"
                   "  -V, --version  显示版本信息 / Show version\n"
                   "  --self-test    启动后自动点一遍所有按钮并把结果打到 stdout\n"
                   "                 （用于在 SSH/Wayland 里自动化验证真实设备行为）\n"
                   "  --self-test-bt 蓝牙专项自测：断开 → 一键连接 → 确认节点恢复\n";
            return 0;
        }
        if (arg == "--version" || arg == "-V") {
            QTextStream out(stdout);
            out << "bs2pro-gui " << BS2PRO_VERSION << '\n';
            return 0;
        }
        if (arg == "--self-test") {
            mode = Mode::SelfTest;
        }
        if (arg == "--self-test-bt") {
            mode = Mode::BluetoothSelfTest;
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("bs2pro-gui");
    QApplication::setApplicationDisplayName("bs2pro");
    QApplication::setOrganizationName("bs2proctl");
    QApplication::setApplicationVersion(BS2PRO_VERSION);
    QApplication::setDesktopFileName("bs2pro-gui");
    QApplication::setWindowIcon(applicationIcon());

    // 单实例锁：两个实例会同时往同一个 HID 设备写转速，互相打架
    // （实测会出现"刚设好的目标转速过两秒就被改成别的值"）。
    QLockFile instanceLock(QDir::tempPath()
                           + QStringLiteral("/bs2pro-gui-%1.lock").arg(static_cast<qulonglong>(::getuid())));
    instanceLock.setStaleLockTime(0);
    if (!instanceLock.tryLock(200)) {
        if (mode == Mode::Normal) {
            QMessageBox::warning(nullptr, QStringLiteral("bs2pro"),
                                 QStringLiteral("已经有一个 bs2pro-gui 在运行了。\n"
                                                "两个实例会同时写同一个设备、互相抢转速，所以这里直接退出。"));
        } else {
            QTextStream err(stderr);
            err << "已经有另一个 bs2pro-gui 在运行，自测结果会不可靠，已退出。\n"
                << "先关掉那个窗口（或者等它跑完）再试。\n";
        }
        return 2;
    }

    // 深色主题在 MainWindow 的构造函数里设置。
    MainWindow window;
    window.show();

    if (mode != Mode::Normal) {
        // 自测跑在嵌套事件循环里，跑完直接退出并返回失败项数量。
        QTimer::singleShot(400, &window, [&window, mode] {
            QCoreApplication::exit(mode == Mode::SelfTest ? window.runSelfTest()
                                                          : window.runBluetoothSelfTest());
        });
    }

    return QApplication::exec();
}
