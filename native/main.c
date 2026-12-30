#include "wk.h"
#include "resource.h"

#define WK_TRAY_ICON_ID 1

#define IDM_CHECK    1
#define IDM_SETTINGS 2
#define IDM_LOG      3
#define IDM_STARTUP  4
#define IDM_EXIT     5

#define IDC_NETWORK        1001
#define IDC_REFRESH        1002
#define IDC_USERNAME       1003
#define IDC_PASSWORD       1004
#define IDC_INTERVAL       1005
#define IDC_STARTUP        1006
#define IDC_SAVE           1007
#define IDC_CANCEL         1008
#define IDC_LANGUAGE       1009
#define IDC_HINT_NETWORK   1101
#define IDC_HINT_USERNAME  1102
#define IDC_NOTE           1103
#define IDC_HINT_LANGUAGE  1104

static HINSTANCE g_instance;
static HWND g_hwnd;
static HWND g_settingsHwnd;
static UINT g_taskbarCreatedMsg;
static BOOL g_trayAdded;
static HICON g_iconOnline;
static HICON g_iconReconnecting;
static HICON g_iconOffline;
static HICON g_iconUnconfigured;
static HICON g_iconFallback;
static HICON g_iconWindowBig;
static HICON g_lastIcon;
static WCHAR g_lastTip[128];
static UINT g_retryTimerActive;

static HANDLE g_workerThread;
static HANDLE g_wakeEvent;
static HANDLE g_configEvent;
static volatile LONG g_exitFlag;
static volatile LONG g_manualRequest;

static CRITICAL_SECTION g_stateLock;
static WkState g_state = WK_STATE_UNCONFIGURED;
static WCHAR g_stateDetail[160];
static WCHAR g_lastCheckTime[16];
static WCHAR g_balloonTitle[64];
static WCHAR g_balloonText[256];
static UINT g_balloonFlags = NIIF_INFO;

static CRITICAL_SECTION g_configLock;
static WkConfig g_config;

static BOOL g_settingsOpen;
static BOOL g_fontsOwned;
static HFONT g_fontNormal;
static HFONT g_fontHint;
static int g_dpi = 96;

static HWND g_ctlNetwork;
static HWND g_ctlRefresh;
static HWND g_ctlUsername;
static HWND g_ctlPassword;
static HWND g_ctlInterval;
static HWND g_ctlLanguage;
static HWND g_ctlStartup;
static HWND g_ctlSave;
static HWND g_ctlCancel;
static WkNetwork g_comboNetworks[WK_MAX_NETWORKS + 1];
static int g_comboCount;

static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static void LaunchSettings(void);
static void ShowSettingsWindow(void);
static int RunSettingsMode(HINSTANCE instance);

static int DpiScale(int value)
{
    return MulDiv(value, g_dpi, 96);
}

static void ConfigSnapshot(WkConfig *cfg)
{
    EnterCriticalSection(&g_configLock);
    *cfg = g_config;
    LeaveCriticalSection(&g_configLock);
}

static void TraySetState(WkState state, const WCHAR *detail)
{
    EnterCriticalSection(&g_stateLock);
    g_state = state;
    WkCopyW(g_stateDetail, WK_ARRAY_LEN(g_stateDetail), detail == NULL ? L"" : detail);
    LeaveCriticalSection(&g_stateLock);
    if (!InterlockedCompareExchange(&g_exitFlag, 0, 0) && g_hwnd != NULL)
    {
        PostMessageW(g_hwnd, WK_WM_STATUS, 0, 0);
    }
}

static void SetLastCheckTime(void)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    WCHAR text[16];
    WkPrintf(text, WK_ARRAY_LEN(text), L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    EnterCriticalSection(&g_stateLock);
    WkCopyW(g_lastCheckTime, WK_ARRAY_LEN(g_lastCheckTime), text);
    LeaveCriticalSection(&g_stateLock);
}

static void RequestBalloon(const WCHAR *title, const WCHAR *text, UINT flags)
{
    EnterCriticalSection(&g_stateLock);
    WkCopyW(g_balloonTitle, WK_ARRAY_LEN(g_balloonTitle), title == NULL ? L"" : title);
    WkCopyW(g_balloonText, WK_ARRAY_LEN(g_balloonText), text == NULL ? L"" : text);
    g_balloonFlags = flags;
    LeaveCriticalSection(&g_stateLock);
    if (!InterlockedCompareExchange(&g_exitFlag, 0, 0) && g_hwnd != NULL)
    {
        PostMessageW(g_hwnd, WK_WM_BALLOON, 0, 0);
    }
}

static const WCHAR *StateTip(WkState state)
{
    switch (state)
    {
        case WK_STATE_ONLINE: return WkStr(S_TIP_ONLINE);
        case WK_STATE_RECONNECTING: return WkStr(S_TIP_RECONNECTING);
        case WK_STATE_OFFLINE: return WkStr(S_TIP_OFFLINE);
        default: return WkStr(S_TIP_UNCONFIGURED);
    }
}

static HICON StateIcon(WkState state)
{
    switch (state)
    {
        case WK_STATE_ONLINE: return g_iconOnline;
        case WK_STATE_RECONNECTING: return g_iconReconnecting;
        case WK_STATE_OFFLINE: return g_iconOffline;
        default: return g_iconUnconfigured;
    }
}

static HICON LoadIconResource(int resourceId, BOOL small)
{
    int cx = GetSystemMetrics(small ? SM_CXSMICON : SM_CXICON);
    int cy = GetSystemMetrics(small ? SM_CYSMICON : SM_CYICON);
    HICON icon = (HICON)LoadImageW(
        g_instance,
        MAKEINTRESOURCEW(resourceId),
        IMAGE_ICON,
        cx,
        cy,
        0);
    if (icon == NULL)
    {
        WkLog(
            L"WARN",
            WkStr(S_LOG_ICON_LOAD_FAIL_FMT),
            (unsigned long)resourceId,
            (unsigned long)GetLastError());
        return g_iconFallback;
    }
    return icon;
}

static void BuildNid(NOTIFYICONDATAW *nid)
{
    ZeroMemory(nid, sizeof(*nid));
    nid->cbSize = sizeof(*nid);
    nid->hWnd = g_hwnd;
    nid->uID = WK_TRAY_ICON_ID;
}

