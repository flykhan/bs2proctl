#include "gui/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFont>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QProcess>
#include <QSignalBlocker>
#include <QSlider>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTextEdit>
#include <QTextStream>
#include <QTime>
#include <QTimer>

#include <functional>

#include "core/commands.h"
#include "gui/bluetoothmanager.h"
#include "gui/curvewidget.h"

namespace {

// 深色主题，和 CLI 的终端输出保持一致的观感。
void applyDarkTheme(QApplication &app)
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(13, 15, 19));
    palette.setColor(QPalette::WindowText, QColor(230, 234, 240));
    palette.setColor(QPalette::Base, QColor(22, 26, 33));
    palette.setColor(QPalette::AlternateBase, QColor(28, 33, 41));
    palette.setColor(QPalette::ToolTipBase, QColor(230, 234, 240));
    palette.setColor(QPalette::ToolTipText, QColor(13, 15, 19));
    palette.setColor(QPalette::Text, QColor(230, 234, 240));
    palette.setColor(QPalette::Button, QColor(28, 33, 41));
    palette.setColor(QPalette::ButtonText, QColor(230, 234, 240));
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Highlight, QColor(45, 212, 191));
    palette.setColor(QPalette::HighlightedText, QColor(13, 15, 19));
    palette.setColor(QPalette::Mid, QColor(38, 44, 55));
    app.setPalette(palette);

    app.setStyleSheet(R"(
        QMainWindow, QWidget { background: #0d0f13; }
        QTabWidget::pane {
            border: 1px solid #262c37; border-radius: 10px; background: #161a21;
        }
        QTabBar::tab {
            background: transparent; color: #8b95a5; padding: 9px 20px;
            border: 1px solid transparent; border-bottom: none;
            border-top-left-radius: 8px; border-top-right-radius: 8px;
        }
        QTabBar::tab:selected { color: #2dd4bf; background: #161a21; border-color: #262c37; }
        QTabBar::tab:hover:!selected { color: #e6eaf0; }
        QGroupBox {
            border: 1px solid #262c37; border-radius: 10px; margin-top: 14px;
            padding: 14px; background: #161a21;
        }
        QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; color: #8b95a5; }
        QPushButton {
            background: #1c2129; border: 1px solid #262c37; border-radius: 8px;
            padding: 9px 16px; color: #e6eaf0;
        }
        QPushButton:hover { border-color: #2dd4bf; color: #2dd4bf; }
        QPushButton:pressed { background: #232a34; }
        QPushButton:disabled { color: #4a5261; border-color: #1f242d; }
        QPushButton:checked {
            background: rgba(45,212,191,0.14); border-color: #2dd4bf; color: #2dd4bf;
        }
        QSlider::groove:horizontal { height: 4px; background: #1c2129; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #2dd4bf; border-radius: 2px; }
        QSlider::handle:horizontal {
            width: 16px; margin: -6px 0; border-radius: 8px; background: #2dd4bf;
            border: 2px solid #0d0f13;
        }
        QProgressBar {
            height: 6px; background: #1c2129; border: none; border-radius: 3px;
        }
        QProgressBar::chunk { background: #2dd4bf; border-radius: 3px; }
        QCheckBox { color: #8b95a5; spacing: 8px; }
        QCheckBox::indicator {
            width: 38px; height: 21px; border-radius: 10px; background: #1c2129;
            border: 1px solid #262c37;
        }
        QCheckBox::indicator:checked { background: rgba(45,212,191,0.25); border-color: #2dd4bf; }
        QTextEdit, QPlainTextEdit, QListWidget {
            background: #0d0f13; color: #8b95a5; border: 1px solid #262c37;
            border-radius: 8px; font-family: monospace; font-size: 12px;
        }
        QListWidget::item { padding: 6px 8px; border-radius: 6px; }
        QListWidget::item:selected { background: rgba(45,212,191,0.16); color: #2dd4bf; }
        QListWidget::item:hover { background: #1c2129; }
        QLabel { color: #e6eaf0; }
    )");
}

QLabel *makeValueLabel(const QString &text, int pointSize = 13)
{
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSize(pointSize);
    label->setFont(font);
    return label;
}

// 在嵌套事件循环里等一个条件成立，超时返回 false。自测用。
bool waitFor(std::function<bool()> condition, int timeoutMs)
{
    if (condition()) {
        return true;
    }
    QElapsedTimer clock;
    clock.start();
    QEventLoop loop;
    QTimer timer;
    timer.setInterval(40);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        if (condition() || clock.elapsed() >= timeoutMs) {
            loop.quit();
        }
    });
    timer.start();
    loop.exec();
    return condition();
}

// 找找有没有别的 bs2pro-gui 实例在跑。
// 两个实例会同时往同一个 HID 设备写，自测的转速断言会被干扰。
QStringList otherGuiInstances()
{
    QStringList result;
    QProcess process;
    process.start(QStringLiteral("pgrep"), {QStringLiteral("-x"), QStringLiteral("bs2pro-gui")});
    if (!process.waitForFinished(2000)) {
        process.kill();
        return result;
    }
    const QString output = QString::fromLocal8Bit(process.readAllStandardOutput());
    const qint64 self = QCoreApplication::applicationPid();
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        bool ok = false;
        const qint64 pid = line.trimmed().toLongLong(&ok);
        if (ok && pid != self) {
            result << line.trimmed();
        }
    }
    return result;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    applyDarkTheme(*qApp);

    setWindowTitle("bs2pro · 飞智 BS2 Pro 控制台");
    setMinimumSize(760, 600);
    resize(860, 660);

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    // 顶栏。
    auto *topBar = new QHBoxLayout;
    auto *title = new QLabel("bs2pro");
    QFont titleFont = title->font();
    titleFont.setPointSize(15);
    titleFont.setBold(true);
    title->setFont(titleFont);
    topBar->addWidget(title);

    auto *subtitle = new QLabel("飞智 BS2 Pro 控制台");
    subtitle->setStyleSheet("color: #8b95a5;");
    topBar->addWidget(subtitle);
    topBar->addStretch();

    connectionLabel_ = new QLabel("连接中…");
    connectionLabel_->setStyleSheet("color: #8b95a5;");
    topBar->addWidget(connectionLabel_);

    auto *refreshButton = new QPushButton("刷新");
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::refreshNow);
    topBar->addWidget(refreshButton);

    layout->addLayout(topBar);

    bt_ = new BluetoothManager(this);

    tabs_ = new QTabWidget;
    tabs_->addTab(buildFanPage(), "风扇");
    tabs_->addTab(buildAutoPage(), "自动温控");
    tabs_->addTab(buildBluetoothPage(), "蓝牙");
    tabs_->addTab(buildDevicePage(), "设备");
    layout->addWidget(tabs_, 1);

    setCentralWidget(central);
    setupTray();

    connect(&controller_, &DeviceController::stateChanged, this, &MainWindow::onStateChanged);
    connect(&controller_, &DeviceController::autoTick, this, &MainWindow::onAutoTick);
    connect(&controller_, &DeviceController::errorOccurred, this, [this](const QString &message) {
        log(message, true);
        showError(message);
    });
    connect(&controller_, &DeviceController::infoMessage, this, [this](const QString &message) {
        log(message);
        if (message.startsWith(QStringLiteral("自动温控"))) {
            logAuto(message);
        }
        if (selfTest_) {
            selfTestMessages_ << message;
        }
    });

    connect(bt_, &BluetoothManager::updated, this, &MainWindow::updateBluetoothUi);
    connect(bt_, &BluetoothManager::discoveryChanged, this, [this](bool) { updateBluetoothUi(); });
    connect(bt_, &BluetoothManager::notice, this, [this](const QString &message) {
        setBluetoothHint(message, true);
        log(message);
    });
    connect(bt_, &BluetoothManager::operationStarted, this, [this](const QString &what) {
        setBluetoothHint(QString("正在%1…").arg(what));
        updateBluetoothUi();
    });
    connect(bt_, &BluetoothManager::operationFinished, this,
            [this](const QString &what, bool ok, const QString &message) {
                if (selfTest_) {
                    selfTestBtOps_ << QString("%1:%2:%3").arg(what, ok ? "ok" : "fail", message);
                }
                if (ok) {
                    if (what == QStringLiteral("断开")) {
                        // BS2 Pro 是 HID 外设，断开后通常会立刻自己重连，提前说明白。
                        setBluetoothHint("已发送断开命令。注意：BS2 Pro 一般会立刻自己重连，"
                                         "想彻底断开就把它断电。");
                    } else {
                        setBluetoothHint(QString("%1完成").arg(what));
                    }
                    if (what == QStringLiteral("连接") || what == QStringLiteral("连接 BS2 Pro")
                        || what == QStringLiteral("一键连接")) {
                        // 蓝牙 HID 节点可能刚出现，让工作线程重新打开一次。
                        DeviceCommand reconnect;
                        reconnect.kind = DeviceCommand::Reconnect;
                        controller_.post(reconnect);
                        log(QString("蓝牙%1成功，已请求重新打开设备节点").arg(what));
                    }
                } else {
                    setBluetoothHint(message, true);
                }
                updateBluetoothUi();
            });

    updateBluetoothUi();

    DeviceCommand refresh;
    refresh.kind = DeviceCommand::Refresh;
    controller_.post(refresh);
}

MainWindow::~MainWindow() = default;

QWidget *MainWindow::buildFanPage()
{
    auto *page = new QWidget;
    auto *layout = new QHBoxLayout(page);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(14);

    // 左侧：状态。
    auto *left = new QVBoxLayout;
    left->setSpacing(10);

    auto *rpmBox = new QGroupBox("实时转速");
    auto *rpmLayout = new QVBoxLayout(rpmBox);
    rpmLabel_ = makeValueLabel("—", 40);
    rpmLabel_->setStyleSheet("color: #2dd4bf;");
    rpmLayout->addWidget(rpmLabel_);
    targetLabel_ = new QLabel("目标 —");
    targetLabel_->setStyleSheet("color: #8b95a5;");
    rpmLayout->addWidget(targetLabel_);
    rpmBar_ = new QProgressBar;
    rpmBar_->setRange(0, 4500);
    rpmBar_->setTextVisible(false);
    rpmLayout->addWidget(rpmBar_);
    modeLabel_ = new QLabel("—");
    modeLabel_->setStyleSheet("color: #8b95a5;");
    rpmLayout->addWidget(modeLabel_);
    left->addWidget(rpmBox);

    auto *tempBox = new QGroupBox("温度");
    auto *tempLayout = new QVBoxLayout(tempBox);
    tempLabel_ = makeValueLabel("—", 18);
    tempLayout->addWidget(tempLabel_);
    left->addWidget(tempBox);
    left->addStretch();

    // 右侧：控制。
    auto *right = new QVBoxLayout;
    right->setSpacing(10);

    auto *gearBox = new QGroupBox("固定档位");
    auto *gearLayout = new QHBoxLayout(gearBox);
    gearLayout->setSpacing(8);
    for (int i = 0; i < 4; ++i) {
        auto *button = new QPushButton(QString("%1 档\n%2").arg(i + 1).arg(
            QString::fromUtf8(bs2pro::gearName(i + 1))));
        button->setCheckable(true);
        button->setMinimumHeight(58);
        connect(button, &QPushButton::clicked, this, [this, i] { setGear(i + 1); });
        gearButtons_[i] = button;
        gearLayout->addWidget(button);
    }
    right->addWidget(gearBox);

    auto *rpmBox2 = new QGroupBox("实时定速");
    auto *rpmLayout2 = new QVBoxLayout(rpmBox2);
    auto *sliderRow = new QHBoxLayout;
    rpmSlider_ = new QSlider(Qt::Horizontal);
    rpmSlider_->setRange(0, 4500);
    rpmSlider_->setSingleStep(50);
    rpmSlider_->setPageStep(250);
    rpmSliderLabel_ = makeValueLabel("2400 RPM");
    rpmSliderLabel_->setStyleSheet("color: #2dd4bf;");
    rpmSliderLabel_->setMinimumWidth(84);
    rpmSliderLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    sliderRow->addWidget(rpmSlider_, 1);
    sliderRow->addWidget(rpmSliderLabel_);
    rpmLayout2->addLayout(sliderRow);
    connect(rpmSlider_, &QSlider::valueChanged, this, [this](int value) {
        rpmSliderLabel_->setText(QString("%1 RPM").arg(value));
    });

    auto *rpmButtons = new QHBoxLayout;
    applyRpmButton_ = new QPushButton("应用转速");
    applyRpmButton_->setDefault(true);
    connect(applyRpmButton_, &QPushButton::clicked, this, &MainWindow::applyRpm);
    exitRpmButton_ = new QPushButton("退出实时");
    connect(exitRpmButton_, &QPushButton::clicked, this, &MainWindow::exitRpm);
    rpmButtons->addWidget(applyRpmButton_);
    rpmButtons->addWidget(exitRpmButton_);
    rpmLayout2->addLayout(rpmButtons);
    right->addWidget(rpmBox2);

    auto *lightBox = new QGroupBox("灯效");
    auto *lightLayout = new QHBoxLayout(lightBox);
    rgbCheck_ = new QCheckBox("灯效");
    connect(rgbCheck_, &QCheckBox::toggled, this, &MainWindow::toggleRgb);
    lightCheck_ = new QCheckBox("档位灯");
    connect(lightCheck_, &QCheckBox::toggled, this, &MainWindow::toggleLight);
    lightLayout->addWidget(rgbCheck_);
    lightLayout->addWidget(lightCheck_);
    lightLayout->addStretch();
    right->addWidget(lightBox);
    right->addStretch();

    layout->addLayout(left, 1);
    layout->addLayout(right, 1);
    return page;
}

QWidget *MainWindow::buildAutoPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *hint = new QLabel("拖动曲线上的控制点调整转速。温度 30..100℃，转速 0..4500 RPM。");
    hint->setStyleSheet("color: #8b95a5;");
    layout->addWidget(hint);

    curveWidget_ = new CurveWidget;
    curveWidget_->setCurve(bs2pro::defaultCurve());
    layout->addWidget(curveWidget_, 1);

    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(new QLabel("预设："));
    const struct {
        const char *name;
        const char *curve;
    } presets[] = {
        {"静音", "35:0,45:1400,55:1700,65:2400,75:3000"},
        {"均衡", "35:0,45:1700,55:2400,65:3000,75:4000"},
        {"性能", "35:1700,45:2400,55:3000,65:3600,75:4000"},
    };
    for (const auto &preset : presets) {
        auto *button = new QPushButton(QString::fromUtf8(preset.name));
        connect(button, &QPushButton::clicked, this, [this, curve = preset.curve] {
            try {
                curveWidget_->setCurve(bs2pro::parseCurve(curve));
            } catch (...) {
            }
        });
        presetRow->addWidget(button);
    }
    presetRow->addStretch();
    layout->addLayout(presetRow);

    // 实时反馈：状态 / 温度 / 目标转速 / 设备实测 / 曲线。
    auto *feedbackBox = new QGroupBox("实时反馈");
    auto *feedbackLayout = new QVBoxLayout(feedbackBox);
    auto *stateRow = new QHBoxLayout;
    autoStateLabel_ = makeValueLabel("未运行", 14);
    autoStateLabel_->setStyleSheet("color: #8b95a5;");
    stateRow->addWidget(autoStateLabel_);
    stateRow->addStretch();
    feedbackLayout->addLayout(stateRow);

    auto *numbers = new QHBoxLayout;
    numbers->setSpacing(18);
    auto addMetric = [&numbers](const QString &caption) {
        auto *box = new QVBoxLayout;
        auto *captionLabel = new QLabel(caption);
        captionLabel->setStyleSheet("color: #8b95a5;");
        box->addWidget(captionLabel);
        auto *value = makeValueLabel("—", 22);
        box->addWidget(value);
        numbers->addLayout(box);
        return value;
    };
    autoTempLabel_ = addMetric("当前 CPU 温度");
    autoTargetLabel_ = addMetric("当前目标转速");
    autoRpmLabel_ = addMetric("设备实测转速");
    numbers->addStretch();
    feedbackLayout->addLayout(numbers);

    autoCurveLabel_ = new QLabel("曲线：—");
    autoCurveLabel_->setStyleSheet("color: #8b95a5;");
    autoCurveLabel_->setWordWrap(true);
    feedbackLayout->addWidget(autoCurveLabel_);
    layout->addWidget(feedbackBox);

    auto *logBox = new QGroupBox("最近调整记录");
    auto *logLayout = new QVBoxLayout(logBox);
    autoLogView_ = new QPlainTextEdit;
    autoLogView_->setReadOnly(true);
    autoLogView_->setMaximumBlockCount(200);
    autoLogView_->setPlaceholderText("启动自动温控后，这里会按时间记录每一次转速调整。");
    logLayout->addWidget(autoLogView_);
    layout->addWidget(logBox, 1);

    autoButton_ = new QPushButton("启动自动温控");
    autoButton_->setMinimumHeight(40);
    connect(autoButton_, &QPushButton::clicked, this, [this] {
        if (autoRunning_) {
            stopAuto();
        } else {
            startAuto();
        }
    });
    layout->addWidget(autoButton_);

    return page;
}

QWidget *MainWindow::buildBluetoothPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *hint = new QLabel("用图形界面完成蓝牙配对，不用再手敲 bluetoothctl。"
                            "设备名是 FlyDigi BS2PRO。");
    hint->setStyleSheet("color: #8b95a5;");
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto *adapterBox = new QGroupBox("适配器");
    auto *adapterLayout = new QHBoxLayout(adapterBox);
    btAdapterLabel_ = makeValueLabel("—", 13);
    adapterLayout->addWidget(btAdapterLabel_, 1);
    btScanButton_ = new QPushButton("扫描附近设备");
    connect(btScanButton_, &QPushButton::clicked, this, [this] {
        if (bt_ && bt_->discoveryRunning()) {
            bt_->stopDiscovery();
        } else if (bt_) {
            bt_->startDiscovery();
        }
    });
    adapterLayout->addWidget(btScanButton_);
    btRefreshButton_ = new QPushButton("刷新");
    connect(btRefreshButton_, &QPushButton::clicked, this, [this] {
        if (bt_) {
            bt_->refresh();
        }
    });
    adapterLayout->addWidget(btRefreshButton_);
    layout->addWidget(adapterBox);

    auto *listBox = new QGroupBox("设备");
    auto *listLayout = new QVBoxLayout(listBox);
    btCountLabel_ = new QLabel("—");
    btCountLabel_->setStyleSheet("color: #8b95a5;");
    listLayout->addWidget(btCountLabel_);
    btList_ = new QListWidget;
    btList_->setMinimumHeight(180);
    connect(btList_, &QListWidget::currentRowChanged, this, [this](int) {
        onBluetoothSelectionChanged();
    });
    connect(btList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        bluetoothAction(QStringLiteral("connect"));
    });
    listLayout->addWidget(btList_);
    layout->addWidget(listBox, 1);

    auto *actionRow = new QHBoxLayout;
    btOneClickButton_ = new QPushButton("一键连接 BS2 Pro");
    btOneClickButton_->setMinimumHeight(42);
    connect(btOneClickButton_, &QPushButton::clicked, this, [this] {
        if (bt_) {
            bt_->connectBs2Pro();
        }
    });
    actionRow->addWidget(btOneClickButton_);
    actionRow->addStretch();
    btPairButton_ = new QPushButton("配对");
    connect(btPairButton_, &QPushButton::clicked, this, [this] {
        bluetoothAction(QStringLiteral("pair"));
    });
    btConnectButton_ = new QPushButton("连接");
    connect(btConnectButton_, &QPushButton::clicked, this, [this] {
        bluetoothAction(QStringLiteral("connect"));
    });
    btDisconnectButton_ = new QPushButton("断开");
    connect(btDisconnectButton_, &QPushButton::clicked, this, [this] {
        bluetoothAction(QStringLiteral("disconnect"));
    });
    btRemoveButton_ = new QPushButton("移除");
    connect(btRemoveButton_, &QPushButton::clicked, this, [this] {
        bluetoothAction(QStringLiteral("remove"));
    });
    actionRow->addWidget(btPairButton_);
    actionRow->addWidget(btConnectButton_);
    actionRow->addWidget(btDisconnectButton_);
    actionRow->addWidget(btRemoveButton_);
    layout->addLayout(actionRow);

    btHintLabel_ = new QLabel("—");
    btHintLabel_->setWordWrap(true);
    btHintLabel_->setStyleSheet("color: #8b95a5;");
    layout->addWidget(btHintLabel_);

    return page;
}

QWidget *MainWindow::buildDevicePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *infoBox = new QGroupBox("设备信息");
    auto *infoLayout = new QFormLayout(infoBox);
    firmwareLabel_ = makeValueLabel("—");
    deviceIdLabel_ = makeValueLabel("—");
    tierLabel_ = makeValueLabel("—");
    nodeLabel_ = makeValueLabel("—");
    sensorLabel_ = makeValueLabel("—");
    infoLayout->addRow("固件版本", firmwareLabel_);
    infoLayout->addRow("设备标识", deviceIdLabel_);
    infoLayout->addRow("能力等级", tierLabel_);
    infoLayout->addRow("节点", nodeLabel_);
    infoLayout->addRow("温度传感器", sensorLabel_);
    layout->addWidget(infoBox);

    auto *logBox = new QGroupBox("日志");
    auto *logLayout = new QVBoxLayout(logBox);
    logView_ = new QPlainTextEdit;
    logView_->setReadOnly(true);
    logView_->setMaximumBlockCount(300);
    logLayout->addWidget(logView_);
    layout->addWidget(logBox, 1);

    return page;
}

void MainWindow::setupTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    tray_ = new QSystemTrayIcon(QApplication::windowIcon(), this);
    tray_->setToolTip("bs2pro · 飞智 BS2 Pro 控制台");

    auto *menu = new QMenu(this);
    auto *showAction = menu->addAction("显示窗口");
    connect(showAction, &QAction::triggered, this, &MainWindow::show);
    auto *refreshAction = menu->addAction("刷新状态");
    connect(refreshAction, &QAction::triggered, this, &MainWindow::refreshNow);
    menu->addSeparator();
    auto *quitAction = menu->addAction("退出");
    connect(quitAction, &QAction::triggered, this, [this] {
        quitRequested_ = true;
        QApplication::quit();
    });

    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (isVisible()) {
                hide();
            } else {
                show();
                raise();
                activateWindow();
            }
        }
    });
    tray_->show();
}

