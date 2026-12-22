// 飞智 BS2 Pro 控制台主窗口。
#pragma once

#include <QMainWindow>

#include "gui/devicecontroller.h"

class QCloseEvent;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QSystemTrayIcon;
class QTabWidget;
class QCheckBox;
class QPlainTextEdit;

class CurveWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QWidget *buildFanPage();
    QWidget *buildAutoPage();
    QWidget *buildDevicePage();
    void setupTray();

    void onStateChanged(const DeviceState &state);
    void refreshNow();

    void setGear(int gear);
    void applyRpm();
    void exitRpm();
    void toggleRgb(bool on);
    void toggleLight(bool on);
    void startAuto();
    void stopAuto();

    void log(const QString &message, bool isError = false);
    void showError(const QString &message);

    DeviceController controller_;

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
};
