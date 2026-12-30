# WifiKeeper

[English](README.md) | **简体中文**

一个极小的原生 Win32 Windows 托盘程序：定时检测网络，断线后自动重连 Wi-Fi，并使用保存的 802.1X（PEAP-MSCHAPv2）账号密码完成登录。

专为 WPA2/WPA3-Enterprise 网络（例如 `BCHD`）设计：Windows 不会保存这类网络的 802.1X 用户名/密码，断线后通常会停在凭据验证，无法无人值守恢复。

不依赖 .NET、Python、Electron，也不需要安装器。可执行文件约 **181 KB**。

## 功能

- 常驻系统托盘，无常驻主窗口。
- 按可配置间隔检测网络（5–3600 秒，默认 30 秒）。
- 断网后自动重连并重新认证。
- 密码使用 Windows DPAPI（当前用户）加密保存。
- 网络下拉选择，支持刷新扫描、信号强度、加密类型、是否已保存；也可手动输入隐藏 SSID。
- 托盘菜单：立即检测并重连、设置、查看日志、开机自动启动、退出。
- 四种托盘图标状态：已连接、重连中、离线重试中、尚未配置。
- 国际化：支持 **简体中文** 与 **English**，可跟随系统语言自动选择。
- 单个小程序 + 清单文件即可运行，图标已作为 Win32 资源内嵌。

## 内存与 CPU

Windows 11 x64 实测（真实配置、托盘后台运行）：

| 状态 | 工作集 | 私有字节 | 私有工作集（任务管理器“内存”） | CPU |
|---|---:|---:|---:|---:|
| 托盘后台常驻（已配置、在线） | ~16.2 MB | ~2.9 MB | ~2.2 MB | 累计 ~0.06 s |
| 打开/关闭托盘菜单后 | ~16.3 MB | ~2.9 MB | ~2.2 MB | 不增长 |
| 设置窗口打开时（独立子进程） | 托盘 ~16.3 MB / ~2.9 MB；设置 ~14 MB / ~2.2 MB | | | 子进程关闭即退出 |
| 关闭设置窗口后 | ~16.3 MB | ~2.9 MB | ~2.2 MB | 不上涨 |

- 工作集里大部分是系统共享 DLL 页面（`user32`、`shell32`、`winhttp`、`wlanapi` 等）；私有内存不到 3 MB。
- 托盘进程不加载 WinForms、GDI+ 或 .NET 运行时。
- 设置窗口由短命的子进程（`--settings`）打开，保存或取消后退出，托盘内存不残留上涨。
- 托盘进程调用 `ImmDisableIME`，避免打开托盘菜单时被注入输入法 DLL（否则会多出约 15 MB）；设置子进程保留输入法，方便输入中文 SSID。
- 后台只有一个阻塞等待事件的线程，没有轮询或界面刷新定时器。

## 工作原理

1. 每隔 N 秒用 WinHTTP 无代理请求三个 `generate_204` 接口，任意一个返回 HTTP `204` 即视为在线：
   - `http://connect.rom.miui.com/generate_204`
   - `http://connectivitycheck.platform.hicloud.com/generate_204`
   - `http://wifi.vivo.com.cn/generate_204`
2. 离线时后台线程：
   - 确认目标网络在当前扫描结果中有信号（或当前已关联该网络）；普通热点无信号时跳过本次连接尝试，托盘显示“未检测到热点信号”，仍按退避策略稍后重试（手动配置的隐藏网络不做此检查，直接尝试连接）；
   - 生成 PEAP-MSCHAPv2 的 EAP 用户凭据 XML；
   - 用 `WlanSetProfileEapXmlUserData` 写入现有 Windows WLAN 配置文件（优先机器级，权限不足回退当前用户级）；
   - 调用 `WlanDisconnect` + `WlanConnect` 触发重新认证；
   - 最多等待 12 秒确认联网恢复。
3. 失败后按 30s → 60s → 120s → 180s 退避重试；联网成功或手动点击“立即检测并重连”会重置退避。
4. 复用现有 WLAN 配置文件（保留服务器证书校验设置），不会新建或覆盖它。

## 国际化

支持语言：

- **跟随系统**：中文 Windows 显示简体中文，其它语言系统显示 English。
- **简体中文**
- **English**

在 **设置 → 界面语言** 中选择语言，点击 **保存并应用** 后立即生效：设置窗口关闭，托盘重载菜单、提示、气泡和日志语言；下次打开设置也会使用新语言。