void MainWindow::onStateChanged(const DeviceState &state)
{
    state_ = state;

    connectionLabel_->setText(state.connected
                                  ? QString("%1 · %2").arg(state.bus, state.path.section('/', -1))
                                  : QString("未连接"));
    connectionLabel_->setStyleSheet(state.connected ? "color: #22c55e;" : "color: #ef4444;");

    setAutoButtonRunning(state.autoRunning);
    autoRunning_ = state.autoRunning;

    if (state.autoRunning) {
        autoStateLabel_->setText(QString("运行中 · 每 %1 秒检查一次 · 死区 100 RPM")
                                     .arg(state.autoIntervalMs / 1000));
        autoStateLabel_->setStyleSheet("color: #2dd4bf;");
        autoTempLabel_->setText(QString::number(state.tempC, 'f', 1) + " ℃");
        if (state.autoTargetRpm >= 0) {
            autoTargetLabel_->setText(QString::number(qRound(state.autoTargetRpm)) + " RPM");
        }
        autoRpmLabel_->setText(QString::number(state.currentRpm) + " RPM");
        autoCurveLabel_->setText("曲线：" + (state.autoCurve.isEmpty() ? "—" : state.autoCurve));
    } else {
        autoStateLabel_->setText("未运行");
        autoStateLabel_->setStyleSheet("color: #8b95a5;");
        autoTargetLabel_->setText("—");
        autoCurveLabel_->setText("曲线：—");
    }

    if (!state.connected) {
        rpmLabel_->setText("—");
        targetLabel_->setText(state.error.isEmpty() ? "目标 —" : state.error);
        modeLabel_->setText("请确认设备已连接");
        rpmBar_->setValue(0);
        for (auto *button : gearButtons_) {
            button->setEnabled(false);
        }
        applyRpmButton_->setEnabled(false);
        exitRpmButton_->setEnabled(false);
        return;
    }

    rpmLabel_->setText(QString::number(state.currentRpm));
    targetLabel_->setText(QString("目标 %1 RPM").arg(state.targetRpm));
    modeLabel_->setText(state.modeName);
    rpmBar_->setValue(state.currentRpm);
    tempLabel_->setText(QString::number(state.tempC, 'f', 1) + " ℃");

    const bool realtime = state.workMode == 5;
    for (int i = 0; i < 4; ++i) {
        const bool locked = (i + 1) > state.maxGear;
        gearButtons_[i]->setEnabled(!locked);
        gearButtons_[i]->setChecked(!realtime && state.workMode == i + 1);
        gearButtons_[i]->setToolTip(locked
                                        ? QString("能力等级 %1 最高只支持 %2 档")
                                              .arg(state.tier)
                                              .arg(state.maxGear)
                                        : QString());
    }

    applyRpmButton_->setEnabled(true);
    exitRpmButton_->setEnabled(realtime);
    if (realtime) {
        rpmSlider_->setValue(state.targetRpm);
    }

    // 程序化同步不能反过来触发一次命令下发，所以先挡住信号。
    {
        const QSignalBlocker blockRgb(rgbCheck_);
        const QSignalBlocker blockLight(lightCheck_);
        rgbCheck_->setChecked(state.rgb);
    }
    firmwareLabel_->setText(state.firmware.isEmpty() ? "—" : state.firmware);
    deviceIdLabel_->setText(state.deviceId.isEmpty() ? "—" : state.deviceId);
    tierLabel_->setText(state.tier > 0 ? QString("%1（固定档位上限 %2）").arg(state.tier).arg(state.maxGear)
                                       : "—");
    nodeLabel_->setText(state.path);
    sensorLabel_->setText(state.tempLabel.isEmpty() ? "—" : state.tempLabel);

    if (tray_) {
        tray_->setToolTip(QString("bs2pro · %1 RPM · %2℃")
                              .arg(state.currentRpm)
                              .arg(state.tempC, 0, 'f', 1));
    }
}