static BOOL AddTrayIcon(void)
{
    WkState state;
    EnterCriticalSection(&g_stateLock);
    state = g_state;
    LeaveCriticalSection(&g_stateLock);

    HICON icon = StateIcon(state);
    const WCHAR *tip = StateTip(state);
    NOTIFYICONDATAW nid;
    BuildNid(&nid);
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WK_WM_TRAY;
    nid.hIcon = icon;
    WkCopyW(nid.szTip, WK_ARRAY_LEN(nid.szTip), tip);
    if (!Shell_NotifyIconW(NIM_ADD, &nid))
    {
        return FALSE;
    }
    g_trayAdded = TRUE;
    g_lastIcon = icon;
    WkCopyW(g_lastTip, WK_ARRAY_LEN(g_lastTip), tip);
    if (g_retryTimerActive)
    {
        KillTimer(g_hwnd, 1);
        g_retryTimerActive = 0;
    }
    return TRUE;
}

static void RemoveTrayIcon(void)
{
    if (g_trayAdded)
    {
        NOTIFYICONDATAW nid;
        BuildNid(&nid);
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_trayAdded = FALSE;
    }
}

static void UpdateTrayFromState(void)
{
    if (!g_trayAdded || g_hwnd == NULL) return;
    WkState state;
    EnterCriticalSection(&g_stateLock);
    state = g_state;
    LeaveCriticalSection(&g_stateLock);
    HICON icon = StateIcon(state);
    const WCHAR *tip = StateTip(state);
    if (icon == g_lastIcon && wcscmp(tip, g_lastTip) == 0)
    {
        return;
    }
    NOTIFYICONDATAW nid;
    BuildNid(&nid);
    nid.uFlags = NIF_ICON | NIF_TIP;
    nid.hIcon = icon;
    WkCopyW(nid.szTip, WK_ARRAY_LEN(nid.szTip), tip);
    if (Shell_NotifyIconW(NIM_MODIFY, &nid))
    {
        g_lastIcon = icon;
        WkCopyW(g_lastTip, WK_ARRAY_LEN(g_lastTip), tip);
    }
}

