Name:           bs2proctl
Version:        0.4.0
Release:        1%{?dist}
Summary:        飞智 BS2 Pro 笔记本压风散热器的 Linux 控制工具
License:        MIT
URL:            https://github.com/flykhan/bs2proctl
Source0:        %{url}/archive/refs/tags/v%{version}.tar.gz
BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  qt6-qtbase-devel
BuildRequires:  systemd-rpm-macros
%description
bs2proctl 通过 USB HID 或蓝牙 HID 直接控制飞智 BS2 Pro 笔记本压风散热器：
读取固件版本与实时转速、切换固定档位、设定任意实时转速、开关灯效，
并内置基于 CPU 温度的自动风扇曲线。

包内含命令行工具 bs2pro 和 Qt6 图形界面 bs2pro-gui。

# 在 Fedora 上这些宏由 systemd-rpm-macros / rpm 提供；在 Arch 等非 RPM 发行版上
# 用 rpmbuild 构建时不存在，这里补上兜底定义，保证 spec 两边都能用。
%{!?udevrulesdir:%define udevrulesdir /usr/lib/udev/rules.d}
%{!?_unitdir:%define _unitdir /usr/lib/systemd/system}
%{!?_licensedir:%define _licensedir /usr/share/licenses}

# 在 Arch 上用 rpmbuild 构建时，debuginfo 插件会生成空的 debugfiles.list 导致
# 构建失败。这个包不依赖 debuginfo 子包，直接关掉。
%global debug_package %{nil}

%prep
%setup -q

%build
# CMAKE_INSTALL_LIBDIR 必须固定成 lib：%{_lib} 在 Fedora x86_64 上是 lib64，
# 而 udev 规则和 systemd 单元必须落在 /usr/lib 下。项目不安装任何库文件，
# 所以这个覆盖没有副作用。
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=%{_prefix} \
  -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build --parallel

%install
DESTDIR=%{buildroot} cmake --install build

%post
%{?systemd_post:%systemd_post bs2pro.service}

%preun
%{?systemd_preun:%systemd_preun bs2pro.service}

%postun
%{?systemd_postun_with_restart:%systemd_postun_with_restart bs2pro.service}

# README 和 LICENSE 由 cmake install 装到 share/doc/%{name} 与
# share/licenses/%{name}，这里用绝对路径标记，避免和 %doc/%license 的
# 自动安装路径重复。
%files
%license %{_licensedir}/%{name}/LICENSE
%doc %{_datadir}/doc/%{name}/README.md
%{_bindir}/bs2pro
%{_bindir}/bs2pro-gui
%{udevrulesdir}/90-flydigi-bs2pro.rules
%{_unitdir}/bs2pro.service
%{_datadir}/applications/bs2pro-gui.desktop
%{_datadir}/icons/hicolor/*/apps/bs2pro.png

%changelog
* Tue Dec 22 2026 flykhan <liubo666666@outlook.com> - 0.3.0-1
- 重写为 C++20 / Qt6（CMake 构建），新增图形界面 bs2pro-gui

* Tue Dec 22 2026 flykhan <liubo666666@outlook.com> - 0.2.0-1
- 支持蓝牙 HID 连接

* Sat Dec 20 2026 flykhan <liubo666666@outlook.com> - 0.1.0-1
- 首个公开版本