void MainWindow::onAutoTick(double tempC, int targetRpm, bool applied)
{
    ++selfTestAutoTicks_;
    autoTempLabel_->setText(QString::number(tempC, 'f', 1) + " ℃");
    autoTargetLabel_->setText(QString::number(targetRpm) + " RPM");
    // 设备实测转速由 onStateChanged() 每 2 秒更新，这里不重复写。
    Q_UNUSED(applied);
}

void MainWindow::refreshNow()
{
    DeviceCommand command;
    command.kind = DeviceCommand::Refresh;
    controller_.post(command);
}

void MainWindow::setGear(int gear)
{
    DeviceCommand command;
    command.kind = DeviceCommand::SetGear;
    command.number = gear;
    controller_.post(command);
}

void MainWindow::applyRpm()
{
    DeviceCommand command;
    command.kind = DeviceCommand::SetRpm;
    command.number = rpmSlider_->value();
    controller_.post(command);
}

void MainWindow::exitRpm()
{
    DeviceCommand command;
    command.kind = DeviceCommand::ExitRpm;
    controller_.post(command);
}

void MainWindow::toggleRgb(bool on)
{
    DeviceCommand command;
    command.kind = DeviceCommand::SetRgb;
    command.flag = on;
    controller_.post(command);
}

void MainWindow::toggleLight(bool on)
{
    DeviceCommand command;
    command.kind = DeviceCommand::SetLight;
    command.flag = on;
    controller_.post(command);
}

