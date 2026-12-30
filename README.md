# WifiKeeper

**English** | [简体中文](README.zh-CN.md)

A tiny native Win32 tray utility for Windows that watches network connectivity and automatically reconnects to a Wi-Fi network using saved 802.1X (PEAP-MSCHAPv2) credentials.

Built for WPA2/WPA3-Enterprise networks (for example `BCHD`) where Windows does not save the 802.1X username/password, so a dropped connection otherwise waits for manual credentials.

No .NET, Python, Electron, or installer. The executable is about **181 KB**.

## Features

- Runs quietly in the Windows system tray; no main window.
- Checks connectivity on a configurable interval (5–3600 seconds, default 30).
- Automatically reconnects and re-authenticates when the network is lost.
- Stores the password encrypted with Windows DPAPI (current user).
- Network picker with scan/refresh, signal, security type, and saved state; hidden SSIDs can be typed manually.
- Tray menu: check/reconnect now, settings, view log, start with Windows, exit.
- Four tray icon states: connected, reconnecting, offline/retrying, not configured.
- Internationalization: **English** and **Simplified Chinese**, with an Auto option that follows the Windows UI language.
- Single small executable with a companion manifest; all icons are embedded as Win32 resources.

## Memory and CPU

Measured on Windows 11 x64 with a real configuration and the tray running in the background:

| State | Working set | Private bytes | Private working set (Task Manager "Memory") | CPU |
|---|---:|---:|---:|---:|
| Tray idle (configured, online) | ~16.2 MB | ~2.9 MB | ~2.2 MB | ~0.06 s cumulative |
| After opening/closing the tray menu | ~16.3 MB | ~2.9 MB | ~2.2 MB | unchanged |
| Settings window open (separate process) | tray ~16.3 MB / ~2.9 MB; settings ~14 MB / ~2.2 MB | | | settings process exits on close |
| After closing settings | ~16.3 MB | ~2.9 MB | ~2.2 MB | unchanged |

- Most of the working set is shared system DLL pages (`user32`, `shell32`, `winhttp`, `wlanapi`, etc.); private memory is under 3 MB.
- The tray process does not load WinForms, GDI+, or the .NET runtime.
- The settings window runs in a short-lived child process (`--settings`) and exits after Save or Cancel, so the tray footprint does not grow.
- The tray process calls `ImmDisableIME` so opening the tray menu does not pull input-method DLLs into the process (which otherwise adds ~15 MB). The settings child keeps IME enabled so Chinese SSIDs can be typed.
- Connectivity probing uses one background thread blocked on Win32 events; there is no polling loop or UI refresh timer.

## How it works

1. Every N seconds, a WinHTTP no-proxy GET probes three `generate_204` endpoints. Any HTTP `204` means online:
   - `http://connect.rom.miui.com/generate_204`
   - `http://connectivitycheck.platform.hicloud.com/generate_204`
   - `http://wifi.vivo.com.cn/generate_204`
2. When offline, the worker:
   - checks that the target network has signal in a fresh scan (or is already associated); if a regular hotspot is out of range it skips this connection attempt, shows "Hotspot not in range", and retries with backoff later (a manually configured hidden network skips this check and connects directly);
   - builds the EAP user credential XML for PEAP-MSCHAPv2;
   - writes it to the existing Windows WLAN profile with `WlanSetProfileEapXmlUserData` (tries machine-wide first, then current-user scope);
   - calls `WlanDisconnect` + `WlanConnect` to trigger a fresh 802.1X authentication;
   - waits up to 12 seconds for connectivity to return.
3. On failure it retries with exponential backoff: 30s → 60s → 120s → 180s. A successful check or **Check and reconnect now** resets the backoff.
4. The existing WLAN profile (including server certificate validation settings) is reused and never overwritten.

## Internationalization

Languages:

- **Auto (system)** — Simplified Chinese on Chinese Windows, English otherwise.
- **简体中文**
- **English**

Change the language in **Settings → Language** and click **Save & apply**. The setting is saved immediately, the settings window closes, and the tray reloads its strings (menu, tooltips, balloons) and logs the change. The next time Settings opens it uses the new language.