语言设置保存在 `config.xml`：

```xml
<Language>auto</Language> <!-- auto | zh-CN | en-US -->
```

旧配置没有 `<Language>` 时默认 `auto`，无需重新输入密码。本地化范围包括托盘菜单与提示、状态文本、气泡通知、设置窗口、网络与加密类型标签、校验与错误弹窗、日志消息。全部翻译集中在 `native/strings.h` 的 X-Macro 表中。

## 使用

直接运行：

```text
dist\WifiKeeper.exe
```

移动程序时请保持以下文件在一起：

```text
WifiKeeper.exe
WifiKeeper.exe.manifest
```

首次运行（或配置不完整）会打开设置窗口：

1. **无线网络**：从下拉列表选择，或直接输入隐藏 SSID；点 **刷新** 重新扫描。首次使用前请先在 Windows 里手动连接成功一次该网络，以生成 WLAN 配置文件并保留证书设置。
2. **用户名**：支持 `DOMAIN\user` 或 `user@domain`。
3. **密码**：使用 Windows DPAPI 加密，仅保存给当前用户。
4. **检查间隔**：5–3600 秒，默认 30。
5. **界面语言**：跟随系统、简体中文、English，保存后生效。
6. **开机自动启动**：可选，写入当前用户 `HKCU\...\Run`。

托盘右键菜单：

- **立即检测并重连**：忽略退避间隔，马上检测一次。
- **设置...**：打开设置窗口（也可双击托盘图标或再次运行 exe）。
- **查看日志**：用记事本打开日志。
- **开机自动启动**：切换自启；启动时会自动修正 exe 路径。
- **退出**

托盘图标颜色：绿色=已连接，橙色=重连中，红色=离线重试中，灰色=尚未配置。

## 文件位置

```text
%LOCALAPPDATA%\WifiKeeper\config.xml       配置（密码为 DPAPI 密文）
%LOCALAPPDATA%\WifiKeeper\wifi_keeper.log  运行日志（>512 KB 自动轮转一份 .old）
```

日志不记录密码和 EAP XML。

## 系统要求与限制

- Windows 10/11 x64。
- 目标网络必须已有 Windows WLAN 配置文件，并使用 **PEAP-MSCHAPv2** 的 WPA2/WPA3-Enterprise 认证；程序不会创建或修改 WLAN 配置文件。
- 如果服务器证书需要人工确认，Windows 仍可能阻止无人值守认证；配置里已信任服务器根证书的网络可无提示连接。
- 开机自启在用户登录后生效；锁屏时继续运行，注销/重启后需再次登录。
- 退出时会等待当前 WinHTTP/WLAN 探测结束（通常毫秒级，最坏几秒）。

排错：

- **找不到 WLAN 配置文件**：先在 Windows 中手动连接一次该网络再试。
- **写入 802.1X 凭据失败**：检查用户名/密码，并确认网络使用 PEAP-MSCHAPv2。
- 通过托盘“查看日志”查看带时间戳的状态变化和错误。

## 源码与构建

```text
native/wk.h                     公共定义
native/strings.h                中英文字符串表（X-Macro）
native/strings.c                语言选择与查询
native/config.c                 路径、日志、XML 配置、DPAPI、开机自启
native/wlan.c                   WLAN API、PEAP 凭据、网络列表
native/netcheck.c               WinHTTP 204 探测
native/main.c                   托盘窗口、后台线程、设置窗口
native/resource.h               Win32 资源 ID
native/resources.rc             内嵌图标资源
native/WifiKeeper.exe.manifest  视觉样式与 DPI 感知清单
assets/icons/*.ico              图标源文件（编译进 exe）
build.ps1                       构建脚本
```

使用 Zig 0.14.1 构建（不需要 Visual Studio 或 .NET SDK）：

```powershell
cd WifiKeeper
powershell -ExecutionPolicy Bypass -File build.ps1
```

脚本依次查找 `$env:ZIG`、`tools\zig\zig.exe`、`D:\tmp\zig\zig-x86_64-windows-0.14.1\zig.exe`、PATH 中的 `zig.exe`，编译 C 模块和图标资源为 `x86_64-windows-gnu` 并输出到 `dist\`，只复制清单文件。

## 许可证

[Apache License 2.0](LICENSE)
