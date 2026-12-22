cmake_minimum_required(VERSION 3.21)
project(bs2proctl VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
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
    src/gui/curvewidget.cpp
)
target_link_libraries(bs2pro-gui PRIVATE bs2pro_core Qt6::Widgets)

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
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/bs2proctl
)