void MainWindow::setAutoButtonRunning(bool running)
{
    if (!autoButton_) {
        return;
    }
    autoButton_->setText(running ? "停止自动温控" : "启动自动温控");
    autoButton_->setStyleSheet(running
                                   ? "background: rgba(239,68,68,0.12); border-color: #ef4444; color: #ef4444;"
                                   : QString());
}

void MainWindow::startAuto()
{
    try {
        const auto curve = curveWidget_->curve();
        DeviceCommand command;
        command.kind = DeviceCommand::StartAuto;
        QStringList parts;
        for (const auto &point : curve) {
            parts << QString("%1:%2").arg(static_cast<int>(point.tempC)).arg(point.rpm);
        }
        command.text = parts.join(',');
        controller_.post(command);
        autoRunning_ = true;
        setAutoButtonRunning(true);
        logAuto(QString("启动自动温控，曲线 %1").arg(command.text));
    } catch (const std::exception &e) {
        showError(QString::fromUtf8(e.what()));
    }
}

void MainWindow::stopAuto()
{
    DeviceCommand command;
    command.kind = DeviceCommand::StopAuto;
    controller_.post(command);
    autoRunning_ = false;
    setAutoButtonRunning(false);
}

void MainWindow::updateBluetoothUi()
{
    if (!bt_ || !btAdapterLabel_) {
        return;
    }

    const auto adapters = bt_->adapters();
    if (!bt_->isAvailable()) {
        btAdapterLabel_->setText("蓝牙服务不可用（org.bluez 没有响应）");
        btAdapterLabel_->setStyleSheet("color: #ef4444;");
    } else if (adapters.isEmpty()) {
        btAdapterLabel_->setText("没有找到蓝牙适配器");
        btAdapterLabel_->setStyleSheet("color: #ef4444;");
    } else {
        const auto &adapter = adapters.front();
        btAdapterLabel_->setText(QString("%1 · %2 · %3")
                                     .arg(adapter.name.isEmpty() ? adapter.path : adapter.name)
                                     .arg(adapter.powered ? "蓝牙已开启" : "蓝牙已关闭")
                                     .arg(adapter.discovering ? "扫描中" : "未扫描"));
        btAdapterLabel_->setStyleSheet(adapter.powered ? "color: #22c55e;" : "color: #ef4444;");
    }

    QString selectedPath;
    if (auto *current = btList_->currentItem()) {
        selectedPath = current->data(Qt::UserRole).toString();
    }

    btList_->clear();
    const auto devices = bt_->devices();
    for (const auto &device : devices) {
        auto *item = new QListWidgetItem(device.displayName(), btList_);
        item->setData(Qt::UserRole, device.path);
        if (device.isBs2Pro()) {
            item->setForeground(QColor(45, 212, 191));
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
        }
        if (device.path == selectedPath) {
            btList_->setCurrentItem(item);
        }
    }
    if (devices.isEmpty()) {
        btList_->addItem(bt_->discoveryRunning() ? "扫描中…" : "还没有设备，点“扫描附近设备”找一找");
    }

    btCountLabel_->setText(QString("共 %1 个设备%2")
                               .arg(devices.size())
                               .arg(bt_->discoveryRunning() ? " · 正在扫描" : ""));
    btScanButton_->setText(bt_->discoveryRunning() ? "停止扫描" : "扫描附近设备");

    const bool idle = !bt_->busy();
    btRefreshButton_->setEnabled(idle);
    btOneClickButton_->setEnabled(idle);
    onBluetoothSelectionChanged();
}

