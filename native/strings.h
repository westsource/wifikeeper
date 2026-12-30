#ifndef WIFI_KEEPER_STRINGS_H
#define WIFI_KEEPER_STRINGS_H

/* Single source of truth: ID, Simplified Chinese, English. */
#define WK_STRINGS(X) \
    X(S_TIP_ONLINE, L"WifiKeeper - 已连接", L"WifiKeeper - Connected") \
    X(S_TIP_RECONNECTING, L"WifiKeeper - 正在重连...", L"WifiKeeper - Reconnecting...") \
    X(S_TIP_OFFLINE, L"WifiKeeper - 离线（自动重试中）", L"WifiKeeper - Offline (retrying)") \
    X(S_TIP_UNCONFIGURED, L"WifiKeeper - 尚未配置", L"WifiKeeper - Not configured") \
    X(S_STATE_ONLINE, L"已连接", L"Connected") \
    X(S_STATE_CHECKING, L"正在检测...", L"Checking...") \
    X(S_STATE_UNCONFIGURED, L"尚未配置", L"Not configured") \
    X(S_STATE_OFFLINE_WAIT, L"离线，稍后自动重试", L"Offline, will retry automatically") \
    X(S_STATE_RECONNECTING_FMT, L"正在重连 %s...", L"Reconnecting to %s...") \
    X(S_STATE_RECONNECT_FAILED, L"重连失败（详见日志）", L"Reconnect failed (see log)") \
    X(S_STATE_RECONNECT_FAILED_RETRY, L"重连失败（将自动重试）", L"Reconnect failed (will retry)") \
    X(S_STATE_NO_SIGNAL_RETRY, L"未检测到热点信号（将自动重试）", L"Hotspot not in range (will retry)") \
    X(S_BALLOON_FAIL_TITLE, L"自动重连失败", L"Automatic reconnect failed") \
    X(S_BALLOON_FAIL_TEXT, L"请检查用户名和密码是否正确，或右键托盘图标查看日志。", L"Check your username and password, or right-click the tray icon to view the log.") \
    X(S_BALLOON_RECOVERED_TITLE, L"网络已恢复", L"Network restored") \
    X(S_BALLOON_RECOVERED_FMT, L"已自动连接并登录 %s", L"Automatically connected and signed in to %s") \
    X(S_BALLOON_LOG_FAIL_TITLE, L"无法打开日志", L"Cannot open log") \
    X(S_BALLOON_LOG_FAIL_TEXT, L"请手动打开日志文件，或右键查看日志路径。", L"Open the log file manually; right-click the tray icon to find its path.") \
    X(S_BALLOON_STARTUP_FAIL_TITLE, L"修改开机启动失败", L"Failed to change startup setting") \
    X(S_BALLOON_SETTINGS_FAIL_TITLE, L"无法打开设置", L"Cannot open settings") \
    X(S_MENU_STATUS_FMT, L"状态：%s（%s）", L"Status: %s (%s)") \
    X(S_MENU_STATUS_PLAIN_FMT, L"状态：%s", L"Status: %s") \
    X(S_MENU_CHECK, L"立即检测并重连", L"Check and reconnect now") \
    X(S_MENU_SETTINGS, L"设置...", L"Settings...") \
    X(S_MENU_VIEW_LOG, L"查看日志", L"View log") \
    X(S_MENU_STARTUP, L"开机自动启动", L"Start with Windows") \
    X(S_MENU_EXIT, L"退出", L"Exit") \
    X(S_SETTINGS_TITLE, L"WifiKeeper 设置", L"WifiKeeper Settings") \
    X(S_LBL_NETWORK, L"无线网络:", L"Wi-Fi network:") \
    X(S_BTN_REFRESH, L"刷新", L"Refresh") \
    X(S_BTN_SCANNING, L"扫描中", L"Scanning...") \
    X(S_HINT_NETWORK, L"从列表选择，也可直接输入隐藏网络名称", L"Choose from the list or type a hidden network name") \
    X(S_LBL_USERNAME, L"用户名:", L"Username:") \
    X(S_HINT_USERNAME, L"支持 DOMAIN\\user 或 user@domain", L"Use DOMAIN\\user or user@domain") \
    X(S_LBL_PASSWORD, L"密码:", L"Password:") \
    X(S_LBL_INTERVAL, L"检查间隔:", L"Check interval:") \
    X(S_UNIT_INTERVAL, L"秒（建议 30 秒）", L"seconds (30 recommended)") \
    X(S_LBL_LANGUAGE, L"界面语言:", L"Language:") \
    X(S_HINT_LANGUAGE, L"保存后生效", L"Applied after saving") \
    X(S_LANG_AUTO, L"跟随系统", L"Auto (system)") \
    X(S_LANG_ZH, L"简体中文", L"简体中文") \
    X(S_LANG_EN, L"English", L"English") \
    X(S_CHK_STARTUP, L"开机自动启动（当前用户）", L"Start with Windows (current user)") \
    X(S_NOTE_SETTINGS, L"密码使用 Windows DPAPI 加密后仅保存在当前用户目录。\r\n所选网络需已有 Windows WLAN 配置文件：请先在系统里手动连接成功一次，以保留服务器证书校验设置。", L"Password is encrypted with Windows DPAPI for the current user only.\r\nThe selected network must already have a Windows WLAN profile: connect once manually first to preserve server certificate validation.") \
    X(S_BTN_SAVE, L"保存并应用", L"Save && apply") \
    X(S_BTN_CANCEL, L"取消", L"Cancel") \
    X(S_MSG_SELECT_NETWORK, L"请选择或输入无线网络名称。", L"Select or enter a Wi-Fi network name.") \
    X(S_MSG_NETWORK_TOO_LONG, L"无线网络名称不能超过 32 字节。", L"The network name must not exceed 32 bytes.") \
    X(S_MSG_ENTER_USERNAME, L"请输入用户名。", L"Enter a username.") \
    X(S_MSG_ENTER_PASSWORD, L"请输入密码。", L"Enter a password.") \
    X(S_MSG_INTERVAL_INVALID, L"检查间隔必须是 5 到 3600 之间的整数秒。", L"The check interval must be an integer from 5 to 3600 seconds.") \
    X(S_MSG_REFRESH_FAILED_TITLE, L"刷新网络列表失败", L"Failed to refresh networks") \
    X(S_MSG_ALREADY_RUNNING, L"WifiKeeper 已在系统托盘中运行。\r\n右键托盘图标可打开设置。", L"WifiKeeper is already running in the system tray.\r\nRight-click the tray icon to open settings.") \
    X(S_NET_DISPLAY_FMT, L"%s  —  信号 %d%%  ·  %s  ·  %s", L"%s  —  Signal %d%%  ·  %s  ·  %s") \
    X(S_NET_NOT_VISIBLE_FMT, L"%s  —  已保存（当前未扫描到）", L"%s  —  Saved (not currently visible)") \
    X(S_NET_CONFIGURED_FMT, L"%s  -  当前已配置", L"%s  -  Currently configured") \
    X(S_NET_SAVED, L"已保存", L"Saved") \
    X(S_NET_NOT_SAVED, L"未保存", L"Not saved") \
    X(S_AUTH_OPEN, L"开放", L"Open") \
    X(S_AUTH_WPA2_ENT, L"WPA2-企业", L"WPA2-Enterprise") \
    X(S_AUTH_WPA3_ENT, L"WPA3-企业", L"WPA3-Enterprise") \
    X(S_AUTH_WPA, L"WPA", L"WPA") \
    X(S_AUTH_WPA_PERSONAL, L"WPA-个人", L"WPA-Personal") \
    X(S_AUTH_WPA2_PERSONAL, L"WPA2-个人", L"WPA2-Personal") \
    X(S_AUTH_WPA3_PERSONAL, L"WPA3-个人", L"WPA3-Personal") \
    X(S_AUTH_OWE, L"OWE", L"OWE") \
    X(S_AUTH_ENCRYPTED, L"加密", L"Secured") \
    X(S_WLAN_ERR_PROFILE_NOT_FOUND, L"找不到 WLAN 配置文件 (1168)", L"WLAN profile not found (1168)") \
    X(S_WLAN_ERR_ACCESS_DENIED, L"访问被拒绝 (5)", L"Access denied (5)") \
    X(S_WLAN_ERR_NOT_SUPPORTED, L"系统不支持该操作 (50)", L"Operation not supported (50)") \
    X(S_WLAN_ERR_OPEN_SERVICE_FMT, L"无法打开 WLAN 服务: %s", L"Cannot open WLAN service: %s") \
    X(S_WLAN_ERR_ENUM_FAILED_FMT, L"枚举无线网卡失败: %s", L"Failed to enumerate wireless adapters: %s") \
    X(S_WLAN_ERR_NO_ADAPTER, L"未找到无线网卡", L"No wireless adapter found") \
    X(S_WLAN_ERR_PROFILE_MISSING_FMT, L"找不到 WLAN 配置文件“%s”，请先在 Windows 中手动连接一次该网络", L"WLAN profile \"%s\" not found. Connect to this network manually in Windows once first.") \
    X(S_WLAN_ERR_READ_PROFILE_FMT, L"读取 WLAN 配置文件失败: %s", L"Failed to read WLAN profile: %s") \
    X(S_WLAN_ERR_SET_CREDS_FMT, L"写入 802.1X 凭据失败: %s。请确认该网络使用 PEAP-MSCHAPv2，且用户名、密码正确。", L"Failed to store 802.1X credentials: %s. Make sure the network uses PEAP-MSCHAPv2 and the username/password are correct.") \
    X(S_WLAN_ERR_CONNECT_FMT, L"发起 WLAN 连接失败: %s", L"Failed to start WLAN connection: %s") \
    X(S_WLAN_ERR_NO_SIGNAL_FMT, L"未检测到热点“%s”的信号，跳过本次连接", L"Hotspot \"%s\" not in range; skipping connection attempt") \
    X(S_CONFIG_ERR_DECRYPT, L"无法解密已保存的密码，需要重新输入", L"Cannot decrypt the saved password; please enter it again") \
    X(S_ERR_OUT_OF_MEMORY, L"内存不足", L"Out of memory") \
    X(S_ERR_PASSWORD_ENCODE, L"密码编码失败", L"Failed to encode password") \
    X(S_ERR_PASSWORD_PROTECT_ENCODE, L"密码加密结果编码失败", L"Failed to encode encrypted password") \
    X(S_ERR_BUILD_CONFIG, L"生成配置文件失败", L"Failed to build configuration file") \
    X(S_LOG_ICON_LOAD_FAIL_FMT, L"加载托盘图标资源失败: ID=%lu，错误码 %lu", L"Failed to load tray icon resource: ID %lu, error %lu") \
    X(S_LOG_CONFIG_APPLIED_FMT, L"配置已应用：SSID=%s，检查间隔=%d秒", L"Configuration applied: SSID=%s, interval=%d seconds") \
    X(S_LOG_CONFIG_INCOMPLETE, L"配置不完整或尚未配置", L"Configuration incomplete or not set") \
    X(S_LOG_NETWORK_RESTORED, L"网络检测恢复正常", L"Network connectivity restored") \
    X(S_LOG_OFFLINE_FMT, L"检测到网络不可用，尝试重连 %s", L"Network unavailable; attempting to reconnect to %s") \
    X(S_LOG_RECONNECT_START_FAIL_FMT, L"自动重连未能发起: %s", L"Could not start automatic reconnect: %s") \
    X(S_LOG_RECONNECT_SUCCESS, L"自动重连成功，网络已恢复", L"Automatic reconnect succeeded; network restored") \
    X(S_LOG_RECONNECT_NOT_AVAILABLE, L"已发起连接，但 12 秒内网络仍不可用，将按退避策略重试", L"Connection initiated but network still unavailable after 12 seconds; retrying with backoff") \
    X(S_LOG_RECONNECT_NO_SIGNAL_FMT, L"未检测到热点 %s 的信号，跳过本次自动重连，将按退避策略重试", L"Hotspot %s not in range; skipping this reconnect attempt and retrying with backoff") \
    X(S_LOG_LOG_CREATED, L"日志已创建", L"Log created") \
    X(S_LOG_STARTUP_TOGGLE_FAIL_FMT, L"修改开机启动失败: %s", L"Failed to change startup setting: %s") \
    X(S_LOG_STARTUP_ENABLED, L"开机自动启动已开启", L"Start with Windows enabled") \
    X(S_LOG_STARTUP_DISABLED, L"开机自动启动已关闭", L"Start with Windows disabled") \
    X(S_LOG_SETTINGS_LAUNCH_FAIL_FMT, L"启动设置窗口失败，错误码 %lu", L"Failed to launch settings window, error %lu") \
    X(S_LOG_SAVE_SETTINGS_FAIL_FMT, L"保存设置失败: %s", L"Failed to save settings: %s") \
    X(S_LOG_SAVE_STARTUP_FAIL_FMT, L"保存开机启动设置失败: %s", L"Failed to save startup setting: %s") \
    X(S_LOG_SETTINGS_SAVED_FMT, L"设置已保存：SSID=%s，检查间隔=%d秒，开机启动=%s", L"Settings saved: SSID=%s, interval=%d seconds, start with Windows=%s") \
    X(S_LOG_YES, L"是", L"Yes") \
    X(S_LOG_NO, L"否", L"No") \
    X(S_LOG_USER_EXIT, L"用户退出 WifiKeeper", L"User exited WifiKeeper") \
    X(S_LOG_UPDATE_STARTUP_PATH_FAIL_FMT, L"更新开机启动路径失败: %s", L"Failed to update startup path: %s") \
    X(S_LOG_CREATE_TRAY_FAIL_FMT, L"创建托盘窗口或事件失败，错误码 %lu", L"Failed to create tray window or events, error %lu") \
    X(S_LOG_START_CONFIGURED_FMT, L"WifiKeeper 启动：SSID=%s，检查间隔=%d秒", L"WifiKeeper started: SSID=%s, interval=%d seconds") \
    X(S_LOG_START_INCOMPLETE, L"WifiKeeper 启动：配置不完整，等待用户设置", L"WifiKeeper started: configuration incomplete, waiting for setup") \
    X(S_LOG_START_UNCONFIGURED, L"WifiKeeper 启动：尚未配置，等待用户设置", L"WifiKeeper started: not configured, waiting for setup") \
    X(S_LOG_ADD_TRAY_ICON_FAIL_FMT, L"添加托盘图标失败，错误码 %lu", L"Failed to add tray icon, error %lu") \
    X(S_LOG_CREATE_WORKER_FAIL_FMT, L"创建后台线程失败，错误码 %lu", L"Failed to create worker thread, error %lu")

typedef enum WkStrId {
#define WK_STR_ENUM(id, zh, en) id,
    WK_STRINGS(WK_STR_ENUM)
#undef WK_STR_ENUM
    WK_S_COUNT
} WkStrId;

void WkSetLanguage(const WCHAR *setting);
const WCHAR *WkStr(WkStrId id);
const WCHAR *WkLanguageSettingFromIndex(int index);
int WkLanguageIndexFromSetting(const WCHAR *setting);

#endif