The choice is stored in `config.xml`:

```xml
<Language>auto</Language> <!-- auto | zh-CN | en-US -->
```

Existing configurations without `<Language>` default to `auto`, and passwords do not need to be re-entered. Localized text covers the tray menu/tooltips, status details, balloons, settings dialog, network/security labels, validation and error dialogs, and log messages. All translations live in one X-macro table (`native/strings.h`).

## Usage

Run the executable:

```text
dist\WifiKeeper.exe
```

Keep these files together when moving the app:

```text
WifiKeeper.exe
WifiKeeper.exe.manifest
```

On first run (or when no complete configuration exists) the settings window opens:

1. **Wi-Fi network** — choose from the list or type a hidden SSID. **Refresh** rescans nearby networks. Before first use, connect to the network manually in Windows once so its WLAN profile and certificate settings exist.
2. **Username** — `DOMAIN\user` or `user@domain`.
3. **Password** — encrypted with Windows DPAPI and stored only for the current user.
4. **Check interval** — 5 to 3600 seconds (default 30).
5. **Language** — Auto, 简体中文, or English (applied after saving).
6. **Start with Windows** — optional per-user `HKCU\...\Run` entry.

Tray context menu:

- **Check and reconnect now** — bypass backoff and run a check immediately.
- **Settings...** — opens the settings window (also double-click the tray icon or run the exe again).
- **View log** — opens the log in Notepad.
- **Start with Windows** — toggles auto-start and updates the executable path on launch.
- **Exit**

Tray icon colors: green = connected, amber = reconnecting, red = offline/retrying, gray = not configured.

## Files

```text
%LOCALAPPDATA%\WifiKeeper\config.xml       configuration (DPAPI-encrypted password)
%LOCALAPPDATA%\WifiKeeper\wifi_keeper.log  log (>512 KB rotates one .old copy)
```

The log never contains the password or the EAP XML.

## Requirements and limitations

- Windows 10/11 x64.
- The target network must already have a Windows WLAN profile and use WPA2/WPA3-Enterprise with **PEAP-MSCHAPv2**. The app does not create or modify WLAN profiles.
- If a server certificate requires interactive confirmation, Windows can still block unattended authentication. Networks whose profile already trusts the server root certificate work without prompts.
- Automatic start runs after the user logs in. The app keeps running while the session is locked; after sign-out or reboot it starts again at the next sign-in.
- Exiting waits for an in-flight WinHTTP/WLAN probe to finish (usually milliseconds, at worst a few seconds).

Troubleshooting:

- **WLAN profile not found** — connect to the network manually in Windows once, then retry.
- **Failed to store 802.1X credentials** — check the username/password and confirm the network uses PEAP-MSCHAPv2.
- Use **View log** for timestamped state transitions and errors.

## Source and build

```text
native/wk.h                      shared definitions
native/strings.h                 EN/ZH string table (X-macro)
native/strings.c                 language selection and lookup
native/config.c                  paths, log, XML config, DPAPI, startup
native/wlan.c                    WLAN API, PEAP credentials, network list
native/netcheck.c                WinHTTP 204 probe
native/main.c                    tray window, worker thread, settings window
native/resource.h                Win32 resource IDs
native/resources.rc              embedded icon resources
native/WifiKeeper.exe.manifest   visual styles + DPI awareness
assets/icons/*.ico               icon sources compiled into the executable
build.ps1                        build script
```

Build with Zig 0.14.1 (no Visual Studio or .NET SDK required):

```powershell
cd WifiKeeper
powershell -ExecutionPolicy Bypass -File build.ps1
```

The script looks for `$env:ZIG`, `tools\zig\zig.exe`, `D:\tmp\zig\zig-x86_64-windows-0.14.1\zig.exe`, and `zig.exe` on `PATH`, compiles the C modules and icon resources for `x86_64-windows-gnu`, and copies the manifest into `dist\`.

## License

[Apache License 2.0](LICENSE)
