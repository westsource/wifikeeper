#ifndef WIFI_KEEPER_H
#define WIFI_KEEPER_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commctrl.h>
#include <imm.h>
#include <wlanapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include "strings.h"

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef WLAN_SET_EAPHOST_DATA_ALL_USERS
#define WLAN_SET_EAPHOST_DATA_ALL_USERS 0x00000001
#endif

#define WK_APP_NAME          L"WifiKeeper"
#define WK_TRAY_CLASS        L"WifiKeeperTrayWindow"
#define WK_SETTINGS_CLASS    L"WifiKeeperSettingsWindow"
#define WK_MUTEX_NAME        L"Local\\WifiKeeper.SingleInstance"
#define WK_WAKE_EVENT_NAME   L"Local\\WifiKeeper.Wake"
#define WK_CONFIG_EVENT_NAME L"Local\\WifiKeeper.ConfigChanged"

#define WK_MAX_SSID          65
#define WK_MAX_CRED          513
#define WK_MAX_LANG          16
#define WK_MIN_INTERVAL      5
#define WK_MAX_INTERVAL      3600
#define WK_MAX_NETWORKS      96
#define WK_ARRAY_LEN(a)      (sizeof(a) / sizeof((a)[0]))

#define WK_WM_TRAY           (WM_APP + 1)
#define WK_WM_STATUS         (WM_APP + 2)
#define WK_WM_BALLOON        (WM_APP + 3)
#define WK_WM_OPEN_SETTINGS  (WM_APP + 4)
#define WK_WM_SETTINGS_EXITED (WM_APP + 5)

typedef enum WkState {
    WK_STATE_UNCONFIGURED = 0,
    WK_STATE_ONLINE,
    WK_STATE_RECONNECTING,
    WK_STATE_OFFLINE
} WkState;

typedef enum WkReconnectResult {
    WK_RECONNECT_STARTED = 0,
    WK_RECONNECT_FAILED,
    WK_RECONNECT_NO_SIGNAL
} WkReconnectResult;

typedef struct WkConfig {
    WCHAR ssid[WK_MAX_SSID];
    WCHAR username[WK_MAX_CRED];
    WCHAR password[WK_MAX_CRED];
    int interval;
    WCHAR language[WK_MAX_LANG];
} WkConfig;

typedef struct WkNetwork {
    WCHAR ssid[WK_MAX_SSID];
    int signal;
    BOOL saved;
    BOOL security;
    int auth;
    WCHAR display[192];
} WkNetwork;

/* util / config / logging */
void WkPathsInit(HINSTANCE instance);
const WCHAR *WkExePath(void);
const WCHAR *WkExeDir(void);
const WCHAR *WkConfigPath(void);
const WCHAR *WkLogPath(void);
void WkCopyW(WCHAR *dst, size_t cap, const WCHAR *src);
void WkCatW(WCHAR *dst, size_t cap, const WCHAR *src);
void WkPrintf(WCHAR *dst, size_t cap, const WCHAR *fmt, ...);
void WkTrimW(WCHAR *str);
BOOL WkWideToUtf8(const WCHAR *src, char *dst, int cap);
BOOL WkUtf8ToWide(const char *src, int srcBytes, WCHAR *dst, int cap);
void WkFormatWin32Error(DWORD code, WCHAR *out, size_t cap);

void WkLogInit(void);
void WkLog(const WCHAR *level, const WCHAR *fmt, ...);

BOOL WkConfigLoad(WkConfig *cfg);
BOOL WkConfigSave(const WkConfig *cfg, WCHAR *err, size_t errCap);
BOOL WkConfigIsComplete(const WkConfig *cfg);

BOOL WkStartupIsEnabled(void);
BOOL WkStartupSet(BOOL enable, WCHAR *err, size_t errCap);

/* connectivity */
BOOL NetCheckIsOnline(void);
BOOL NetCheckQuick(void);

/* WLAN */
WkReconnectResult WlanTryReconnect(const WkConfig *cfg, WCHAR *err, size_t errCap);
BOOL WlanTrySetCredentials(const WkConfig *cfg, WCHAR *err, size_t errCap);
int WlanGetNetworks(WkNetwork *out, int maxCount, BOOL scan, WCHAR *err, size_t errCap);
const WCHAR *WlanAuthText(BOOL security, int auth);

#endif
