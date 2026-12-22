# bs2proctl

> 在 Linux 上控制飞智 BS2 Pro 笔记本压风散热器：读转速、切档位、任意定速、灯效开关，以及基于 CPU 温度的自动风扇曲线。命令行 + Qt6 图形界面，同一套核心库。

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=c%2B%2B)](https://en.cppreference.com/w/cpp/20)
[![Qt](https://img.shields.io/badge/Qt-6-41CD52?logo=qt)](https://www.qt.io/)
[![Platform](https://img.shields.io/badge/Linux-x86__64-fcc624?logo=linux)](https://www.linux.org/)

---

## 这是什么

飞智 BS2 Pro 是一款笔记本压风式散热器，官方只提供 Windows 的「飞智空间站」客户端，Linux 下没有任何官方支持。

`bs2proctl` 通过 USB HID 或蓝牙 HID 直接和散热器对话，在 Linux 上实现完整的风扇控制。它不依赖官方软件，也不需要 root——装一条 udev 规则就能用。

USB 和蓝牙走的是**同一套帧协议**，但外层报告格式不同（USB 是无编号 31 字节，蓝牙是 Report ID `0x02` + 24 字节）。工具会自动识别，不需要你操心。

**协议是逆向出来的**，全部命令字、帧格式和校验算法都整理在下面，并且每一条都在真机上验证过（固件 `0.0.3.5`）。

项目分三层，共用一份协议实现：

| 层 | 位置 | 说明 |
| --- | --- | --- |
| 核心库 | `src/core/` | 帧编解码、命令、设备、传感器、风扇曲线，不依赖 GUI |
| 命令行 | `src/cli/` → `bs2pro` | 脚本化控制、`auto` 前台温控守护 |
| 图形界面 | `src/gui/` → `bs2pro-gui` | Qt6 Widgets，三个标签页 + 托盘图标 |

> 0.1/0.2 版本是 Go 实现（CLI + 内置 Web UI）。0.3.0 起重写为 C++20 / Qt6，Web UI 换成原生 Qt6 界面，构建系统从 `go build` + Makefile 换成 CMake。

## 功能

| 功能 | 命令 | 说明 |
| --- | --- | --- |
| 读取设备信息 | `bs2pro info` | 固件版本、设备标识、控制器能力等级 |
| 读取实时状态 | `bs2pro status` | 工作模式、实测/目标转速、四档转速表、灯效 |
| 切换固定档位 | `bs2pro gear 1-4` | 静音 / 标准 / 性能 / 极速 |
| 任意转速 | `bs2pro rpm <RPM>` | 进入实时转速模式，直接指定 RPM |
| 退出实时转速 | `bs2pro rpm-exit` | 回到之前的固定档位 |
| 自动温控 | `bs2pro auto` | 按 CPU 温度自动调速，可自定义曲线 |
| 灯效开关 | `bs2pro rgb on\|off` | BS2 Pro 的 RGB 灯 |
| 档位灯开关 | `bs2pro light on\|off` | 档位指示灯 |
| 状态监听 | `bs2pro monitor` | 持续打印设备主动上报的状态 |
| 图形界面 | `bs2pro-gui` | Qt6 界面，等价于 `bs2pro gui` |
| 图形界面蓝牙管理 | `bs2pro-gui` → 蓝牙页 | 扫描 / 配对 / 连接 / 断开 / 移除，含「一键连接 BS2 Pro」 |
| 图形界面自测 | `bs2pro-gui --self-test` | 自动点一遍所有按钮，验证真实设备行为 |

## 支持设备

| 设备 | 连接方式 | 状态 |
| --- | --- | --- |
| 飞智 BS2 Pro | USB HID（`37d7:1002`） | ✅ 已验证 |
| 飞智 BS2 Pro | 蓝牙 HID（`FlyDigi BS2PRO`） | ✅ 已验证 |

如果你手上有其它飞智设备并且想让它跑起来，欢迎开 Issue 贴上 `lsusb -v` 的输出。

## 安装

### Arch Linux

```bash
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
makepkg -si
```

### Fedora / RHEL / openSUSE

```bash
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
rpmbuild -bb packaging/rpm/bs2proctl.spec
sudo dnf install ~/rpmbuild/RPMS/*/bs2proctl-*.rpm
```

spec 里已经做了非 Fedora 环境的兜底（`_unitdir`、`udevrulesdir`、`debug_package` 等），所以在 Arch 上装个 `rpm` 也能用 `rpmbuild` 打出来。

### 从源码构建（任意发行版）

构建依赖：

| 依赖 | 版本 | 用途 |
| --- | --- | --- |
| CMake | ≥ 3.21 | 构建系统 |
| Qt6 | Core / Gui / Widgets | 核心库与图形界面 |
| C++20 编译器 | GCC 11+ / Clang 16+ | 语言标准 |

Debian/Ubuntu：

```bash
sudo apt install build-essential cmake qt6-base-dev
```

Fedora：

```bash
sudo dnf install gcc-c++ cmake qt6-qtbase-devel
```

Arch：

```bash
sudo pacman -S base-devel cmake qt6-base
```

构建、跑测试、安装：

```bash
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure   # 协议与曲线的单元测试
sudo cmake --install build                   # 装到 /usr
```

`cmake --install` 会一并安装 udev 规则、systemd 单元和 desktop 文件。想装到别处或打包，用 `DESTDIR`：

```bash
DESTDIR=$PWD/stage cmake --install build
```

## 首次配置

### 1. 安装 udev 规则

没有 udev 规则时，`/dev/hidrawN` 只有 root 可读写。规则会把 `TAG+="uaccess"` 打上，让当前登录会话的用户自动获得读写权限（systemd-logind 会通过 ACL 授权，不需要把用户加进 root 组）。

`cmake --install` 已经装好了，手工安装的话：

```bash
sudo install -Dm644 udev/90-flydigi-bs2pro.rules /usr/lib/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

重新插拔设备后验证：

```bash
ls -l /dev/hidraw* | grep hidraw
# crw-rw----+ 1 root root 241, 4 ... /dev/hidraw4
#            ^ ACL 已授予当前用户
```

> **重要**：如果规则是在设备已经连上之后才安装的，udev 只会发 `change` 事件，
> systemd-logind 不会补 ACL。执行一次完整的 `add` 触发即可：
>
> ```bash
> sudo udevadm trigger --action=add
> ```
>
> 或者重新插拔设备 / 重连蓝牙。

### 2. 确认设备被识别

```bash
bs2pro info
```

```
固件版本     0.0.3.5
设备标识     0F:6C:66:E5:66:E4
能力等级     1
固定档位上限 3 档
```

## 蓝牙连接

USB 连接时，数据和供电走同一根线。但如果你想用 ≥27W 的 PD 充电器给散热器供电（开 4 档），
USB 口就被充电器占了，这时就得用蓝牙控制。

### 配对

图形界面里可以直接点：打开「蓝牙」标签页 → 「扫描附近设备」→ 选中 `FlyDigi BS2PRO` → 「配对」→「连接」，或者直接点「一键连接 BS2 Pro」让它全自动跑完。配对失败时界面会给出可读的原因和处理办法。

想用命令行手动配对也行。散热器默认在广播，用 `bluetoothctl` 配对即可：

```bash
bluetoothctl
# 在提示符下依次执行
scan on
# 看到 [NEW] Device XX:66:E5:66:6C:0F FlyDigi BS2PRO 后
# （MAC 首字节可能是 E4/E5/…，以实际扫描结果为准）
pair XX:66:E5:66:6C:0F
trust XX:66:E5:66:6C:0F
connect XX:66:E5:66:6C:0F
scan off
quit
```

配对成功后，BlueZ 会创建一个蓝牙 HID 节点：

```bash
$ bluetoothctl info XX:66:E5:66:6C:0F | grep -E "Paired|Connected"
	Paired: yes
	Connected: yes

$ ls -l /dev/hidraw*
crw-rw----+ 1 root root 241, 4 ... /dev/hidraw4   # USB
crw-rw----+ 1 root root 241, 5 ... /dev/hidraw5   # 蓝牙
```

### 配对失败：设备卡在白名单广播状态

如果扫描能看到设备、信号也正常，但 `pair` 一直报：

```
Failed to pair: org.bluez.Error.ConnectionAttemptFailed
```

用 `btmon` 抓包会看到：

```
> HCI Event: LE Enhanced Connection Complete   Status: Success
> HCI Event: LE Read Remote Used Features      Status: Connection Failed to be Established (0x3e)
```

**"正好 6 个连接间隔后 0x3E" 是蓝牙规范里"从机从未同步上连接"的定义**——设备在发广播，但根本不处理收到的 CONNECT_IND。

典型特征（对照正常设备）：

| | 异常（白名单态） | 正常 |
| --- | --- | --- |
| 广播名 | 无 | `FlyDigi BS2PRO` |
| HID UUID `0x1812` | ❌ 无 | ✅ 有 |
| Battery Service `0x180F` | ❌ 无 | ✅ 有 |
| Connectable | ❌ | ✅ yes |
| SCAN_RSP | 从不回 | 正常回 |

**原因**：设备侧还留着旧主机的绑定，处于"只接受已绑定主机连接"的状态。主机侧 `bluetoothctl remove` 只删了主机侧密钥，**设备本体的配对列表还在**。

**解决**：给设备做本体复位。

1. **断电复位**：拔掉充电器/USB 再插上
2. **长按电源键约 10 秒**，清掉设备本体的配对列表（档位灯会闪烁）
3. 重新扫描，确认广播名是 `FlyDigi BS2PRO` 且带 HID UUID

复位后 MAC 可能会变（实测 `E4:66:E5:66:6C:0F` → `E5:66:E5:66:6C:0F`），以实际扫描结果为准。

### 使用

工具会自动优先选 USB 节点（图形界面同样如此）。想强制走蓝牙：

```bash
bs2pro status --bus bt
bs2pro gear 3 --bus bt
```

或者直接指定节点（总线类型会自动识别）：

```bash
bs2pro status --dev /dev/hidraw5
```

> **权限**：如果 `bs2pro` 报 `Permission denied`，说明 udev 的 `uaccess` 没生效
> （部分发行版的 systemd-logind 不处理这个标签）。把用户加进 `input` 组：
>
> ```bash
> sudo usermod -aG input $USER
> ```
>
> 规则里已经有一条 `MODE="0660", GROUP="input"` 的兜底规则。

### 蓝牙 MAC 与设备标识

蓝牙 MAC 是 `E4:66:E5:66:6C:0F`，而 `bs2pro info` 报的设备标识是 `0F:6C:66:E5:66:E4`
—— 正好是**逐字节倒序**。这是同一个设备的两种表示，可以用来互相印证。

### 蓝牙报告格式

蓝牙 HID 的描述符带 Report ID，和 USB 完全不同：

```
06 A0 FF 09 FF A1 FF 85 01 09 FF 15 00 26 00 01 75 08 95 18 81 02
85 02 09 FF 15 00 26 00 01 75 08 95 18 91 02 C0
```

- 输入报告：Report ID `0x01`，24 字节
- 输出报告：Report ID `0x02`，24 字节

所以蓝牙写入是 `0x02` + 帧 + 补零到 24 字节，而 USB 是 `0x00` + 帧 + 补零到 31 字节。
**用错格式会导致所有命令超时**，工具内部会按总线自动选择。

## 快速上手

```bash
# 看看现在什么状态
bs2pro status

# 切到性能档
bs2pro gear 3

# 直接定速 2800 RPM
bs2pro rpm 2800

# 回到固定档位
bs2pro rpm-exit

# 关灯
bs2pro rgb off
```

不想敲命令就开图形界面：

```bash
bs2pro-gui        # 或者 bs2pro gui
```

## 图形界面（bs2pro-gui）

Qt6 Widgets 写的原生界面，和 CLI 共用 `src/core` 里的同一套协议实现。界面上没有「Web 视图」，也不需要先起一个后台服务：设备访问在一个后台线程里串行完成，界面只收状态。

**界面布局**（四个标签页 + 系统托盘图标）：

```
┌─ bs2pro · 飞智 BS2 Pro 控制台 ────────────────────────────┐
│ [风扇] [自动温控] [蓝牙] [设备]                             │
│                                                           │
│  风扇页：                                                  │
│  ┌─ 实时转速 ─────────┐  ┌─ 固定档位 ───────────────────┐  │
│  │  2400              │  │ [1 档 静音][2 档 标准]      │  │
│  │  目标 2400 RPM     │  │ [3 档 性能][4 档 极速]      │  │
│  │  ▓▓▓▓▓▓░░░░░░░░░░  │  └────────────────────────────┘  │
│  │  固定 3 档（性能）  │  ┌─ 实时定速 ───────────────────┐  │
│  └────────────────────┘  │ ──────●──────── 2800 RPM    │  │
│  ┌─ 温度 ─────────────┐  │ [应用转速] [退出实时]        │  │
│  │  62.0 ℃            │  └────────────────────────────┘  │
│  └────────────────────┘  ┌─ 灯效 ──────────────────────┐  │
│                          │ ☑ 灯效   ☑ 档位灯            │  │
│                          └────────────────────────────┘  │
└───────────────────────────────────────────────────────────┘
```

- **风扇页**：左边是实测转速（大字号）、目标转速、转速条、当前工作模式和 CPU 温度；右边是四个档位按钮、实时定速滑块（0..4500 RPM，步进 50）和两个灯效开关。被固件能力等级锁住的档位按钮会自动置灰，鼠标悬停给出原因。
- **自动温控页**：可拖拽的风扇曲线编辑区（温度 30..100℃、转速 0..4500 RPM），下面有「静音 / 均衡 / 性能」三个预设和「启动自动温控」按钮。启动后按钮变成「停止自动温控」，停止时会自动退出实时转速模式。
- **自动温控的实时反馈**：曲线下面有一块「实时反馈」区，显示运行状态（轮询间隔、死区）、当前 CPU 温度、当前目标转速、设备实测转速和正在使用的曲线；再下面是一个「最近调整记录」日志框，按时间戳记下每一轮真正下发了新转速的时刻（死区内的重复计算不会刷屏）。
- **蓝牙页**：不用手敲 `bluetoothctl` 了。显示适配器状态（名称 / 是否开启 / 是否扫描中），「扫描附近设备」列出附近蓝牙设备（名称、MAC、已连接/已配对/已信任、信号强度），飞智 BS2 Pro 会高亮加粗。选中一台后可以「配对」「连接」「断开」「移除」，或者直接点「一键连接 BS2 Pro」——它会自动扫描 → 找到 `FlyDigi BS2PRO` → 配对 → 信任 → 连接。配对失败时会给出可读的原因和处理办法（比如设备卡在白名单状态时要断电复位 + 长按电源键 10 秒）。
- **设备页**：固件版本、设备标识、能力等级（含固定档位上限）、hidraw 节点、当前使用的温度传感器，以及一个最多保留 300 行的日志框。
- **托盘**：最小化到托盘，图标 tooltip 显示当前转速和温度；关闭窗口时提示「已最小化到托盘，右键可退出」。设备掉线/重连、命令失败会以托盘气泡报错。

> **截图占位**：`docs/screenshot-gui.png`（待补一张实际运行截图，替换掉上面的文字示意图）。

界面顶部的连接状态条会显示当前走的是 USB 还是蓝牙、节点路径是什么。图形界面每 2 秒刷新一次状态；自动温控的轮询间隔和死区固定为 5s / 100 RPM（要调就 `bs2pro auto --interval ... --hysteresis ...`）。

### 自动化自测

图形界面在 SSH / Wayland 会话里没法用鼠标点，所以内置了两个自测开关，会真的去操作设备并把结果打到 stdout：

```bash
# 把每个按钮点一遍：切档位、定速、灯效、档位灯、自动温控、蓝牙扫描
bs2pro-gui --self-test

# 蓝牙专项：断开 → 一键连接 → 确认 hidraw 节点恢复
bs2pro-gui --self-test-bt
```

两者都会以「失败项数量」作为退出码（0 = 全部通过）。自测会检测有没有别的 `bs2pro-gui` 实例在跑——两个实例同时写同一个 HID 设备会让转速断言不可靠，这时候会打一条警告。

> 注意：BS2 Pro 是 HID 外设，`断开` 之后它通常会在一秒内自己重连，这是设备行为不是软件问题。想彻底断开就把它断电。

## 自动温控

`bs2pro auto` 会读取 CPU 温度，按曲线自动调整转速，并在退出时恢复原来的固定档位。

```bash
# 用默认曲线
bs2pro auto

# 自定义曲线（温度:转速，逗号分隔）
bs2pro auto --curve "35:0,45:1700,55:2400,65:3000,75:4000"

# 调整轮询间隔（秒）和死区（RPM）
bs2pro auto --interval 3 --hysteresis 100
```

默认曲线对齐 BS2 Pro 的四档转速表：

| 温度 | 转速 |
| --- | --- |
| ≤35℃ | 0 RPM |
| 45℃ | 1700 RPM（静音） |
| 55℃ | 2400 RPM（标准） |
| 65℃ | 3000 RPM（性能） |
| ≥75℃ | 4000 RPM（极速） |

**死区**（`--hysteresis`）用来抑制抖动：温度在两个控制点之间小幅波动时，只有转速变化超过死区才会真正下发命令，避免风扇频繁启停。

### 开机自启

```bash
sudo systemctl enable --now bs2pro.service
```

服务以 root 运行，不依赖 udev 规则。日志：

```bash
journalctl -u bs2pro -f
```

### 温度传感器

自动温控默认挑最可信的 CPU 温度通道。可以先看看有哪些：

```bash
bs2pro sensors
```

```
* Package id 0                   61.0℃  /sys/class/hwmon/hwmon7/temp1_input
  CPU                            62.0℃  /sys/class/hwmon/hwmon6/temp1_input
  x86_pkg_temp                   61.0℃  /sys/class/thermal/thermal_zone6
  ...
```

带 `*` 的是默认使用的通道，优先级顺序是 `Package` > `Tdie` > `coretemp`/`k10temp` > 其它 hwmon > `thermal_zone`。

## 命令参考

```
bs2pro <命令> [参数]
bs2pro gui                     # 转发到 bs2pro-gui
bs2pro-gui                     # 直接启动图形界面

命令:
  info                读取固件版本 / 设备标识 / 能力等级
  status              读取工作状态 / 转速 / 档位表 / 灯效
  gear <1-4>          切换固定档位
  rpm <RPM>           进入实时转速模式并设定目标转速
  rpm-exit            退出实时转速模式
  auto                按 CPU 温度自动调速（前台运行）
  monitor             持续打印设备状态上报
  rgb <on|off>        灯效开关
  light <on|off>      档位灯开关
  sensors             列出可用的 CPU 温度传感器

选项:
  --dev <路径>        指定 hidraw 节点
  --bus <auto|usb|bt> 强制连接方式（默认自动识别）
  --json              以 JSON 输出
  --timeout <毫秒>    单次查询超时（默认 1500）

auto 专用参数:
  --curve <曲线>      温度:转速，逗号分隔
  --interval <秒>     轮询间隔（默认 5）
  --hysteresis <RPM>  死区（默认 100）
```

`info` / `status` / `sensors` 支持 `--json`，方便脚本处理：

```bash
bs2pro status --json
```

```json
{
  "workMode": 2,
  "workModeName": "固定 2 档（标准）",
  "currentRpm": 2200,
  "targetRpm": 2400,
  "gearTable": [1700, 2400, 3000, 4000],
  "rgb": true
}
```

```bash
bs2pro info --json
```

```json
{
  "firmware": "0.0.3.5",
  "deviceId": "0F:6C:66:E5:66:E4",
  "capabilityTier": 1,
  "maxFixedGear": 3
}
```

`sensors --json` 输出数组，每项含 `label`、`path`、`tempC`。

## 为什么 4 档（极速）设不上去

这是本项目的用户最常问的问题，答案在固件里。

设备有一个**控制器能力等级**（命令 `0x07`），固件根据它决定接受几档：

| 能力等级 | `0x08` 固定档位上限 | `0x26` 档位转速上限 |
| --- | --- | --- |
| 1 | 3 档 | 2 档 |
| 2 | 4 档 | 3 档 |
| 其它 | 4 档 | 4 档 |

关键点：**固件对超出范围的档位不会报错，而是直接忽略，但仍然回一个成功 ACK**。所以官方客户端和第三方工具如果不自己检查，就会显示"设置成功"但风扇根本没变。

`bs2proctl` 会在下发前自检，直接告诉你原因：

```bash
$ bs2pro gear 4
错误: 控制器能力等级 1 最高只支持 3 档，4 档会被固件忽略
```

图形界面里对应档位按钮是灰的，悬停能看到同样的原因。

### 能力等级由 PD 供电决定（已实测确认）

飞智官方 FAQ 给了提示：

> 当电脑供电或者部分 A-C 头供电时，由于输出协议限制，无法去开启最大档位，BS2 Pro 版需使用 ≥27W 的 PD 充电头。

**这一点已经用同一台设备实测验证过了。** 同一台 BS2 Pro，只改供电方式：

| 供电方式 | `0x07` 能力等级 | 4 档 |
| --- | --- | --- |
| 笔记本 USB 口 / 扩展坞（< 27W） | **1** | ❌ 被固件忽略 |
| 27W PD 充电器直连 | **3** | ✅ 4000 RPM |

实测输出：

```bash
# 扩展坞供电时
$ bs2pro info
能力等级     1
固定档位上限 3 档

# 换 27W PD 充电器后
$ bs2pro info
能力等级     3
固定档位上限 4 档

$ bs2pro gear 4
已切到 极速（4 档）
工作状态     固定 4 档（极速）
目标转速     4000 RPM
```

所以**能力等级确实是固件根据 PD 供电合约协商出来的**。想开 4 档，换个 ≥27W 的 PD 充电器直连即可。

注意：用 27W 充电器供电时 USB 口被占用，控制要走蓝牙（见上一节）。

## 协议文档

通信走 hidraw 节点，USB 和蓝牙两条链路。**帧协议完全相同，只有外层报告格式不同。**

### USB 报告描述符（40 字节）

```
06 A0 FF 09 01 A1 01 09 03 15 80 25 7F 35 00 45 FF
75 08 95 20 81 02 09 05 15 80 25 7F 35 00 45 FF 75
08 95 1F 91 02 C0
```

解出来是：

- Usage Page `0xFFA0`（厂商自定义）
- **输入报告 32 字节**，**输出报告 31 字节**
- **没有 Report ID 项** —— 这是「无编号报告」

这一点很关键：通过 hidraw 写入时必须在前面补一个 `0x00` 占位报告 ID，内核会在发起 USB 传输前把它剥掉，固件实际看到的是 31 字节的 `5A A5 ...`。补错（比如补成 `0x02`）会导致所有命令超时。

### 蓝牙报告描述符（38 字节）

```
06 A0 FF 09 FF A1 FF 85 01 09 FF 15 00 26 00 01 75 08 95 18 81 02
85 02 09 FF 15 00 26 00 01 75 08 95 18 91 02 C0
```

- 输入报告：Report ID `0x01`，24 字节
- 输出报告：Report ID `0x02`，24 字节

蓝牙写入是 `0x02` + 帧 + 补零到 24 字节。**比 USB 短 7 字节**，长帧在蓝牙上会被拒绝。

### 两种报告的对比

| | USB | 蓝牙 |
| --- | --- | --- |
| 总线 | `0003` | `0005` |
| HID_ID | `0003:000037D7:00001002` | `0005:00000000:00000000` |
| 报告 ID | 无（无编号） | 输入 `0x01` / 输出 `0x02` |
| 输出数据区 | 31 字节 | 24 字节 |
| 输入数据区 | 32 字节 | 24 字节 |
| hidraw 写入 | `0x00` + 帧 + 补零到 31 | `0x02` + 帧 + 补零到 24 |

工具会读 sysfs 里的 `HID_ID` 自动判断，也可以用 `--bus usb|bt` 强制指定。

### 帧格式

```
5A A5 | cmd | len | payload... | checksum
```

- `len` = `2 + len(payload)`
- `checksum` = `(cmd + len + sum(payload)) & 0xFF`

例：查询固件版本 → `5A A5 01 02 03`

### 命令字

| 命令 | 方向 | 含义 |
| --- | --- | --- |
| `0x01` | 主机→设备 | 查询固件版本 |
| `0x02` | 主机→设备 | 查询初始化状态 |
| `0x03` | 主机→设备 | 初始化控制器并选中 1 档 |
| `0x04` | 主机→设备 | 查询 6 字节设备标识 |
| `0x07` | 主机→设备 | 查询控制器能力等级 |
| `0x08` | 主机→设备 | 设置固定档位（1..4） |
| `0x09` | 主机→设备 | 查询运行配置字节 |
| `0x21` | 主机→设备 | 设置实时目标转速（2 字节小端） |
| `0x22` | 主机→设备 | 查询实测/目标转速 |
| `0x23` | 主机→设备 | 进入实时转速模式 |
| `0x24` | 主机→设备 | 退出实时转速模式 |
| `0x25` | 主机→设备 | 查询工作状态与当前档位 |
| `0x26` | 主机→设备 | 设置某个档位的 RPM |
| `0x27` | 主机→设备 | 查询四档 RPM 表 |
| `0x45` | 主机→设备 | 查询灯效开关 |
| `0x46` | 主机→设备 | 灯效开关 |
| `0x48` | 主机→设备 | 档位灯开关 |
| `0xEF` | 设备→主机 | 状态上报（约每 500ms 一次） |

### 状态上报 `0xEF`

负载 9 字节：

```
32 02 05 60 09 60 09 97 02
│  │  │  └──┬──┘ └──┬──┘ └┬┘
│  │  │     │       │     └─ 保留/计数
│  │  │     │       └─────── 目标转速（小端 uint16）
│  │  │     └─────────────── 实测转速（小端 uint16）
│  │  └───────────────────── 保留
│  └──────────────────────── 模式（bit0=实时转速模式）
└─────────────────────────── 档位设置（低 4 位 = (档位-1)*2）
```

档位字节的低 4 位编码：`0x0`→1 档，`0x2`→2 档，`0x4`→3 档，`0x6`→4 档。

### 两个坑

**坑一：`0x08` 之后立刻发 `0x25` 会被丢弃。**

实测：发完 `0x08` 马上发 `0x25`，设备完全不响应；间隔 50ms 以上才正常。所以切档后要等一会儿再查询，并且要重试。`bs2pro gear` 做了 120ms × 4 次的重试，图形界面切档后等 150ms 再刷新状态。

**坑二：档位超范围时固件回成功 ACK。**

见上一节。下发前必须自己用能力等级做校验。

## 故障排查

### `没有找到飞智 BS2 Pro`

```bash
lsusb | grep 37d7
```

- 没有任何输出 → 设备没插好，或者没开机（短按电源键）
- 有输出但没有 hidraw → `ls /sys/class/hidraw/*/device/uevent | xargs grep -l 37d7`

### `打开 /dev/hidrawN 失败: permission denied`

udev 规则没生效。重新加载并触发：

```bash
sudo udevadm control --reload-rules && sudo udevadm trigger
```

或者临时用 root 跑一次验证：

```bash
sudo bs2pro info
```

### 命令超时

- 确认设备是 USB 连接（蓝牙 HID 的路径不同）
- 试试 `--timeout 3000`
- 如果刚发过 `0x08`，等 200ms 再查询

### 转速设了但没变

- 风扇有物理惯性，实测转速需要 1~3 秒才能跟上目标值
- 检查 `bs2pro status` 里的「目标转速」是否真的变了——变了说明命令生效，只是风扇还没转起来

### 机器很热时设的转速会被设备改回去

**这是固件的过热保护，不是软件 bug。**

实测：CPU 76~81℃ 时，无论主机设 800 还是 2200 RPM，设备都会在 1~2 秒后自己回到 3500~3800 RPM。冷机时则完全听话（目标转速精确匹配）。

也就是说，**设备在高温下会强制拉高转速保护机器，主机侧的设定会被固件覆盖**。这是设计行为，除非把机器降温，否则改不回来。

排查方法：

```bash
# 看设备当前的目标转速是不是被改回去了
bs2pro status
```

如果「目标转速」和你刚设的值不一致，而且 CPU 温度很高，那就是过热保护在起作用。

### 图形界面打不开

- 确认装的是带 GUI 的包（`bs2pro-gui` 和 `bs2pro` 一起安装）
- 远程/无显示环境下 Qt6 起不来是正常的，用 CLI
- Wayland 下托盘图标依赖桌面环境支持，没有托盘时界面本身照常可用

## 安全说明

- 所有命令都是标准 HID 输出报告，不涉及固件刷写
- 本项目**没有**实现灯效流上传（`0x41`/`0x42`/`0x47`）。逆向资料表明 `0x47` 的帧索引没有越界检查，错误的索引会写坏固件内存，因此刻意不暴露
- 自动温控退出时会调用 `0x24` 退出实时转速模式，恢复之前的固定档位

## 免责声明

本项目是第三方开源工具，与飞智（Flydigi）官方无关，也未获得官方授权。

散热器的转速、灯效属于正常功能控制，但任何第三方控制工具都存在误操作导致设备异常的风险。请自行评估后使用。因使用本项目造成的设备损坏、数据丢失或其它损失，作者不承担责任。

## 致谢

- [THRM](https://github.com/TIANLI0/THRM) —— 飞智 BS 系列的开源控制中心。本项目的协议文档大量参考了它的逆向成果，并在此基础上做了真机验证和修正（例如档位字节的编码与能力等级的档位上限逻辑）。
- 飞智官方帮助中心 —— 供电与档位关系的说明。

## 许可证

[MIT](LICENSE)
