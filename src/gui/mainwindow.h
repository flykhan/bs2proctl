// 飞智 BS2 Pro 控制台主窗口。
#pragma once

#include <QMainWindow>
#include <QStringList>

#include "gui/devicecontroller.h"

class QCloseEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QProgressBar;
class QPushButton;
class QSlider;
class QSystemTrayIcon;
class QTabWidget;
class QCheckBox;
class QPlainTextEdit;

class CurveWidget;
class BluetoothManager;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // 自动化自测：启动后自动把每个按钮点一遍，结果打到 stdout。
    // 返回进程退出码，0 表示全部通过。用来在 SSH/Wayland 里验证真实设备行为。
    int runSelfTest();
    // 蓝牙专项自测：断开 → 一键连接 → 确认节点恢复。
    int runBluetoothSelfTest();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QWidget *buildFanPage();
    QWidget *buildAutoPage();
    QWidget *buildBluetoothPage();
    QWidget *buildDevicePage();
    void setupTray();

    void onStateChanged(const DeviceState &state);
    void onAutoTick(double tempC, int targetRpm, bool applied);
    void refreshNow();

    void setGear(int gear);
    void applyRpm();
    void exitRpm();
    void toggleRgb(bool on);
    void toggleLight(bool on);
    void startAuto();
    void stopAuto();
    void setAutoButtonRunning(bool running);

    // 蓝牙页。
    void updateBluetoothUi();
    void onBluetoothSelectionChanged();
    void bluetoothAction(const QString &action);
    void setBluetoothHint(const QString &message, bool isError = false);

    void log(const QString &message, bool isError = false);
    void logAuto(const QString &message);
    void showError(const QString &message);

    DeviceController controller_;
    BluetoothManager *bt_ = nullptr;

    QTabWidget *tabs_ = nullptr;
    QLabel *connectionLabel_ = nullptr;

    // 风扇页。
    QLabel *rpmLabel_ = nullptr;
    QLabel *targetLabel_ = nullptr;
    QLabel *modeLabel_ = nullptr;
    QLabel *tempLabel_ = nullptr;
    QProgressBar *rpmBar_ = nullptr;
    QPushButton *gearButtons_[4] = {nullptr, nullptr, nullptr, nullptr};
    QSlider *rpmSlider_ = nullptr;
    QLabel *rpmSliderLabel_ = nullptr;
    QPushButton *applyRpmButton_ = nullptr;
    QPushButton *exitRpmButton_ = nullptr;
    QCheckBox *rgbCheck_ = nullptr;
    QCheckBox *lightCheck_ = nullptr;

    // 自动温控页。
    CurveWidget *curveWidget_ = nullptr;
    QPushButton *autoButton_ = nullptr;
    QLabel *autoStateLabel_ = nullptr;
    QLabel *autoTempLabel_ = nullptr;
    QLabel *autoTargetLabel_ = nullptr;
    QLabel *autoRpmLabel_ = nullptr;
    QLabel *autoCurveLabel_ = nullptr;
    QPlainTextEdit *autoLogView_ = nullptr;

    // 蓝牙页。
    QLabel *btAdapterLabel_ = nullptr;
    QLabel *btCountLabel_ = nullptr;
    QListWidget *btList_ = nullptr;
    QPushButton *btScanButton_ = nullptr;
    QPushButton *btRefreshButton_ = nullptr;
    QPushButton *btPairButton_ = nullptr;
    QPushButton *btConnectButton_ = nullptr;
    QPushButton *btDisconnectButton_ = nullptr;
    QPushButton *btRemoveButton_ = nullptr;
    QPushButton *btOneClickButton_ = nullptr;
    QLabel *btHintLabel_ = nullptr;

    // 设备页。
    QLabel *firmwareLabel_ = nullptr;
    QLabel *deviceIdLabel_ = nullptr;
    QLabel *tierLabel_ = nullptr;
    QLabel *nodeLabel_ = nullptr;
    QLabel *sensorLabel_ = nullptr;
    QPlainTextEdit *logView_ = nullptr;

    QSystemTrayIcon *tray_ = nullptr;
    DeviceState state_;
    bool autoRunning_ = false;
    bool quitRequested_ = false;

    // 自测状态。
    bool selfTest_ = false;
    int selfTestAutoTicks_ = 0;
    QStringList selfTestMessages_;
    QStringList selfTestBtOps_;
};