void MainWindow::onBluetoothSelectionChanged()
{
    if (!bt_ || !btList_) {
        return;
    }
    auto *item = btList_->currentItem();
    const QString path = item ? item->data(Qt::UserRole).toString() : QString();

    bt::DeviceInfo info;
    bool found = false;
    if (!path.isEmpty()) {
        for (const auto &device : bt_->devices()) {
            if (device.path == path) {
                info = device;
                found = true;
                break;
            }
        }
    }

    const bool idle = !bt_->busy();
    btPairButton_->setEnabled(found && idle);
    btConnectButton_->setEnabled(found && idle && !info.connected);
    btDisconnectButton_->setEnabled(found && idle && info.connected);
    btRemoveButton_->setEnabled(found && idle);
}

void MainWindow::bluetoothAction(const QString &action)
{
    if (!bt_ || !btList_) {
        return;
    }
    auto *item = btList_->currentItem();
    if (!item) {
        setBluetoothHint("先在上面列表里选一台设备。", true);
        return;
    }
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) {
        return;
    }

    if (action == QStringLiteral("pair")) {
        bt_->pairDevice(path);
    } else if (action == QStringLiteral("connect")) {
        bt_->connectDevice(path);
    } else if (action == QStringLiteral("disconnect")) {
        bt_->disconnectDevice(path);
    } else if (action == QStringLiteral("remove")) {
        bt_->removeDevice(path);
        log(QString("已移除蓝牙设备 %1").arg(path));
    }
}

