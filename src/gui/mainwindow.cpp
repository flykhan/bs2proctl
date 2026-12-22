#include "gui/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTextEdit>
#include <QTime>

#include "core/commands.h"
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
        QTextEdit {
            background: #0d0f13; color: #8b95a5; border: 1px solid #262c37;
            border-radius: 8px; font-family: monospace; font-size: 12px;
        }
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

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("bs2pro · 飞智 BS2 Pro 控制台");
    setMinimumSize(720, 560);
    resize(820, 620);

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

    tabs_ = new QTabWidget;
    tabs_->addTab(buildFanPage(), "风扇");
    tabs_->addTab(buildAutoPage(), "自动温控");
    tabs_->addTab(buildDevicePage(), "设备");
    layout->addWidget(tabs_, 1);

    setCentralWidget(central);
    setupTray();

    connect(&controller_, &DeviceController::stateChanged, this, &MainWindow::onStateChanged);
    connect(&controller_, &DeviceController::errorOccurred, this, [this](const QString &message) {
        log(message, true);
        showError(message);
    });
    connect(&controller_, &DeviceController::infoMessage, this, [this](const QString &message) {
        log(message);
    });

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

    rgbCheck_->setChecked(state.rgb);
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

void MainWindow::startAuto()
{
    try {
        const auto curve = curveWidget_->curve();
        DeviceCommand command;
        command.kind = DeviceCommand::StartAuto;
        command.text = QString::fromStdString(bs2pro::formatCurve(curve));
        // formatCurve 用的是「35℃→1700」格式，这里换成解析器认识的格式。
        QStringList parts;
        for (const auto &point : curve) {
            parts << QString("%1:%2").arg(static_cast<int>(point.tempC)).arg(point.rpm);
        }
        command.text = parts.join(',');
        controller_.post(command);
        autoRunning_ = true;
        autoButton_->setText("停止自动温控");
        autoButton_->setStyleSheet("background: rgba(239,68,68,0.12); border-color: #ef4444; color: #ef4444;");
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
    autoButton_->setText("启动自动温控");
    autoButton_->setStyleSheet(QString());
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

void MainWindow::showError(const QString &message)
{
    if (tray_ && !isVisible()) {
        tray_->showMessage("bs2pro", message, QSystemTrayIcon::Warning, 4000);
    }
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
