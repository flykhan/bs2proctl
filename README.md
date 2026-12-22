# bs2proctl

> 在 Linux 上控制飞智 BS2 Pro 笔记本压风散热器：读转速、切档位、任意定速、灯效开关，以及基于 CPU 温度的自动风扇曲线。

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Go](https://img.shields.io/badge/Go-1.24+-00ADD8?logo=go)](https://go.dev/)
[![Platform](https://img.shields.io/badge/Linux-x86__64-fcc624?logo=linux)](https://www.linux.org/)

---

## 这是什么

飞智 BS2 Pro 是一款笔记本压风式散热器，官方只提供 Windows 的「飞智空间站」客户端，Linux 下没有任何官方支持。

`bs2proctl` 通过 USB HID 或蓝牙 HID 直接和散热器对话，在 Linux 上实现完整的风扇控制。它不依赖官方软件，也不需要 root——装一条 udev 规则就能用。

USB 和蓝牙走的是**同一套帧协议**，但外层报告格式不同（USB 是无编号 31 字节，蓝牙是 Report ID `0x02` + 24 字节）。工具会自动识别，不需要你操心。

**协议是逆向出来的**，全部命令字、帧格式和校验算法都整理在下面，并且每一条都在真机上验证过（固件 `0.0.3.5`）。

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

## 支持设备

| 设备 | 连接方式 | 状态 |
| --- | --- | --- |
| 飞智 BS2 Pro | USB HID（`37d7:1002`） | ✅ 已验证 |
| 飞智 BS2 Pro | 蓝牙 HID（`FlyDigi BS2PRO`） | ✅ 已验证 |

如果你手上有其它飞智设备并且想让它跑起来，欢迎开 Issue 贴上 `lsusb -v` 的输出。

## 安装

### Arch Linux

```bash
# 从 AUR（如果已发布）
yay -S bs2proctl

# 或者从源码构建
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
makepkg -si
```

### Fedora / RHEL / openSUSE

```bash
# 从源码构建 RPM
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
rpmbuild -bb packaging/rpm/bs2proctl.spec
sudo dnf install ~/rpmbuild/RPMS/*/bs2proctl-*.rpm
```

### 从源码（任意发行版）

需要 Go 1.24 或更新版本：

```bash
git clone https://github.com/flykhan/bs2proctl
cd bs2proctl
make          # 产出 ./bs2pro 静态二进制
sudo make install
```

`CGO_ENABLED=0`，产物是**完全静态**的单文件二进制，直接拷到目标机器上也能跑。

## 首次配置

### 1. 安装 udev 规则

没有 udev 规则时，`/dev/hidrawN` 只有 root 可读写。规则会把 `TAG+="uaccess"` 打上，让当前登录会话的用户自动获得读写权限（systemd-logind 会通过 ACL 授权，不需要把用户加进 root 组）。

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

散热器默认在广播，用 `bluetoothctl` 配对即可：

```bash
bluetoothctl
# 在提示符下依次执行
scan on
# 看到 [NEW] Device E4:66:E5:66:6C:0F FlyDigi BS2PRO 后
pair E4:66:E5:66:6C:0F
trust E4:66:E5:66:6C:0F
connect E4:66:E5:66:6C:0F
scan off
quit
```

配对成功后，BlueZ 会创建一个蓝牙 HID 节点（`HID_ID` 是 `0005:00000000:00000000`）：

```bash
$ bluetoothctl info E4:66:E5:66:6C:0F | grep -E "Paired|Connected"
	Paired: yes
	Connected: yes

$ ls -l /dev/hidraw*
crw-rw----+ 1 root root 241, 4 ... /dev/hidraw4   # USB
crw-rw----+ 1 root root 241, 5 ... /dev/hidraw5   # 蓝牙
```

### 使用

工具会自动优先选 USB 节点。想强制走蓝牙：

```bash
bs2pro status --bus bt
bs2pro gear 3 --bus bt
```

或者直接指定节点（总线类型会自动识别）：

```bash
bs2pro status --dev /dev/hidraw5
```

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

## 自动温控

`bs2pro auto` 会读取 CPU 温度，按曲线自动调整转速，并在退出时恢复原来的固定档位。

```bash
# 用默认曲线
bs2pro auto

# 自定义曲线（温度:转速，逗号分隔）
bs2pro auto --curve "35:0,45:1700,55:2400,65:3000,75:4000"

# 调整轮询间隔和死区
bs2pro auto --interval 3s --hysteresis 100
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
  --timeout <时长>    单次查询超时（默认 1.5s）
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

那能力等级又是谁决定的？飞智官方 FAQ 给了提示：

> 当电脑供电或者部分 A-C 头供电时，由于输出协议限制，无法去开启最大档位，BS2 Pro 版需使用 ≥27W 的 PD 充电头。

也就是说，能力等级很可能是固件根据 **PD 供电合约** negotiated 出来的。用笔记本 USB 口或普通扩展坞供电时拿不到 27W，等级就停在 1，4 档自然被锁。

**想开 4 档，换个 ≥27W 的 PD 充电器直连。**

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

### USB 报告描述符原文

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

实测：发完 `0x08` 马上发 `0x25`，设备完全不响应；间隔 50ms 以上才正常。所以切档后要等一会儿再查询，并且要重试。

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
- 试试 `--timeout 3s`
- 如果刚发过 `0x08`，等 200ms 再查询

### 转速设了但没变

- 风扇有物理惯性，实测转速需要 1~3 秒才能跟上目标值
- 检查 `bs2pro status` 里的「目标转速」是否真的变了——变了说明命令生效，只是风扇还没转起来

## 安全说明

- 所有命令都是标准 HID 输出报告，不涉及固件刷写
- 本项目**没有**实现灯效流上传（`0x41`/`0x42`/`0x47`）。逆向资料表明 `0x47` 的帧索引没有越界检查，错误的索引会写坏固件内存，因此刻意不暴露
- 自动温控退出时会调用 `0x24` 退出实时转速模式，恢复之前的固定档位

## 免责声明

本项目是第三方开源工具，与飞智（Flydigi）官方无关，也未获得官方授权。

散热器的转速、灯效属于正常功能控制，但任何第三方控制工具都存在误操作导致设备异常的风险。请自行评估后使用。因使用本项目造成的设备损坏、数据丢失或其它损失，作者不承担责任。

## 致谢

- [THRM](https://github.com/TIANLI0/THRM) —— 飞智 BS 系列的开源控制中心。本项目的协议文档大量参考了它的逆向成果（尤其是 `internal/deviceproto` 包），并在此基础上做了真机验证和修正（例如档位字节的编码与能力等级的档位上限逻辑）。
- 飞智官方帮助中心 —— 供电与档位关系的说明。

## 许可证

[MIT](LICENSE)