void MainWindow::setBluetoothHint(const QString &message, bool isError)
{
    if (!btHintLabel_) {
        return;
    }
    btHintLabel_->setText(message);
    btHintLabel_->setStyleSheet(isError ? "color: #ef4444;" : "color: #22c55e;");
}

void MainWindow::log(const QString &message, bool isError)
{
    if (!logView_) {
        return;
    }
    const QString line = QString("[%1] %2")
                             .arg(QTime::currentTime().toString("HH:mm:ss"), message);
    logView_->appendPlainText(isError ? "! " + line : line);
}

void MainWindow::logAuto(const QString &message)
{
    if (!autoLogView_) {
        return;
    }
    autoLogView_->appendPlainText(
        QString("[%1] %2").arg(QTime::currentTime().toString("HH:mm:ss"), message));
}

void MainWindow::showError(const QString &message)
{
    if (tray_ && !isVisible()) {
        tray_->showMessage("bs2pro", message, QSystemTrayIcon::Warning, 4000);
    }
}

int MainWindow::runSelfTest()
{
    QTextStream out(stdout);
    auto say = [&out](const QString &line) {
        out << line << '\n';
        out.flush();
    };

    selfTest_ = true;
    int failed = 0;
    int total = 0;
    auto record = [&](const QString &name, bool ok, const QString &detail = QString()) {
        ++total;
        if (!ok) {
            ++failed;
        }
        say(QString("  [%1] %2%3")
                .arg(ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"), name,
                     detail.isEmpty() ? QString() : "  — " + detail));
    };

    say("== bs2pro-gui 自测 ==");

    const QStringList others = otherGuiInstances();
    if (!others.isEmpty()) {
        say(QString("⚠ 检测到另一个 bs2pro-gui 实例（PID %1）也在运行。")
                .arg(others.join(QStringLiteral(", "))));
        say("  两个实例会同时往同一个 HID 设备写转速，下面的转速断言可能因此失败。");
    }

    say("1) 等待设备连接…");
    if (!waitFor([this] { return state_.connected; }, 15000)) {
        record("设备连接", false, state_.error.isEmpty() ? "超时" : state_.error);
        say(QString("结果：%1 项失败").arg(failed));
        return 1;
    }
    record("设备连接", true, QString("%1 · %2").arg(state_.bus, state_.path));
    say(QString("     能力等级 %1 / 档位上限 %2 / 模式 %3（%4）/ 转速 %5→%6 / 灯效 %7 / CPU %8℃")
            .arg(state_.tier)
            .arg(state_.maxGear)
            .arg(state_.workMode)
            .arg(state_.modeName)
            .arg(state_.currentRpm)
            .arg(state_.targetRpm)
            .arg(state_.rgb ? "开" : "关")
            .arg(state_.tempC, 0, 'f', 1));

    // ---- 切档位 ----
    const int gear = state_.maxGear > 0 ? qMin(3, state_.maxGear) : 3;
    say(QString("2) 点“%1 档”按钮…").arg(gear));
    gearButtons_[gear - 1]->click();
    const bool gearOk = waitFor([this, gear] { return state_.workMode == gear; }, 10000);
    record(QString("切到 %1 档").arg(gear), gearOk,
           gearOk ? QString("workMode=%1（%2）").arg(state_.workMode).arg(state_.modeName)
                  : QString("workMode 仍是 %1（%2）").arg(state_.workMode).arg(state_.modeName));

    // ---- 实时定速 ----
    say("3) 拖动滑杆到 2600 RPM 并点“应用转速”…");
    rpmSlider_->setValue(2600);
    applyRpmButton_->click();
    const bool rpmOk = waitFor(
        [this] { return state_.workMode == 5 && qAbs(state_.targetRpm - 2600) <= 80; }, 10000);
    record("实时定速 2600 RPM", rpmOk,
           rpmOk ? QString("workMode=5 目标 %1 RPM 实测 %2 RPM")
                       .arg(state_.targetRpm)
                       .arg(state_.currentRpm)
                  : QString("workMode=%1 目标 %2 RPM").arg(state_.workMode).arg(state_.targetRpm));

    // ---- 灯效 ----
    const bool wantRgb = !state_.rgb;
    say(QString("4) 把灯效切成“%1”…").arg(wantRgb ? "开" : "关"));
    selfTestMessages_.clear();
    {
        const QSignalBlocker block(rgbCheck_);
        rgbCheck_->setChecked(wantRgb);
    }
    toggleRgb(wantRgb);
    const bool rgbOk = waitFor([this, wantRgb] { return state_.rgb == wantRgb; }, 10000);
    record(QString("灯效切到%1").arg(wantRgb ? "开" : "关"), rgbOk,
           rgbOk ? "设备回读一致" : QString("设备回读仍是 %1").arg(state_.rgb ? "开" : "关"));

    // ---- 档位灯（设备没有回读接口，用命令回执判断）----
    say("5) 点“档位灯”复选框…");
    selfTestMessages_.clear();
    const bool wantLight = !lightCheck_->isChecked();
    {
        const QSignalBlocker block(lightCheck_);
        lightCheck_->setChecked(wantLight);
    }
    toggleLight(wantLight);
    const bool lightOk = waitFor(
        [this] {
            return selfTestMessages_.contains(QStringLiteral("档位灯已开启"))
                || selfTestMessages_.contains(QStringLiteral("档位灯已关闭"));
        },
        8000);
    record("档位灯开关", lightOk, lightOk ? "命令已下发" : "没收到命令回执");

    // ---- 自动温控 ----
    // 用一条恒定曲线（任何温度都是 2200 RPM），断言才是确定性的：
    // 温度怎么漂，目标都必须是 2200，不会像真实曲线那样跟着温度来回变。
    constexpr int kAutoRpm = 2200;
    say(QString("6) 用恒定曲线（任意温度 → %1 RPM）启动自动温控…").arg(kAutoRpm));
    try {
        curveWidget_->setCurve(bs2pro::parseCurve("30:2200,95:2200"));
    } catch (...) {
    }
    selfTestMessages_.clear();
    selfTestAutoTicks_ = 0;
    autoButton_->click();
    const bool autoStarted = waitFor([this] { return state_.autoRunning; }, 10000);
    record("启动自动温控", autoStarted,
           autoStarted ? QString("状态：%1").arg(autoStateLabel_->text()) : "没进入运行状态");

    const bool ticked = waitFor([this] { return selfTestAutoTicks_ > 0; }, 20000);
    record("自动温控产生实时反馈", ticked,
           ticked ? QString("%1 / %2 / %3")
                       .arg(autoTempLabel_->text(), autoTargetLabel_->text(), autoRpmLabel_->text())
                  : "20 秒内没有收到任何一轮评估");

    // 光有 tick 不够：得看到"真的下发了新转速"的回执，还得设备那边认账。
    auto countAutoApplied = [this] {
        int count = 0;
        for (const auto &message : selfTestMessages_) {
            if (message.startsWith(QStringLiteral("自动温控："))) {
                ++count;
            }
        }
        return count;
    };
    const bool appliedOk = waitFor([&countAutoApplied] { return countAutoApplied() > 0; }, 25000);
    record("自动温控下发转速", appliedOk,
           appliedOk ? QString("收到 %1 条下发回执").arg(countAutoApplied())
                     : "25 秒内没有下发过任何转速");

    const bool deviceOk = appliedOk && waitFor(
        [this] { return qAbs(state_.targetRpm - kAutoRpm) <= 150; }, 20000);
    record("设备接受自动温控转速", deviceOk,
           deviceOk ? QString("设备目标 %1 RPM").arg(state_.targetRpm)
                    : QString("设备目标 %1 RPM（期望 %2）").arg(state_.targetRpm).arg(kAutoRpm));

    const bool autoLogged = waitFor(
        [this] { return autoLogView_ && !autoLogView_->toPlainText().isEmpty(); }, 5000);
    record("自动温控调整记录", autoLogged,
           autoLogged ? QString("%1 行").arg(autoLogView_->toPlainText().count('\n') + 1) : "记录为空");

    say("7) 停止自动温控…");
    autoButton_->click();
    const bool autoStopped = waitFor([this] { return !state_.autoRunning; }, 10000);
    record("停止自动温控", autoStopped,
           autoStopped ? QString("状态：%1").arg(autoStateLabel_->text()) : "仍在运行");

    // ---- 蓝牙页 ----
    say("8) 检查蓝牙管理…");
    const bool btAvailable = bt_ && bt_->isAvailable();
    record("蓝牙管理可用（org.bluez）", btAvailable,
           btAvailable ? QString("适配器 %1 个").arg(bt_->adapters().size()) : "org.bluez 没有响应");

    if (btAvailable) {
        bt_->refresh();
        waitFor([this] { return !bt_->devices().isEmpty(); }, 5000);
        int bs2proCount = 0;
        for (const auto &device : bt_->devices()) {
            if (device.isBs2Pro()) {
                ++bs2proCount;
            }
        }
        record("蓝牙设备列表", !bt_->devices().isEmpty(),
               QString("%1 个设备，其中 BS2 Pro %2 个")
                   .arg(bt_->devices().size())
                   .arg(bs2proCount));

        say("   扫描 8 秒…");
        bt_->startDiscovery(8000);
        const bool scanned = waitFor([this] { return !bt_->discoveryRunning(); }, 25000);
        bs2proCount = 0;
        for (const auto &device : bt_->devices()) {
            if (device.isBs2Pro()) {
                ++bs2proCount;
            }
        }
        record("蓝牙扫描", scanned,
               QString("扫描结束后共 %1 个设备，BS2 Pro %2 个")
                   .arg(bt_->devices().size())
                   .arg(bs2proCount));
    }

    // ---- 命令投递回归 ----
    say("9) 命令投递回归（连续下发 3 条档位命令）…");
    selfTestMessages_.clear();
    for (int i = 1; i <= 3; ++i) {
        setGear(i);
    }
    const bool queued = waitFor([this] { return selfTestMessages_.size() >= 3; }, 15000);
    record("命令队列串行执行", queued,
           queued ? QString("收到 %1 条回执").arg(selfTestMessages_.size())
                  : QString("只收到 %1 条回执").arg(selfTestMessages_.size()));

    say("");
    if (!selfTestMessages_.isEmpty()) {
        say("命令回执：");
        for (const auto &message : selfTestMessages_) {
            say("  " + message);
        }
    }
    say("");
    say(QString("结果：%1 项通过，%2 项失败").arg(total - failed).arg(failed));
    return failed == 0 ? 0 : 1;
}

