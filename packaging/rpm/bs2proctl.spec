Name:           bs2proctl
Version:        0.2.0
Release:        1%{?dist}
Summary:        飞智 BS2 Pro 笔记本压风散热器的 Linux 控制工具
License:        MIT
URL:            https://github.com/flykhan/bs2proctl
Source0:        %{url}/archive/refs/tags/v%{version}.tar.gz
BuildRequires:  golang
%description
bs2proctl 通过 USB HID 直接控制飞智 BS2 Pro 笔记本压风散热器：
读取固件版本与实时转速、切换固定档位、设定任意实时转速、开关灯效，
并内置基于 CPU 温度的自动风扇曲线。

# 在 Fedora 上这些宏由 systemd-rpm-macros 提供；在 Arch 等非 RPM 发行版上
# 用 rpmbuild 构建时不存在，这里补上兜底定义，保证 spec 两边都能用。
%{!?udevrulesdir:%define udevrulesdir /usr/lib/udev/rules.d}
%{!?_unitdir:%define _unitdir /usr/lib/systemd/system}

# 在 Arch 上用 rpmbuild 构建时，debuginfo 插件会生成空的 debugfiles.list 导致
# 构建失败。这个包是剥离过的静态二进制，本来也不需要 debuginfo。
%global debug_package %{nil}

%prep
%setup -q

%build
export CGO_ENABLED=0
export GOCACHE=%{_builddir}/.gocache
go build -trimpath \
  -ldflags "-s -w -X main.version=%{version}" \
  -o bs2pro ./cmd/bs2pro

%install
install -Dm755 bs2pro %{buildroot}%{_bindir}/bs2pro
install -Dm644 udev/90-flydigi-bs2pro.rules \
  %{buildroot}%{udevrulesdir}/90-flydigi-bs2pro.rules
install -Dm644 systemd/bs2pro.service \
  %{buildroot}%{_unitdir}/bs2pro.service

%post
%{?systemd_post:%systemd_post bs2pro.service}

%preun
%{?systemd_preun:%systemd_preun bs2pro.service}

%postun
%{?systemd_postun_with_restart:%systemd_postun_with_restart bs2pro.service}

%files
%license LICENSE
%doc README.md
%{_bindir}/bs2pro
%{udevrulesdir}/90-flydigi-bs2pro.rules
%{_unitdir}/bs2pro.service

%changelog
* Tue Dec 22 2026 flykhan <liubo666666@outlook.com> - 0.2.0-1
- 支持蓝牙 HID 连接

* Sat Dec 20 2026 flykhan <liubo666666@outlook.com> - 0.1.0-1
- 首个公开版本