static void ShowPendingBalloon(void)
{
    WCHAR title[64];
    WCHAR text[256];
    UINT flags;
    EnterCriticalSection(&g_stateLock);
    WkCopyW(title, WK_ARRAY_LEN(title), g_balloonTitle);
    WkCopyW(text, WK_ARRAY_LEN(text), g_balloonText);
    flags = g_balloonFlags;
    g_balloonTitle[0] = 0;
    g_balloonText[0] = 0;
    LeaveCriticalSection(&g_stateLock);

    if (text[0] == 0) return;
    NOTIFYICONDATAW nid;
    BuildNid(&nid);
    nid.uFlags = NIF_INFO;
    WkCopyW(nid.szInfoTitle, WK_ARRAY_LEN(nid.szInfoTitle), title);
    WkCopyW(nid.szInfo, WK_ARRAY_LEN(nid.szInfo), text);
    nid.dwInfoFlags = flags;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

static void WorkerSetOffline(const WCHAR *detail)
{
    TraySetState(WK_STATE_OFFLINE, detail);
}

static void WorkerReloadConfig(BOOL *connectionLost, BOOL *failureNotified)
{
    WkConfig loaded;
    ZeroMemory(&loaded, sizeof(loaded));
    WkConfigLoad(&loaded);
    EnterCriticalSection(&g_configLock);
    g_config = loaded;
    LeaveCriticalSection(&g_configLock);
    *connectionLost = FALSE;
    *failureNotified = FALSE;
    if (WkConfigIsComplete(&loaded))
    {
        WkLog(
            L"INFO",
            WkStr(S_LOG_CONFIG_APPLIED_FMT),
            loaded.ssid,
            loaded.interval);
        TraySetState(WK_STATE_RECONNECTING, WkStr(S_STATE_CHECKING));
    }
    else
    {
        WkLog(L"INFO", WkStr(S_LOG_CONFIG_INCOMPLETE));
        TraySetState(WK_STATE_UNCONFIGURED, WkStr(S_STATE_UNCONFIGURED));
    }
    SecureZeroMemory(&loaded, sizeof(loaded));
}

static DWORD WINAPI WorkerProc(LPVOID param)
{
    (void)param;
    int backoff = 30;
    ULONGLONG nextReconnectTick = 0;
    BOOL connectionLost = FALSE;
    BOOL failureNotified = FALSE;
    BOOL pendingReload = FALSE;
    BOOL forceManual = FALSE;
    HANDLE waits[2];
    waits[0] = g_wakeEvent;
    waits[1] = g_configEvent;

    for (;;)
    {
        if (InterlockedCompareExchange(&g_exitFlag, 0, 0))
        {
            break;
        }
        if (pendingReload)
        {
            pendingReload = FALSE;
            WorkerReloadConfig(&connectionLost, &failureNotified);
            backoff = 30;
            nextReconnectTick = 0;
            forceManual = TRUE;
        }

        WkConfig cfg;
        ConfigSnapshot(&cfg);
        if (!WkConfigIsComplete(&cfg))
        {
            TraySetState(WK_STATE_UNCONFIGURED, WkStr(S_STATE_UNCONFIGURED));
            DWORD w = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (w == WAIT_OBJECT_0 + 1)
            {
                pendingReload = TRUE;
            }
            else if (w == WAIT_OBJECT_0 &&
                     WaitForSingleObject(g_configEvent, 0) == WAIT_OBJECT_0)
            {
                pendingReload = TRUE;
            }
            continue;
        }

        BOOL manual = forceManual || (InterlockedExchange(&g_manualRequest, 0) != 0);
        forceManual = FALSE;
        SetLastCheckTime();
        BOOL online = NetCheckIsOnline();
        if (online)
        {
            BOOL wasLost = connectionLost;
            connectionLost = FALSE;
            backoff = 30;
            nextReconnectTick = 0;
            failureNotified = FALSE;
            TraySetState(WK_STATE_ONLINE, WkStr(S_STATE_ONLINE));
            if (wasLost)
            {
                WkLog(L"INFO", WkStr(S_LOG_NETWORK_RESTORED));
            }
        }
        else
        {
            connectionLost = TRUE;
            ULONGLONG now = GetTickCount64();
            if (!manual && nextReconnectTick != 0 && now < nextReconnectTick)
            {
                WorkerSetOffline(WkStr(S_STATE_OFFLINE_WAIT));
            }
            else
            {
                WCHAR detail[160];
                WkPrintf(detail, WK_ARRAY_LEN(detail), WkStr(S_STATE_RECONNECTING_FMT), cfg.ssid);
                TraySetState(WK_STATE_RECONNECTING, detail);
                WkLog(L"INFO", WkStr(S_LOG_OFFLINE_FMT), cfg.ssid);

                WCHAR err[600];
                err[0] = 0;
                WkReconnectResult reconnect = WlanTryReconnect(&cfg, err, WK_ARRAY_LEN(err));
                if (reconnect != WK_RECONNECT_STARTED)
                {
                    nextReconnectTick = GetTickCount64() + (ULONGLONG)backoff * 1000;
                    backoff = backoff * 2;
                    if (backoff > 180) backoff = 180;
                    if (reconnect == WK_RECONNECT_NO_SIGNAL)
                    {
                        WkLog(L"INFO", WkStr(S_LOG_RECONNECT_NO_SIGNAL_FMT), cfg.ssid);
                        WorkerSetOffline(WkStr(S_STATE_NO_SIGNAL_RETRY));
                    }
                    else
                    {
                        WkLog(L"WARN", WkStr(S_LOG_RECONNECT_START_FAIL_FMT), err);
                        WorkerSetOffline(WkStr(S_STATE_RECONNECT_FAILED));
                        if (!failureNotified)
                        {
                            failureNotified = TRUE;
                            RequestBalloon(
                                WkStr(S_BALLOON_FAIL_TITLE),
                                WkStr(S_BALLOON_FAIL_TEXT),
                                NIIF_WARNING);
                        }
                    }
                }
                else
                {
                    BOOL recovered = FALSE;
                    ULONGLONG deadline = GetTickCount64() + 12000;
                    while (!InterlockedCompareExchange(&g_exitFlag, 0, 0) && GetTickCount64() < deadline)
                    {
                        Sleep(900);
                        if (NetCheckQuick())
                        {
                            recovered = TRUE;
                            break;
                        }
                    }
                    if (recovered)
                    {
                        connectionLost = FALSE;
                        backoff = 30;
                        nextReconnectTick = 0;
                        failureNotified = FALSE;
                        WkLog(L"INFO", WkStr(S_LOG_RECONNECT_SUCCESS));
                        TraySetState(WK_STATE_ONLINE, WkStr(S_STATE_ONLINE));
                        WCHAR text[160];
                        WkPrintf(text, WK_ARRAY_LEN(text), WkStr(S_BALLOON_RECOVERED_FMT), cfg.ssid);
                        RequestBalloon(WkStr(S_BALLOON_RECOVERED_TITLE), text, NIIF_INFO);
                    }
                    else
                    {
                        nextReconnectTick = GetTickCount64() + (ULONGLONG)backoff * 1000;
                        backoff = backoff * 2;
                        if (backoff > 180) backoff = 180;
                        WkLog(L"WARN", WkStr(S_LOG_RECONNECT_NOT_AVAILABLE));
                        WorkerSetOffline(WkStr(S_STATE_RECONNECT_FAILED_RETRY));
                        if (!failureNotified)
                        {
                            failureNotified = TRUE;
                            RequestBalloon(
                                WkStr(S_BALLOON_FAIL_TITLE),
                                WkStr(S_BALLOON_FAIL_TEXT),
                                NIIF_WARNING);
                        }
                    }
                }
            }
        }

        int interval = cfg.interval;
        if (interval < WK_MIN_INTERVAL) interval = WK_MIN_INTERVAL;
        if (interval > WK_MAX_INTERVAL) interval = WK_MAX_INTERVAL;
        DWORD waitResult = WaitForMultipleObjects(2, waits, FALSE, (DWORD)interval * 1000);
        if (waitResult == WAIT_OBJECT_0 + 1)
        {
            pendingReload = TRUE;
        }
        else if (waitResult == WAIT_OBJECT_0 &&
                 WaitForSingleObject(g_configEvent, 0) == WAIT_OBJECT_0)
        {
            pendingReload = TRUE;
        }
    }
    return 0;
}

static WCHAR *EscapeMenuText(const WCHAR *text)
{
    if (text == NULL) text = L"";
    size_t len = 0;
    for (const WCHAR *p = text; *p; p++) len += (*p == L'&') ? 2 : 1;
    WCHAR *out = (WCHAR *)malloc((len + 1) * sizeof(WCHAR));
    if (out == NULL) return NULL;
    WCHAR *w = out;
    for (const WCHAR *p = text; *p; p++)
    {
        if (*p == L'&') *w++ = L'&';
        *w++ = *p;
    }
    *w = 0;
    return out;
}

static void OpenLogFile(void)
{
    if (GetFileAttributesW(WkLogPath()) == INVALID_FILE_ATTRIBUTES)
    {
        WkLogInit();
        WkLog(L"INFO", WkStr(S_LOG_LOG_CREATED));
    }
    WCHAR args[MAX_PATH * 4 + 8];
    WkPrintf(args, WK_ARRAY_LEN(args), L"\"%s\"", WkLogPath());
    HINSTANCE result = ShellExecuteW(NULL, L"open", L"notepad.exe", args, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32)
    {
        RequestBalloon(WkStr(S_BALLOON_LOG_FAIL_TITLE), WkStr(S_BALLOON_LOG_FAIL_TEXT), NIIF_WARNING);
    }
}

static void ToggleStartup(void)
{
    BOOL enable = !WkStartupIsEnabled();
    WCHAR err[300];
    if (!WkStartupSet(enable, err, WK_ARRAY_LEN(err)))
    {
        WkLog(L"ERROR", WkStr(S_LOG_STARTUP_TOGGLE_FAIL_FMT), err);
        RequestBalloon(WkStr(S_BALLOON_STARTUP_FAIL_TITLE), err, NIIF_WARNING);
    }
    else
    {
        WkLog(L"INFO", enable ? WkStr(S_LOG_STARTUP_ENABLED) : WkStr(S_LOG_STARTUP_DISABLED));
    }
}

static void PopulateNetworks(HWND sw, BOOL scan, const WCHAR *preferredSsid);
static void SaveSettingsFromUi(HWND sw);

static void ShowSettingsWindow(void)
{
    WkConfig cfg;
    ConfigSnapshot(&cfg);

    RECT rect = { 0, 0, DpiScale(540), DpiScale(432) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    DWORD exStyle = WS_EX_APPWINDOW | WS_EX_CONTROLPARENT;
    AdjustWindowRectEx(&rect, style, FALSE, exStyle);
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - width) / 2;
    int y = work.top + ((work.bottom - work.top) - height) / 2;

    HWND sw = CreateWindowExW(
        exStyle,
        WK_SETTINGS_CLASS,
        WkStr(S_SETTINGS_TITLE),
        style,
        x,
        y,
        width,
        height,
        NULL,
        NULL,
        g_instance,
        NULL);
    if (sw == NULL)
    {
        g_settingsOpen = FALSE;
        return;
    }
    g_settingsHwnd = sw;

    HFONT font = g_fontNormal;
    HFONT hintFont = g_fontHint;

    #define ADD_STATIC(text, sx, sy, sw_, sh_, id_, fnt_) do { \
        HWND c = CreateWindowExW(0, L"STATIC", (text), WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, \
            DpiScale(sx), DpiScale(sy), DpiScale(sw_), DpiScale(sh_), sw, (HMENU)(INT_PTR)(id_), g_instance, NULL); \
        SendMessageW(c, WM_SETFONT, (WPARAM)(fnt_), TRUE); \
    } while (0)

    ADD_STATIC(WkStr(S_LBL_NETWORK), 20, 23, 86, 20, 0, font);
    g_ctlNetwork = CreateWindowExW(
        0,
        L"COMBOBOX",
        L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL,
        DpiScale(110), DpiScale(19), DpiScale(340), DpiScale(260),
        sw, (HMENU)(INT_PTR)IDC_NETWORK, g_instance, NULL);
    SendMessageW(g_ctlNetwork, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(g_ctlNetwork, CB_LIMITTEXT, 63, 0);
    SendMessageW(g_ctlNetwork, CB_SETDROPPEDWIDTH, DpiScale(460), 0);

    g_ctlRefresh = CreateWindowExW(
        0, L"BUTTON", WkStr(S_BTN_REFRESH),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        DpiScale(456), DpiScale(18), DpiScale(66), DpiScale(27),
        sw, (HMENU)(INT_PTR)IDC_REFRESH, g_instance, NULL);
    SendMessageW(g_ctlRefresh, WM_SETFONT, (WPARAM)font, TRUE);

    ADD_STATIC(WkStr(S_HINT_NETWORK), 110, 48, 400, 18, IDC_HINT_NETWORK, hintFont);
    ADD_STATIC(WkStr(S_LBL_USERNAME), 20, 84, 86, 20, 0, font);
    g_ctlUsername = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
        DpiScale(110), DpiScale(80), DpiScale(412), DpiScale(24),
        sw, (HMENU)(INT_PTR)IDC_USERNAME, g_instance, NULL);
    SendMessageW(g_ctlUsername, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(g_ctlUsername, EM_LIMITTEXT, WK_MAX_CRED - 1, 0);

    ADD_STATIC(WkStr(S_HINT_USERNAME), 110, 109, 400, 18, IDC_HINT_USERNAME, hintFont);
    ADD_STATIC(WkStr(S_LBL_PASSWORD), 20, 140, 86, 20, 0, font);
    g_ctlPassword = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD,
        DpiScale(110), DpiScale(136), DpiScale(412), DpiScale(24),
        sw, (HMENU)(INT_PTR)IDC_PASSWORD, g_instance, NULL);
    SendMessageW(g_ctlPassword, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(g_ctlPassword, EM_LIMITTEXT, WK_MAX_CRED - 1, 0);

    ADD_STATIC(WkStr(S_LBL_INTERVAL), 20, 180, 86, 20, 0, font);
    g_ctlInterval = CreateWindowExW(
        0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER,
        DpiScale(110), DpiScale(176), DpiScale(84), DpiScale(24),
        sw, (HMENU)(INT_PTR)IDC_INTERVAL, g_instance, NULL);
    SendMessageW(g_ctlInterval, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(g_ctlInterval, EM_LIMITTEXT, 4, 0);
    ADD_STATIC(WkStr(S_UNIT_INTERVAL), 204, 180, 300, 20, 0, font);

    ADD_STATIC(WkStr(S_LBL_LANGUAGE), 20, 216, 86, 20, 0, font);
    g_ctlLanguage = CreateWindowExW(
        0,
        L"COMBOBOX",
        L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        DpiScale(110), DpiScale(212), DpiScale(180), DpiScale(220),
        sw, (HMENU)(INT_PTR)IDC_LANGUAGE, g_instance, NULL);
    SendMessageW(g_ctlLanguage, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(g_ctlLanguage, CB_ADDSTRING, 0, (LPARAM)WkStr(S_LANG_AUTO));
    SendMessageW(g_ctlLanguage, CB_ADDSTRING, 0, (LPARAM)WkStr(S_LANG_ZH));
    SendMessageW(g_ctlLanguage, CB_ADDSTRING, 0, (LPARAM)WkStr(S_LANG_EN));
    SendMessageW(g_ctlLanguage, CB_SETCURSEL, WkLanguageIndexFromSetting(cfg.language), 0);
    ADD_STATIC(WkStr(S_HINT_LANGUAGE), 300, 216, 200, 20, IDC_HINT_LANGUAGE, hintFont);

    g_ctlStartup = CreateWindowExW(
        0, L"BUTTON", WkStr(S_CHK_STARTUP),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        DpiScale(110), DpiScale(250), DpiScale(400), DpiScale(24),
        sw, (HMENU)(INT_PTR)IDC_STARTUP, g_instance, NULL);
    SendMessageW(g_ctlStartup, WM_SETFONT, (WPARAM)font, TRUE);

    ADD_STATIC(WkStr(S_NOTE_SETTINGS), 110, 284, 412, 84, IDC_NOTE, hintFont);

    g_ctlSave = CreateWindowExW(
        0, L"BUTTON", WkStr(S_BTN_SAVE),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
        DpiScale(326), DpiScale(386), DpiScale(104), DpiScale(32),
        sw, (HMENU)(INT_PTR)IDC_SAVE, g_instance, NULL);
    SendMessageW(g_ctlSave, WM_SETFONT, (WPARAM)font, TRUE);

    g_ctlCancel = CreateWindowExW(
        0, L"BUTTON", WkStr(S_BTN_CANCEL),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        DpiScale(442), DpiScale(386), DpiScale(80), DpiScale(32),
        sw, (HMENU)(INT_PTR)IDC_CANCEL, g_instance, NULL);
    SendMessageW(g_ctlCancel, WM_SETFONT, (WPARAM)font, TRUE);

    #undef ADD_STATIC

    SetWindowTextW(g_ctlUsername, cfg.username);
    SetWindowTextW(g_ctlPassword, cfg.password);
    WCHAR intervalText[16];
    WkPrintf(intervalText, WK_ARRAY_LEN(intervalText), L"%d", cfg.interval);
    SetWindowTextW(g_ctlInterval, intervalText);
    SendMessageW(g_ctlStartup, BM_SETCHECK, WkStartupIsEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    PopulateNetworks(sw, FALSE, cfg.ssid);

    ShowWindow(sw, SW_SHOW);
    UpdateWindow(sw);
    SetForegroundWindow(sw);
    SetFocus(g_ctlNetwork);

    MSG msg;
    while (IsWindow(sw))
    {
        if (GetMessageW(&msg, NULL, 0, 0) <= 0)
        {
            break;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
        {
            DestroyWindow(sw);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
        {
            SaveSettingsFromUi(sw);
            continue;
        }
        if (!IsDialogMessageW(sw, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    g_ctlNetwork = NULL;
    g_ctlRefresh = NULL;
    g_ctlUsername = NULL;
    g_ctlPassword = NULL;
    g_ctlInterval = NULL;
    g_ctlLanguage = NULL;
    g_ctlStartup = NULL;
    g_ctlSave = NULL;
    g_ctlCancel = NULL;
    g_settingsHwnd = NULL;
    g_comboCount = 0;
    if (g_hwnd != NULL && IsWindow(g_hwnd))
    {
        SetForegroundWindow(g_hwnd);
    }
}

static DWORD WINAPI SettingsWaiterProc(LPVOID param)
{
    HANDLE process = (HANDLE)param;
    WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
    HWND tray = g_hwnd;
    if (tray != NULL)
    {
        PostMessageW(tray, WK_WM_SETTINGS_EXITED, 0, 0);
    }
    return 0;
}

static void LaunchSettings(void)
{
    if (g_settingsOpen)
    {
        return;
    }
    g_settingsOpen = TRUE;

    WCHAR commandLine[MAX_PATH * 4 + 32];
    WkPrintf(commandLine, WK_ARRAY_LEN(commandLine), L"\"%s\" --settings", WkExePath());
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(
            WkExePath(),
            commandLine,
            NULL,
            NULL,
            FALSE,
            0,
            NULL,
            WkExeDir(),
            &si,
            &pi))
    {
        DWORD code = GetLastError();
        g_settingsOpen = FALSE;
        WkLog(L"ERROR", WkStr(S_LOG_SETTINGS_LAUNCH_FAIL_FMT), (unsigned long)code);
        WCHAR msg[300];
        WkFormatWin32Error(code, msg, WK_ARRAY_LEN(msg));
        RequestBalloon(WkStr(S_BALLOON_SETTINGS_FAIL_TITLE), msg, NIIF_WARNING);
        return;
    }

    CloseHandle(pi.hThread);
    HANDLE waiter = CreateThread(NULL, 0, SettingsWaiterProc, (LPVOID)pi.hProcess, 0, NULL);
    if (waiter != NULL)
    {
        CloseHandle(waiter);
    }
    else
    {
        CloseHandle(pi.hProcess);
        g_settingsOpen = FALSE;
    }
}

static void GetSelectedSsid(HWND combo, WCHAR *out, size_t cap)
{
    WCHAR text[WK_MAX_SSID];
    text[0] = 0;
    GetWindowTextW(combo, text, (int)WK_ARRAY_LEN(text));
    WkTrimW(text);
    int sel = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && sel < g_comboCount)
    {
        WCHAR item[WK_ARRAY_LEN(g_comboNetworks[0].display)];
        item[0] = 0;
        SendMessageW(combo, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)item);
        if (wcscmp(item, text) == 0)
        {
            WkCopyW(out, cap, g_comboNetworks[sel].ssid);
            return;
        }
    }
    WkCopyW(out, cap, text);
}

static void PopulateNetworks(HWND sw, BOOL scan, const WCHAR *preferredSsid)
{
    (void)sw;
    WCHAR target[WK_MAX_SSID];
    target[0] = 0;
    if (preferredSsid != NULL) WkCopyW(target, WK_ARRAY_LEN(target), preferredSsid);

    WkNetwork networks[WK_MAX_NETWORKS];
    WCHAR err[512];
    int n = WlanGetNetworks(networks, WK_MAX_NETWORKS, scan, err, WK_ARRAY_LEN(err));
    if (n < 0)
    {
        n = 0;
        if (scan)
        {
            MessageBoxW(sw, err, WkStr(S_MSG_REFRESH_FAILED_TITLE), MB_OK | MB_ICONWARNING);
        }
    }

    g_comboCount = 0;
    BOOL foundTarget = (target[0] == 0);
    for (int i = 0; i < n && g_comboCount < WK_ARRAY_LEN(g_comboNetworks); i++)
    {
        g_comboNetworks[g_comboCount++] = networks[i];
        if (wcscmp(networks[i].ssid, target) == 0)
        {
            foundTarget = TRUE;
        }
    }

    if (!foundTarget && target[0] != 0 && g_comboCount < (int)WK_ARRAY_LEN(g_comboNetworks))
    {
        for (int i = g_comboCount; i > 0; i--)
        {
            g_comboNetworks[i] = g_comboNetworks[i - 1];
        }
        WkNetwork *syn = &g_comboNetworks[0];
        ZeroMemory(syn, sizeof(*syn));
        WkCopyW(syn->ssid, WK_ARRAY_LEN(syn->ssid), target);
        syn->signal = -1;
        syn->saved = TRUE;
        syn->security = TRUE;
        WkPrintf(syn->display, WK_ARRAY_LEN(syn->display), WkStr(S_NET_CONFIGURED_FMT), target);
        g_comboCount++;
    }

    SendMessageW(g_ctlNetwork, CB_RESETCONTENT, 0, 0);
    int selectIndex = -1;
    for (int i = 0; i < g_comboCount; i++)
    {
        SendMessageW(g_ctlNetwork, CB_ADDSTRING, 0, (LPARAM)g_comboNetworks[i].display);
        if (target[0] != 0 && wcscmp(g_comboNetworks[i].ssid, target) == 0)
        {
            selectIndex = i;
        }
    }
    if (selectIndex < 0 && g_comboCount > 0)
    {
        selectIndex = 0;
    }
    if (selectIndex >= 0)
    {
        SendMessageW(g_ctlNetwork, CB_SETCURSEL, (WPARAM)selectIndex, 0);
    }
    else if (target[0] != 0)
    {
        SetWindowTextW(g_ctlNetwork, target);
    }
}

static void SaveSettingsFromUi(HWND sw)
{
    WCHAR ssid[WK_MAX_SSID];
    GetSelectedSsid(g_ctlNetwork, ssid, WK_ARRAY_LEN(ssid));
    if (ssid[0] == 0)
    {
        MessageBoxW(sw, WkStr(S_MSG_SELECT_NETWORK), WK_APP_NAME, MB_OK | MB_ICONINFORMATION);
        SetFocus(g_ctlNetwork);
        return;
    }
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, ssid, -1, NULL, 0, NULL, NULL);
    if (utf8Len - 1 > 32)
    {
        MessageBoxW(sw, WkStr(S_MSG_NETWORK_TOO_LONG), WK_APP_NAME, MB_OK | MB_ICONINFORMATION);
        SetFocus(g_ctlNetwork);
        return;
    }

    WCHAR username[WK_MAX_CRED];
    GetWindowTextW(g_ctlUsername, username, (int)WK_ARRAY_LEN(username));
    WkTrimW(username);
    if (username[0] == 0)
    {
        MessageBoxW(sw, WkStr(S_MSG_ENTER_USERNAME), WK_APP_NAME, MB_OK | MB_ICONINFORMATION);
        SetFocus(g_ctlUsername);
        return;
    }

    WCHAR password[WK_MAX_CRED];
    password[0] = 0;
    GetWindowTextW(g_ctlPassword, password, (int)WK_ARRAY_LEN(password));
    if (password[0] == 0)
    {
        MessageBoxW(sw, WkStr(S_MSG_ENTER_PASSWORD), WK_APP_NAME, MB_OK | MB_ICONINFORMATION);
        SetFocus(g_ctlPassword);
        return;
    }

    WCHAR intervalText[32];
    intervalText[0] = 0;
    GetWindowTextW(g_ctlInterval, intervalText, (int)WK_ARRAY_LEN(intervalText));
    WkTrimW(intervalText);
    WCHAR *endPtr = NULL;
    long interval = wcstol(intervalText, &endPtr, 10);
    if (endPtr == intervalText || *endPtr != 0 || interval < WK_MIN_INTERVAL || interval > WK_MAX_INTERVAL)
    {
        SecureZeroMemory(password, sizeof(password));
        MessageBoxW(sw, WkStr(S_MSG_INTERVAL_INVALID), WK_APP_NAME, MB_OK | MB_ICONINFORMATION);
        SetFocus(g_ctlInterval);
        return;
    }

    WkConfig cfg;
    ZeroMemory(&cfg, sizeof(cfg));
    WkCopyW(cfg.ssid, WK_ARRAY_LEN(cfg.ssid), ssid);
    WkCopyW(cfg.username, WK_ARRAY_LEN(cfg.username), username);
    WkCopyW(cfg.password, WK_ARRAY_LEN(cfg.password), password);
    SecureZeroMemory(password, sizeof(password));
    cfg.interval = (int)interval;
    int langIndex = (int)SendMessageW(g_ctlLanguage, CB_GETCURSEL, 0, 0);
    WkCopyW(cfg.language, WK_ARRAY_LEN(cfg.language), WkLanguageSettingFromIndex(langIndex));

    WCHAR err[512];
    if (!WkConfigSave(&cfg, err, WK_ARRAY_LEN(err)))
    {
        WkLog(L"ERROR", WkStr(S_LOG_SAVE_SETTINGS_FAIL_FMT), err);
        MessageBoxW(sw, err, WK_APP_NAME, MB_OK | MB_ICONERROR);
        SecureZeroMemory(&cfg, sizeof(cfg));
        return;
    }

    BOOL startup = (SendMessageW(g_ctlStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (!WkStartupSet(startup, err, WK_ARRAY_LEN(err)))
    {
        WkLog(L"ERROR", WkStr(S_LOG_SAVE_STARTUP_FAIL_FMT), err);
        MessageBoxW(sw, err, WK_APP_NAME, MB_OK | MB_ICONERROR);
        SecureZeroMemory(&cfg, sizeof(cfg));
        return;
    }

    WkSetLanguage(cfg.language);
    WkLog(
        L"INFO",
        WkStr(S_LOG_SETTINGS_SAVED_FMT),
        cfg.ssid,
        cfg.interval,
        startup ? WkStr(S_LOG_YES) : WkStr(S_LOG_NO));

    if (g_configEvent != NULL)
    {
        SetEvent(g_configEvent);
    }
    SecureZeroMemory(&cfg, sizeof(cfg));
    DestroyWindow(sw);
}

static LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
        case WM_COMMAND:
        {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_SAVE && code == BN_CLICKED)
            {
                SaveSettingsFromUi(hwnd);
                return 0;
            }
            if (id == IDC_CANCEL && code == BN_CLICKED)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_REFRESH && code == BN_CLICKED)
            {
                WCHAR current[WK_MAX_SSID];
                current[0] = 0;
                GetSelectedSsid(g_ctlNetwork, current, WK_ARRAY_LEN(current));
                EnableWindow(g_ctlRefresh, FALSE);
                SetWindowTextW(g_ctlRefresh, WkStr(S_BTN_SCANNING));
                UpdateWindow(g_ctlRefresh);
                UpdateWindow(hwnd);
                PopulateNetworks(hwnd, TRUE, current);
                SetWindowTextW(g_ctlRefresh, WkStr(S_BTN_REFRESH));
                EnableWindow(g_ctlRefresh, TRUE);
                return 0;
            }
            break;
        }
        case WM_CTLCOLORSTATIC:
        {
            HDC hdc = (HDC)wParam;
            HWND control = (HWND)lParam;
            int id = GetDlgCtrlID(control);
            SetBkColor(hdc, GetSysColor(COLOR_BTNFACE));
            if (id == IDC_HINT_NETWORK || id == IDC_HINT_USERNAME || id == IDC_HINT_LANGUAGE || id == IDC_NOTE)
            {
                SetTextColor(hdc, RGB(110, 110, 110));
            }
            else
            {
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
            }
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void ShowTrayMenu(void)
{
    if (g_settingsOpen)
    {
        return;
    }
    WCHAR status[200];
    EnterCriticalSection(&g_stateLock);
    const WCHAR *detail;
    switch (g_state)
    {
        case WK_STATE_ONLINE: detail = WkStr(S_STATE_ONLINE); break;
        case WK_STATE_UNCONFIGURED: detail = WkStr(S_STATE_UNCONFIGURED); break;
        default: detail = g_stateDetail; break;
    }
    if (g_lastCheckTime[0] != 0 && g_state != WK_STATE_UNCONFIGURED)
    {
        WkPrintf(status, WK_ARRAY_LEN(status), WkStr(S_MENU_STATUS_FMT), detail, g_lastCheckTime);
    }
    else
    {
        WkPrintf(status, WK_ARRAY_LEN(status), WkStr(S_MENU_STATUS_PLAIN_FMT), detail);
    }
    LeaveCriticalSection(&g_stateLock);

    HMENU menu = CreatePopupMenu();
    if (menu == NULL) return;
    WCHAR *statusEscaped = EscapeMenuText(status);
    BOOL startup = WkStartupIsEnabled();

    AppendMenuW(menu, MF_STRING | MF_DISABLED | MF_GRAYED, 0, statusEscaped ? statusEscaped : status);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_CHECK, WkStr(S_MENU_CHECK));
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, WkStr(S_MENU_SETTINGS));
    AppendMenuW(menu, MF_STRING, IDM_LOG, WkStr(S_MENU_VIEW_LOG));
    AppendMenuW(menu, MF_STRING | (startup ? MF_CHECKED : 0), IDM_STARTUP, WkStr(S_MENU_STARTUP));
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, WkStr(S_MENU_EXIT));

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int command = TrackPopupMenu(
        menu,
        TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
        pt.x,
        pt.y,
        0,
        g_hwnd,
        NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (statusEscaped) free(statusEscaped);

    switch (command)
    {
        case IDM_CHECK:
        {
            WkConfig cfg;
            ConfigSnapshot(&cfg);
            if (WkConfigIsComplete(&cfg))
            {
                InterlockedExchange(&g_manualRequest, 1);
                SetEvent(g_wakeEvent);
            }
            else
            {
                LaunchSettings();
            }
            break;
        }
        case IDM_SETTINGS:
            LaunchSettings();
            break;
        case IDM_LOG:
            OpenLogFile();
            break;
        case IDM_STARTUP:
            ToggleStartup();
            break;
        case IDM_EXIT:
            WkLog(L"INFO", WkStr(S_LOG_USER_EXIT));
            DestroyWindow(g_hwnd);
            break;
        default:
            break;
    }
}

static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (g_taskbarCreatedMsg != 0 && msg == g_taskbarCreatedMsg)
    {
        g_trayAdded = FALSE;
        g_lastIcon = NULL;
        g_lastTip[0] = 0;
        if (!AddTrayIcon())
        {
            SetTimer(g_hwnd, 1, 2000, NULL);
            g_retryTimerActive = 1;
        }
        return 0;
    }

    switch (msg)
    {
        case WK_WM_TRAY:
        {
            UINT ev = (UINT)(lParam & 0xFFFF);
            if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU)
            {
                ShowTrayMenu();
            }
            else if (ev == WM_LBUTTONDBLCLK)
            {
                LaunchSettings();
            }
            return 0;
        }
        case WK_WM_STATUS:
            UpdateTrayFromState();
            return 0;
        case WK_WM_BALLOON:
            ShowPendingBalloon();
            return 0;
        case WK_WM_OPEN_SETTINGS:
            LaunchSettings();
            return 0;
        case WK_WM_SETTINGS_EXITED:
            g_settingsOpen = FALSE;
            return 0;
        case WM_TIMER:
            if (wParam == 1 && !g_trayAdded)
            {
                if (AddTrayIcon())
                {
                    UpdateTrayFromState();
                }
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_retryTimerActive)
            {
                KillTimer(hwnd, 1);
                g_retryTimerActive = 0;
            }
            RemoveTrayIcon();
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void InitFontsAndDpi(void)
{
    HDC dc = GetDC(NULL);
    g_dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    if (g_dpi <= 0) g_dpi = 96;

    g_fontNormal = CreateFontW(
        -MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    g_fontHint = CreateFontW(
        -MulDiv(8, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    if (g_fontNormal == NULL) g_fontNormal = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (g_fontHint == NULL) g_fontHint = g_fontNormal;
    g_fontsOwned = TRUE;
}

static void Cleanup(void)
{
    InterlockedExchange(&g_exitFlag, 1);
    if (g_wakeEvent != NULL)
    {
        SetEvent(g_wakeEvent);
    }
    if (g_workerThread != NULL)
    {
        DWORD waitResult = WaitForSingleObject(g_workerThread, 20000);
        if (waitResult != WAIT_OBJECT_0)
        {
            /* Worker is still inside a blocking WinHTTP/WLAN call.
               Let process termination reclaim everything instead of closing
               handles and critical sections that the worker still uses. */
            g_workerThread = NULL;
            g_wakeEvent = NULL;
            return;
        }
        CloseHandle(g_workerThread);
        g_workerThread = NULL;
    }
    if (g_wakeEvent != NULL)
    {
        CloseHandle(g_wakeEvent);
        g_wakeEvent = NULL;
    }
    if (g_configEvent != NULL)
    {
        CloseHandle(g_configEvent);
        g_configEvent = NULL;
    }
    RemoveTrayIcon();

    if (g_iconOnline != NULL && g_iconOnline != g_iconFallback) DestroyIcon(g_iconOnline);
    if (g_iconReconnecting != NULL && g_iconReconnecting != g_iconFallback) DestroyIcon(g_iconReconnecting);
    if (g_iconOffline != NULL && g_iconOffline != g_iconFallback) DestroyIcon(g_iconOffline);
    if (g_iconUnconfigured != NULL && g_iconUnconfigured != g_iconFallback) DestroyIcon(g_iconUnconfigured);
    if (g_iconWindowBig != NULL && g_iconWindowBig != g_iconFallback) DestroyIcon(g_iconWindowBig);
    g_iconOnline = g_iconReconnecting = g_iconOffline = g_iconUnconfigured = g_iconWindowBig = NULL;

    if (g_fontsOwned)
    {
        if (g_fontNormal != NULL && g_fontNormal != (HFONT)GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(g_fontNormal);
        if (g_fontHint != NULL && g_fontHint != g_fontNormal && g_fontHint != (HFONT)GetStockObject(DEFAULT_GUI_FONT)) DeleteObject(g_fontHint);
    }
    DeleteCriticalSection(&g_stateLock);
    DeleteCriticalSection(&g_configLock);
}

static void RegisterWindowClasses(void)
{
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TrayWndProc;
    wc.hInstance = g_instance;
    wc.lpszClassName = WK_TRAY_CLASS;
    RegisterClassExW(&wc);
}

static void RegisterSettingsClass(void)
{
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = g_instance;
    wc.hIcon = g_iconWindowBig != NULL ? g_iconWindowBig : g_iconFallback;
    wc.hIconSm = g_iconOnline != NULL ? g_iconOnline : g_iconFallback;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = WK_SETTINGS_CLASS;
    RegisterClassExW(&wc);
}

static void DeleteFonts(void)
{
    if (g_fontsOwned)
    {
        if (g_fontNormal != NULL && g_fontNormal != (HFONT)GetStockObject(DEFAULT_GUI_FONT))
        {
            DeleteObject(g_fontNormal);
        }
        if (g_fontHint != NULL && g_fontHint != g_fontNormal &&
            g_fontHint != (HFONT)GetStockObject(DEFAULT_GUI_FONT))
        {
            DeleteObject(g_fontHint);
        }
    }
    g_fontNormal = NULL;
    g_fontHint = NULL;
    g_fontsOwned = FALSE;
}

static int RunSettingsMode(HINSTANCE instance)
{
    g_instance = instance;
    InitializeCriticalSection(&g_stateLock);
    InitializeCriticalSection(&g_configLock);

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    InitFontsAndDpi();
    g_iconFallback = LoadIconW(NULL, (LPCWSTR)(ULONG_PTR)IDI_APPLICATION);
    g_iconOnline = LoadIconResource(IDI_ONLINE, TRUE);
    g_iconWindowBig = LoadIconResource(IDI_ONLINE, FALSE);
    RegisterSettingsClass();

    g_configEvent = OpenEventW(EVENT_MODIFY_STATE, FALSE, WK_CONFIG_EVENT_NAME);
    if (g_configEvent == NULL)
    {
        g_configEvent = CreateEventW(NULL, FALSE, FALSE, WK_CONFIG_EVENT_NAME);
    }

    WkConfig loaded;
    ZeroMemory(&loaded, sizeof(loaded));
    WkConfigLoad(&loaded);
    EnterCriticalSection(&g_configLock);
    g_config = loaded;
    LeaveCriticalSection(&g_configLock);
    SecureZeroMemory(&loaded, sizeof(loaded));

    ShowSettingsWindow();

    if (g_configEvent != NULL)
    {
        CloseHandle(g_configEvent);
        g_configEvent = NULL;
    }
    if (g_iconOnline != NULL && g_iconOnline != g_iconFallback)
    {
        DestroyIcon(g_iconOnline);
    }
    if (g_iconWindowBig != NULL && g_iconWindowBig != g_iconFallback)
    {
        DestroyIcon(g_iconWindowBig);
    }
    g_iconOnline = NULL;
    g_iconWindowBig = NULL;
    DeleteFonts();
    DeleteCriticalSection(&g_stateLock);
    DeleteCriticalSection(&g_configLock);
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int showCommand)
{
    (void)previous;
    (void)commandLine;
    (void)showCommand;

    WkPathsInit(instance);
    WkLogInit();
    WkSetLanguage(L"auto");

    if (wcsstr(GetCommandLineW(), L"--settings") != NULL)
    {
        return RunSettingsMode(instance);
    }

    /* The tray process has no editable controls. Disabling IME/TSF here keeps
       the tray menu from loading input-method DLLs (which can add ~15 MB). */
    ImmDisableIME((DWORD)-1);

    BOOL autoStart = wcsstr(GetCommandLineW(), L"--autostart") != NULL;
    HANDLE mutex = CreateMutexW(NULL, TRUE, WK_MUTEX_NAME);
    if (mutex != NULL && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(mutex);
        if (!autoStart)
        {
            HWND existing = FindWindowW(WK_TRAY_CLASS, WK_APP_NAME);
            if (existing != NULL)
            {
                PostMessageW(existing, WK_WM_OPEN_SETTINGS, 0, 0);
            }
            else
            {
                MessageBoxW(
                    NULL,
                    WkStr(S_MSG_ALREADY_RUNNING),
                    WK_APP_NAME,
                    MB_OK | MB_ICONINFORMATION);
            }
        }
        return 0;
    }

    g_instance = instance;
    InitializeCriticalSection(&g_stateLock);
    InitializeCriticalSection(&g_configLock);
    if (WkStartupIsEnabled())
    {
        WCHAR startupErr[300];
        if (!WkStartupSet(TRUE, startupErr, WK_ARRAY_LEN(startupErr)))
        {
            WkLog(L"WARN", WkStr(S_LOG_UPDATE_STARTUP_PATH_FAIL_FMT), startupErr);
        }
    }
    g_stateDetail[0] = 0;
    g_lastCheckTime[0] = 0;
    g_lastTip[0] = 0;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    InitFontsAndDpi();
    g_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

    g_iconFallback = LoadIconW(NULL, (LPCWSTR)(ULONG_PTR)IDI_APPLICATION);
    g_iconOnline = LoadIconResource(IDI_ONLINE, TRUE);
    g_iconReconnecting = LoadIconResource(IDI_RECONNECTING, TRUE);
    g_iconOffline = LoadIconResource(IDI_OFFLINE, TRUE);
    g_iconUnconfigured = LoadIconResource(IDI_UNCONFIGURED, TRUE);

    RegisterWindowClasses();

    g_wakeEvent = CreateEventW(NULL, FALSE, FALSE, WK_WAKE_EVENT_NAME);
    g_configEvent = CreateEventW(NULL, FALSE, FALSE, WK_CONFIG_EVENT_NAME);
    g_hwnd = CreateWindowExW(
        0,
        WK_TRAY_CLASS,
        WK_APP_NAME,
        0,
        0, 0, 0, 0,
        NULL,
        NULL,
        g_instance,
        NULL);
    if (g_hwnd == NULL || g_wakeEvent == NULL || g_configEvent == NULL)
    {
        WkLog(L"ERROR", WkStr(S_LOG_CREATE_TRAY_FAIL_FMT), (unsigned long)GetLastError());
        Cleanup();
        if (mutex != NULL) CloseHandle(mutex);
        return 1;
    }

    WkConfig loaded;
    ZeroMemory(&loaded, sizeof(loaded));
    BOOL loadedOk = WkConfigLoad(&loaded);
    EnterCriticalSection(&g_configLock);
    g_config = loaded;
    LeaveCriticalSection(&g_configLock);
    SecureZeroMemory(&loaded, sizeof(loaded));

    WkConfig current;
    ConfigSnapshot(&current);
    if (WkConfigIsComplete(&current))
    {
        TraySetState(WK_STATE_RECONNECTING, WkStr(S_STATE_CHECKING));
        WkLog(
            L"INFO",
            WkStr(S_LOG_START_CONFIGURED_FMT),
            current.ssid,
            current.interval);
    }
    else
    {
        TraySetState(WK_STATE_UNCONFIGURED, WkStr(S_STATE_UNCONFIGURED));
        WkLog(
            L"INFO",
            loadedOk ? WkStr(S_LOG_START_INCOMPLETE)
                     : WkStr(S_LOG_START_UNCONFIGURED));
    }
    SecureZeroMemory(&current, sizeof(current));

    if (!AddTrayIcon())
    {
        WkLog(L"ERROR", WkStr(S_LOG_ADD_TRAY_ICON_FAIL_FMT), (unsigned long)GetLastError());
        SetTimer(g_hwnd, 1, 2000, NULL);
        g_retryTimerActive = 1;
    }

    g_workerThread = CreateThread(NULL, 0, WorkerProc, NULL, 0, NULL);
    if (g_workerThread == NULL)
    {
        WkLog(L"ERROR", WkStr(S_LOG_CREATE_WORKER_FAIL_FMT), (unsigned long)GetLastError());
    }

    ConfigSnapshot(&current);
    if (!WkConfigIsComplete(&current))
    {
        PostMessageW(g_hwnd, WK_WM_OPEN_SETTINGS, 0, 0);
    }
    SecureZeroMemory(&current, sizeof(current));

    MSG msg;
    int exitCode = 0;
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    exitCode = (int)msg.wParam;

    Cleanup();
    if (mutex != NULL)
    {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return exitCode;
}