int MainWindow::runBluetoothSelfTest()
{
    QTextStream out(stdout);
    auto say = [&out](const QString &line) {
        out << line << '\n';
        out.flush();
    };

    int failed = 0;
    auto record = [&](const QString &name, bool ok, const QString &detail = QString()) {
        if (!ok) {
            ++failed;
        }
        say(QString("  [%1] %2%3")
                .arg(ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"), name,
                     detail.isEmpty() ? QString() : "  — " + detail));
    };

    auto findBs2 = [this]() {
        for (const auto &device : bt_->devices()) {
            if (device.isBs2Pro()) {
                return device;
            }
        }
        return bt::DeviceInfo{};
    };
    // 注意：QStringList::contains 是精确匹配，这里要的是前缀匹配。
    auto hasOp = [this](const QString &what, const QString &result) {
        const QString prefix = what + QLatin1Char(':') + result + QLatin1Char(':');
        for (const auto &entry : selfTestBtOps_) {
            if (entry.startsWith(prefix)) {
                return true;
            }
        }
        return false;
    };

    say("== bs2pro-gui 蓝牙自测 ==");
    selfTest_ = true;

    if (!bt_ || !bt_->isAvailable()) {
        record("org.bluez 可用", false, "系统总线上找不到 org.bluez");
        say(QString("结果：%1 项通过，%2 项失败").arg(0).arg(failed));
        return 1;
    }
    record("org.bluez 可用", true);

    bt_->refresh();
    waitFor([this] { return !bt_->devices().isEmpty(); }, 5000);

    bt::DeviceInfo before = findBs2();
    record("找到 BS2 Pro", !before.mac.isEmpty(),
           before.mac.isEmpty() ? "扫描结果里没有 FlyDigi BS2PRO"
                                : QString("%1 · %2").arg(before.name, before.mac));
    if (before.mac.isEmpty()) {
        say(QString("结果：%1 项通过，%2 项失败").arg(1).arg(failed));
        return 1;
    }
    say(QString("   当前状态：%1").arg(before.displayName()));

    // 1) 断开
    if (before.connected) {
        say("1) 断开连接…");
        selfTestBtOps_.clear();
        QElapsedTimer opClock;
        opClock.start();
        bt_->disconnectDevice(before.path);
        const bool issued = waitFor(
            [&hasOp] { return hasOp(QStringLiteral("断开"), QStringLiteral("ok")); }, 40000);
        record("断开命令已下发", issued,
               issued ? QString("BlueZ 返回 Disconnection successful（%1 ms）").arg(opClock.elapsed())
                       : QString("没收到成功回执，实际收到的操作结果：%1")
                            .arg(selfTestBtOps_.isEmpty()
                                     ? QStringLiteral("(空)")
                                     : selfTestBtOps_.join(QStringLiteral(" | "))));

        // BS2 Pro 是 HID 外设，断开后会在一秒内自己重连，所以这里只报告观察结果，
        // 不把它当成失败。
        const bool stayedOff = waitFor([this, &findBs2] { return !findBs2().connected; }, 8000);
        say(QString("   观察：%1")
                .arg(stayedOff ? "设备保持断开"
                               : "设备在几秒内自己重连了（BS2 Pro 的 HID 行为，不是软件问题）"));
    } else {
        record("断开命令已下发", true, "本来就是断开状态");
    }

    // 2) 一键连接（扫描 → 配对 → 信任 → 连接）
    say("2) 一键连接 BS2 Pro…");
    bt_->connectBs2Pro();
    const bool on = waitFor(
        [this, &findBs2] {
            const bt::DeviceInfo device = findBs2();
            return device.connected && device.paired;
        },
        45000);
    const bt::DeviceInfo after = findBs2();
    record("一键连接", on,
           on ? QString("%1 已连接").arg(after.mac) : QString("状态：%1").arg(after.displayName()));

    // 3) 设备节点恢复
    const bool node = waitFor([this] { return state_.connected; }, 15000);
    record("hidraw 节点恢复", node,
           node ? QString("%1 · %2").arg(state_.bus, state_.path) : "设备节点没出现");

    say(QString("结果：%1 项通过，%2 项失败").arg(5 - failed).arg(failed));
    return failed == 0 ? 0 : 1;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (tray_ && tray_->isVisible() && !quitRequested_) {
        event->ignore();
        hide();
        if (!tray_->supportsMessages()) {
            return;
        }
        tray_->showMessage("bs2pro", "已最小化到托盘，右键可退出", QSystemTrayIcon::Information, 3000);
        return;
    }
    QMainWindow::closeEvent(event);
}
