cmake_minimum_required(VERSION 3.21)
project(bs2proctl VERSION 0.4.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus)
include(GNUInstallDirs)

add_compile_definitions(BS2PRO_VERSION="${PROJECT_VERSION}")

# ---- 核心库：协议、设备、传感器、曲线 ----
add_library(bs2pro_core STATIC
    src/core/protocol.cpp
    src/core/commands.cpp
    src/core/device.cpp
    src/core/sensor.cpp
    src/core/curve.cpp
)
target_include_directories(bs2pro_core PUBLIC src)
target_link_libraries(bs2pro_core PUBLIC Qt6::Core)

# ---- 命令行 ----
add_executable(bs2pro
    src/cli/main.cpp
)
target_link_libraries(bs2pro PRIVATE bs2pro_core)

# ---- 图形界面 ----
add_executable(bs2pro-gui
    src/gui/main.cpp
    src/gui/mainwindow.cpp
    src/gui/devicecontroller.cpp
    src/gui/bluetoothmanager.cpp
    src/gui/curvewidget.cpp
    resources/bs2pro.qrc
)
target_link_libraries(bs2pro-gui PRIVATE bs2pro_core Qt6::Widgets Qt6::DBus)

# ---- 测试 ----
enable_testing()
add_executable(test_protocol
    tests/test_protocol.cpp
)
target_link_libraries(test_protocol PRIVATE bs2pro_core)
add_test(NAME protocol COMMAND test_protocol)

add_executable(test_curve
    tests/test_curve.cpp
)
target_link_libraries(test_curve PRIVATE bs2pro_core)
add_test(NAME curve COMMAND test_curve)

# 回归测试：DeviceController::post() 必须真的把命令送到 worker 线程。
# 曾经的 bug 是 QMetaObject::invokeMethod + Qt::QueuedConnection，
# 而 DeviceWorker::run() 从不回到事件循环，命令会被静默丢弃。
add_executable(test_controller
    tests/test_controller.cpp
    src/gui/devicecontroller.cpp
    src/gui/devicecontroller.h
)
target_link_libraries(test_controller PRIVATE bs2pro_core Qt6::Core)
add_test(NAME controller COMMAND test_controller)

# 蓝牙错误文案 / 设备识别的纯逻辑测试（不碰 D-Bus）。
add_executable(test_bluetooth
    tests/test_bluetooth.cpp
)
target_include_directories(test_bluetooth PRIVATE src)
target_link_libraries(test_bluetooth PRIVATE Qt6::Core)
add_test(NAME bluetooth COMMAND test_bluetooth)

# ---- 安装 ----
install(TARGETS bs2pro bs2pro-gui
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES udev/90-flydigi-bs2pro.rules
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/udev/rules.d
)
install(FILES systemd/bs2pro.service
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/systemd/system
)
install(FILES systemd/bs2pro-gui.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
foreach(icon_size IN ITEMS 16 22 24 32 48 64 128 256 512)
    install(FILES resources/icons/bs2pro-${icon_size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${icon_size}x${icon_size}/apps
        RENAME bs2pro.png
    )
endforeach()
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/bs2proctl
)
