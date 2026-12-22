// bs2pro-gui —— 飞智 BS2 Pro 控制台图形界面。
#include <QApplication>
#include <QIcon>
#include <QTextStream>

#include "gui/mainwindow.h"

#ifndef BS2PRO_VERSION
#define BS2PRO_VERSION "0.3.0"
#endif

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "--help" || arg == "-h") {
            QTextStream out(stdout);
            out << "用法 / Usage: bs2pro-gui [选项/options]\n\n"
                   "飞智 BS2 Pro 散热器图形控制界面。\n\n"
                   "选项 / Options:\n"
                   "  -h, --help     显示此帮助信息 / Show this help\n"
                   "  -V, --version  显示版本信息 / Show version\n";
            return 0;
        }
        if (arg == "--version" || arg == "-V") {
            QTextStream out(stdout);
            out << "bs2pro-gui " << BS2PRO_VERSION << '\n';
            return 0;
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("bs2pro-gui");
    QApplication::setApplicationDisplayName("bs2pro");
    QApplication::setOrganizationName("bs2proctl");
    QApplication::setApplicationVersion(BS2PRO_VERSION);
    QApplication::setDesktopFileName("bs2pro-gui");

    // 深色主题在 MainWindow 的构造函数里设置。
    MainWindow window;
    window.show();
    return QApplication::exec();
}
