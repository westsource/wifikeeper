#include "wk.h"

static WCHAR g_exePath[MAX_PATH * 4];
static WCHAR g_exeDir[MAX_PATH * 4];
static WCHAR g_dataDir[MAX_PATH * 4];
static WCHAR g_configPath[MAX_PATH * 4];
static WCHAR g_logPath[MAX_PATH * 4];
static CRITICAL_SECTION g_logLock;
static BOOL g_logLockReady;

static const char kDpapiEntropy[] = "WifiKeeper.Config.v1";

static const WCHAR *FindLastSlash(const WCHAR *path)
{
    const WCHAR *a = wcsrchr(path, L'\\');
    const WCHAR *b = wcsrchr(path, L'/');
    if (a == NULL) return b;
    if (b == NULL) return a;
    return (a > b) ? a : b;
}

void WkPathsInit(HINSTANCE instance)
{
    (void)instance;
    DWORD n = GetModuleFileNameW(NULL, g_exePath, (DWORD)WK_ARRAY_LEN(g_exePath) - 1);
    if (n == 0)
    {
        g_exePath[0] = 0;
    }
    else
    {
        g_exePath[n] = 0;
    }

    WkCopyW(g_exeDir, WK_ARRAY_LEN(g_exeDir), g_exePath);
    WCHAR *slash = (WCHAR *)FindLastSlash(g_exeDir);
    if (slash != NULL)
    {
        *slash = 0;
    }

    WCHAR localAppData[MAX_PATH * 2];
    localAppData[0] = 0;
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, (DWORD)WK_ARRAY_LEN(localAppData)) == 0 ||
        localAppData[0] == 0)
    {
        SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, 0, localAppData);
    }

    WkPrintf(g_dataDir, WK_ARRAY_LEN(g_dataDir), L"%s\\WifiKeeper", localAppData);
    CreateDirectoryW(g_dataDir, NULL);
    WkPrintf(g_configPath, WK_ARRAY_LEN(g_configPath), L"%s\\config.xml", g_dataDir);
    WkPrintf(g_logPath, WK_ARRAY_LEN(g_logPath), L"%s\\wifi_keeper.log", g_dataDir);
}

const WCHAR *WkExePath(void) { return g_exePath; }
const WCHAR *WkExeDir(void) { return g_exeDir; }
const WCHAR *WkConfigPath(void) { return g_configPath; }
const WCHAR *WkLogPath(void) { return g_logPath; }

BOOL WkGetIconPath(const WCHAR *fileName, WCHAR *out, size_t cap)
{
    WkPrintf(out, cap, L"%s\\icons\\%s", g_exeDir, fileName);
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

void WkCopyW(WCHAR *dst, size_t cap, const WCHAR *src)
{
    if (dst == NULL || cap == 0) return;
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }
    size_t i = 0;
    while (i + 1 < cap && src[i] != 0)
    {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

void WkCatW(WCHAR *dst, size_t cap, const WCHAR *src)
{
    if (dst == NULL || cap == 0 || src == NULL) return;
    size_t len = wcslen(dst);
    if (len >= cap - 1) return;
    WkCopyW(dst + len, cap - len, src);
}

void WkPrintf(WCHAR *dst, size_t cap, const WCHAR *fmt, ...)
{
    if (dst == NULL || cap == 0) return;
    WCHAR temp[2048];
    temp[0] = 0;
    va_list args;
    va_start(args, fmt);
    wvsprintfW(temp, fmt, args);
    va_end(args);
    WkCopyW(dst, cap, temp);
}

void WkTrimW(WCHAR *str)
{
    if (str == NULL) return;
    WCHAR *start = str;
    while (*start == L' ' || *start == L'\t' || *start == L'\r' || *start == L'\n') start++;
    size_t len = wcslen(start);
    while (len > 0)
    {
        WCHAR c = start[len - 1];
        if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') break;
        len--;
    }
    memmove(str, start, len * sizeof(WCHAR));
    str[len] = 0;
}

BOOL WkWideToUtf8(const WCHAR *src, char *dst, int cap)
{
    if (dst == NULL || cap <= 0) return FALSE;
    dst[0] = 0;
    if (src == NULL || src[0] == 0) return TRUE;
    int n = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, cap, NULL, NULL);
    if (n <= 0)
    {
        dst[0] = 0;
        return FALSE;
    }
    return TRUE;
}

BOOL WkUtf8ToWide(const char *src, int srcBytes, WCHAR *dst, int cap)
{
    if (dst == NULL || cap <= 0) return FALSE;
    dst[0] = 0;
    if (src == NULL) return TRUE;
    if (srcBytes < 0) srcBytes = (int)strlen(src);
    if (srcBytes == 0) return TRUE;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, srcBytes, dst, cap - 1);
    if (n <= 0)
    {
        n = MultiByteToWideChar(CP_ACP, 0, src, srcBytes, dst, cap - 1);
    }
    if (n <= 0)
    {
        dst[0] = 0;
        return FALSE;
    }
    dst[n] = 0;
    return TRUE;
}

void WkFormatWin32Error(DWORD code, WCHAR *out, size_t cap)
{
    if (out == NULL || cap == 0) return;
    WCHAR msg[512];
    msg[0] = 0;
    DWORD n = FormatMessageW(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        code,
        0,
        msg,
        (DWORD)WK_ARRAY_LEN(msg) - 1,
        NULL);
    if (n == 0)
    {
        WkPrintf(out, cap, L"错误 %lu", (unsigned long)code);
        return;
    }
    msg[n] = 0;
    WkTrimW(msg);
    WkPrintf(out, cap, L"%s (%lu)", msg, (unsigned long)code);
}

void WkLogInit(void)
{
    if (!g_logLockReady)
    {
        InitializeCriticalSection(&g_logLock);
        g_logLockReady = TRUE;
    }
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (GetFileAttributesExW(g_logPath, GetFileExInfoStandard, &data) && data.nFileSizeHigh == 0 && data.nFileSizeLow > 512 * 1024)
    {
        WCHAR oldPath[MAX_PATH * 4];
        WkPrintf(oldPath, WK_ARRAY_LEN(oldPath), L"%s.old", g_logPath);
        DeleteFileW(oldPath);
        MoveFileW(g_logPath, oldPath);
    }
}

void WkLog(const WCHAR *level, const WCHAR *fmt, ...)
{
    if (!g_logLockReady) return;
    WCHAR message[1024];
    message[0] = 0;
    va_list args;
    va_start(args, fmt);
    wvsprintfW(message, fmt, args);
    va_end(args);

    SYSTEMTIME st;
    GetLocalTime(&st);
    WCHAR line[1400];
    WkPrintf(
        line,
        WK_ARRAY_LEN(line),
        L"%04d-%02d-%02d %02d:%02d:%02d.%03d [%s] %s\r\n",
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        level, message);

    char utf8[4096];
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, (int)sizeof(utf8) - 1, NULL, NULL);
    if (utf8Len <= 0) return;
    utf8Len--; /* drop terminator */

    EnterCriticalSection(&g_logLock);
    HANDLE file = CreateFileW(
        g_logPath,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(file, utf8, (DWORD)utf8Len, &written, NULL);
        CloseHandle(file);
    }
    LeaveCriticalSection(&g_logLock);
}

/* ---------- base64 ---------- */

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char *Base64Encode(const BYTE *data, DWORD len)
{
    size_t outLen = ((size_t)len + 2) / 3 * 4;
    char *out = (char *)malloc(outLen + 1);
    if (out == NULL) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3)
    {
        DWORD v = ((DWORD)data[i]) << 16;
        if (i + 1 < len) v |= ((DWORD)data[i + 1]) << 8;
        if (i + 2 < len) v |= (DWORD)data[i + 2];
        out[o++] = kB64[(v >> 18) & 63];
        out[o++] = kB64[(v >> 12) & 63];
        out[o++] = (i + 1 < len) ? kB64[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < len) ? kB64[v & 63] : '=';
    }
    out[o] = 0;
    return out;
}

static int B64Value(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static BYTE *Base64Decode(const char *src, DWORD *outLen)
{
    *outLen = 0;
    if (src == NULL) return NULL;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == '\r' || src[len - 1] == '\n' || src[len - 1] == ' ' || src[len - 1] == '\t')) len--;
    if (len == 0 || (len % 4) != 0) return NULL;
    size_t cap = len / 4 * 3;
    BYTE *out = (BYTE *)malloc(cap + 1);
    if (out == NULL) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < len; i += 4)
    {
        int a = B64Value(src[i]);
        int b = B64Value(src[i + 1]);
        int c = (src[i + 2] == '=') ? 0 : B64Value(src[i + 2]);
        int d = (src[i + 3] == '=') ? 0 : B64Value(src[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0)
        {
            free(out);
            return NULL;
        }
        DWORD v = ((DWORD)a << 18) | ((DWORD)b << 12) | ((DWORD)c << 6) | (DWORD)d;
        out[o++] = (BYTE)((v >> 16) & 0xFF);
        if (src[i + 2] != '=') out[o++] = (BYTE)((v >> 8) & 0xFF);
        if (src[i + 3] != '=') out[o++] = (BYTE)(v & 0xFF);
    }
    *outLen = (DWORD)o;
    return out;
}

/* ---------- DPAPI ---------- */

static BOOL ProtectPasswordUtf8(const char *plainUtf8, int plainLen, WCHAR *outBase64, size_t outCap)
{
    if (outBase64 == NULL || outCap == 0) return FALSE;
    outBase64[0] = 0;
    DATA_BLOB inBlob;
    inBlob.pbData = (BYTE *)plainUtf8;
    inBlob.cbData = (DWORD)plainLen;
    DATA_BLOB entropy;
    entropy.pbData = (BYTE *)kDpapiEntropy;
    entropy.cbData = (DWORD)(sizeof(kDpapiEntropy) - 1);
    DATA_BLOB outBlob;
    ZeroMemory(&outBlob, sizeof(outBlob));
    if (!CryptProtectData(&inBlob, NULL, &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &outBlob))
    {
        return FALSE;
    }
    char *b64 = Base64Encode(outBlob.pbData, outBlob.cbData);
    if (outBlob.pbData != NULL)
    {
        SecureZeroMemory(outBlob.pbData, outBlob.cbData);
        LocalFree(outBlob.pbData);
    }
    if (b64 == NULL) return FALSE;
    WkUtf8ToWide(b64, -1, outBase64, (int)outCap);
    SecureZeroMemory(b64, strlen(b64));
    free(b64);
    return outBase64[0] != 0;
}

static BOOL UnprotectPasswordUtf8(const char *base64, WCHAR *outWide, size_t outCap)
{
    if (outWide == NULL || outCap == 0) return FALSE;
    outWide[0] = 0;
    DWORD blobLen = 0;
    BYTE *blob = Base64Decode(base64, &blobLen);
    if (blob == NULL || blobLen == 0)
    {
        free(blob);
        return FALSE;
    }
    DATA_BLOB inBlob;
    inBlob.pbData = blob;
    inBlob.cbData = blobLen;
    DATA_BLOB entropy;
    entropy.pbData = (BYTE *)kDpapiEntropy;
    entropy.cbData = (DWORD)(sizeof(kDpapiEntropy) - 1);
    DATA_BLOB outBlob;
    ZeroMemory(&outBlob, sizeof(outBlob));
    BOOL ok = CryptUnprotectData(&inBlob, NULL, &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &outBlob);
    SecureZeroMemory(blob, blobLen);
    free(blob);
    if (!ok)
    {
        return FALSE;
    }
    BOOL converted = WkUtf8ToWide((const char *)outBlob.pbData, (int)outBlob.cbData, outWide, (int)outCap);
    if (outBlob.pbData != NULL)
    {
        SecureZeroMemory(outBlob.pbData, outBlob.cbData);
        LocalFree(outBlob.pbData);
    }
    return converted && outWide[0] != 0;
}

/* ---------- XML mini parser ---------- */

static char *ReadWholeFile(const WCHAR *path, DWORD *outLen)
{
    *outLen = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 256 * 1024)
    {
        CloseHandle(file);
        return NULL;
    }
    DWORD len = (DWORD)size.QuadPart;
    char *data = (char *)malloc(len + 1);
    if (data == NULL)
    {
        CloseHandle(file);
        return NULL;
    }
    DWORD read = 0;
    if (len > 0 && (!ReadFile(file, data, len, &read, NULL) || read != len))
    {
        free(data);
        CloseHandle(file);
        return NULL;
    }
    data[read] = 0;
    CloseHandle(file);
    *outLen = read;
    return data;
}

static void XmlUnescape(char *str)
{
    char *r = str;
    char *w = str;
    while (*r != 0)
    {
        if (*r == '&')
        {
            if (strncmp(r, "&amp;", 5) == 0) { *w++ = '&'; r += 5; continue; }
            if (strncmp(r, "&lt;", 4) == 0) { *w++ = '<'; r += 4; continue; }
            if (strncmp(r, "&gt;", 4) == 0) { *w++ = '>'; r += 4; continue; }
            if (strncmp(r, "&quot;", 6) == 0) { *w++ = '"'; r += 6; continue; }
            if (strncmp(r, "&apos;", 6) == 0) { *w++ = '\''; r += 6; continue; }
            if (r[1] == '#')
            {
                char *end = NULL;
                long code;
                if (r[2] == 'x' || r[2] == 'X')
                {
                    code = strtol(r + 3, &end, 16);
                }
                else
                {
                    code = strtol(r + 2, &end, 10);
                }
                if (end != NULL && *end == ';' && code > 0 && code < 128)
                {
                    *w++ = (char)code;
                    r = end + 1;
                    continue;
                }
            }
        }
        *w++ = *r++;
    }
    *w = 0;
}

static BOOL XmlGetTagRaw(const char *xml, const char *tag, char *out, size_t cap)
{
    out[0] = 0;
    char openTag[64];
    char closeTag[64];
    snprintf(openTag, sizeof(openTag), "<%s>", tag);
    snprintf(closeTag, sizeof(closeTag), "</%s>", tag);
    const char *start = strstr(xml, openTag);
    if (start == NULL) return FALSE;
    start += strlen(openTag);
    const char *end = strstr(start, closeTag);
    if (end == NULL) return FALSE;
    size_t len = (size_t)(end - start);
    if (len >= cap) len = cap - 1;
    memcpy(out, start, len);
    out[len] = 0;
    XmlUnescape(out);
    return TRUE;
}

static char *XmlEscapeUtf8(const WCHAR *src)
{
    if (src == NULL) src = L"";
    int needed = WideCharToMultiByte(CP_UTF8, 0, src, -1, NULL, 0, NULL, NULL);
    if (needed <= 0) needed = 1;
    char *utf8 = (char *)malloc((size_t)needed + 1);
    if (utf8 == NULL) return NULL;
    WideCharToMultiByte(CP_UTF8, 0, src, -1, utf8, needed, NULL, NULL);
    size_t len = strlen(utf8);
    char *out = (char *)malloc(len * 6 + 1);
    if (out == NULL)
    {
        free(utf8);
        return NULL;
    }
    size_t o = 0;
    for (size_t i = 0; i < len; i++)
    {
        char c = utf8[i];
        switch (c)
        {
            case '&': memcpy(out + o, "&amp;", 5); o += 5; break;
            case '<': memcpy(out + o, "&lt;", 4); o += 4; break;
            case '>': memcpy(out + o, "&gt;", 4); o += 4; break;
            case '"': memcpy(out + o, "&quot;", 6); o += 6; break;
            case '\'': memcpy(out + o, "&apos;", 6); o += 6; break;
            default: out[o++] = c; break;
        }
    }
    out[o] = 0;
    free(utf8);
    return out;
}

BOOL WkConfigIsComplete(const WkConfig *cfg)
{
    return cfg != NULL &&
           cfg->ssid[0] != 0 &&
           cfg->username[0] != 0 &&
           cfg->password[0] != 0 &&
           cfg->interval >= WK_MIN_INTERVAL &&
           cfg->interval <= WK_MAX_INTERVAL;
}

BOOL WkConfigLoad(WkConfig *cfg)
{
    ZeroMemory(cfg, sizeof(*cfg));
    cfg->interval = 30;
    WkCopyW(cfg->language, WK_ARRAY_LEN(cfg->language), L"auto");

    DWORD xmlLen = 0;
    char *xml = ReadWholeFile(g_configPath, &xmlLen);
    if (xml == NULL)
    {
        return FALSE;
    }

    char ssidRaw[1024];
    char userRaw[4096];
    char passRaw[8192];
    char intervalRaw[64];
    char languageRaw[64];
    if (!XmlGetTagRaw(xml, "Ssid", ssidRaw, sizeof(ssidRaw))) ssidRaw[0] = 0;
    if (!XmlGetTagRaw(xml, "Username", userRaw, sizeof(userRaw))) userRaw[0] = 0;
    if (!XmlGetTagRaw(xml, "Password", passRaw, sizeof(passRaw))) passRaw[0] = 0;
    if (!XmlGetTagRaw(xml, "IntervalSeconds", intervalRaw, sizeof(intervalRaw))) intervalRaw[0] = 0;
    if (!XmlGetTagRaw(xml, "Language", languageRaw, sizeof(languageRaw))) languageRaw[0] = 0;

    WkUtf8ToWide(ssidRaw, -1, cfg->ssid, (int)WK_ARRAY_LEN(cfg->ssid));
    WkUtf8ToWide(userRaw, -1, cfg->username, (int)WK_ARRAY_LEN(cfg->username));
    WkTrimW(cfg->ssid);
    WkTrimW(cfg->username);

    if (languageRaw[0] != 0)
    {
        WCHAR languageWide[WK_MAX_LANG];
        WkUtf8ToWide(languageRaw, -1, languageWide, (int)WK_ARRAY_LEN(languageWide));
        WkTrimW(languageWide);
        if (wcscmp(languageWide, L"zh-CN") == 0 ||
            wcscmp(languageWide, L"en-US") == 0 ||
            wcscmp(languageWide, L"auto") == 0)
        {
            WkCopyW(cfg->language, WK_ARRAY_LEN(cfg->language), languageWide);
        }
    }
    WkSetLanguage(cfg->language);

    if (passRaw[0] != 0)
    {
        if (!UnprotectPasswordUtf8(passRaw, cfg->password, WK_ARRAY_LEN(cfg->password)))
        {
            cfg->password[0] = 0;
            WkLog(L"WARN", WkStr(S_CONFIG_ERR_DECRYPT));
        }
    }

    int interval = atoi(intervalRaw);
    if (interval < WK_MIN_INTERVAL) interval = WK_MIN_INTERVAL;
    if (interval > WK_MAX_INTERVAL) interval = WK_MAX_INTERVAL;
    cfg->interval = interval;

    free(xml);
    return TRUE;
}

BOOL WkConfigSave(const WkConfig *cfg, WCHAR *err, size_t errCap)
{
    if (err != NULL && errCap > 0) err[0] = 0;
    char *ssidEsc = XmlEscapeUtf8(cfg->ssid);
    char *userEsc = XmlEscapeUtf8(cfg->username);
    if (ssidEsc == NULL || userEsc == NULL)
    {
        free(ssidEsc);
        free(userEsc);
        WkCopyW(err, errCap, WkStr(S_ERR_OUT_OF_MEMORY));
        return FALSE;
    }

    char passUtf8[4096];
    passUtf8[0] = 0;
    int passLen = WideCharToMultiByte(CP_UTF8, 0, cfg->password, -1, passUtf8, (int)sizeof(passUtf8) - 1, NULL, NULL);
    if (passLen <= 0)
    {
        free(ssidEsc);
        free(userEsc);
        WkCopyW(err, errCap, WkStr(S_ERR_PASSWORD_ENCODE));
        return FALSE;
    }
    passLen--;

    WCHAR protectedWide[8192];
    BOOL protectedOk = ProtectPasswordUtf8(passUtf8, passLen, protectedWide, WK_ARRAY_LEN(protectedWide));
    SecureZeroMemory(passUtf8, sizeof(passUtf8));
    if (!protectedOk)
    {
        free(ssidEsc);
        free(userEsc);
        WkFormatWin32Error(GetLastError(), err, errCap);
        return FALSE;
    }

    char protectedUtf8[16384];
    if (!WkWideToUtf8(protectedWide, protectedUtf8, sizeof(protectedUtf8)))
    {
        free(ssidEsc);
        free(userEsc);
        WkCopyW(err, errCap, WkStr(S_ERR_PASSWORD_PROTECT_ENCODE));
        return FALSE;
    }
    SecureZeroMemory(protectedWide, sizeof(protectedWide));

    size_t capacity = strlen(ssidEsc) + strlen(userEsc) + strlen(protectedUtf8) + 1280;
    char *xml = (char *)malloc(capacity);
    if (xml == NULL)
    {
        free(ssidEsc);
        free(userEsc);
        WkCopyW(err, errCap, WkStr(S_ERR_OUT_OF_MEMORY));
        return FALSE;
    }

    const char *languageUtf8 = "auto";
    if (wcscmp(cfg->language, L"zh-CN") == 0) languageUtf8 = "zh-CN";
    else if (wcscmp(cfg->language, L"en-US") == 0) languageUtf8 = "en-US";

    int n = snprintf(
        xml,
        capacity,
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n"
        "<WifiKeeperConfig version=\"1\">\r\n"
        "  <Ssid>%s</Ssid>\r\n"
        "  <Username>%s</Username>\r\n"
        "  <Password>%s</Password>\r\n"
        "  <IntervalSeconds>%d</IntervalSeconds>\r\n"
        "  <Language>%s</Language>\r\n"
        "</WifiKeeperConfig>\r\n",
        ssidEsc,
        userEsc,
        protectedUtf8,
        cfg->interval,
        languageUtf8);
    SecureZeroMemory(protectedUtf8, sizeof(protectedUtf8));
    free(ssidEsc);
    free(userEsc);
    if (n <= 0 || (size_t)n >= capacity)
    {
        free(xml);
        WkCopyW(err, errCap, WkStr(S_ERR_BUILD_CONFIG));
        return FALSE;
    }

    CreateDirectoryW(g_dataDir, NULL);
    WCHAR tempPath[MAX_PATH * 4];
    WkPrintf(tempPath, WK_ARRAY_LEN(tempPath), L"%s.tmp", g_configPath);
    HANDLE file = CreateFileW(tempPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        WkFormatWin32Error(GetLastError(), err, errCap);
        free(xml);
        return FALSE;
    }
    DWORD xmlLen = (DWORD)strlen(xml);
    DWORD written = 0;
    BOOL ok = WriteFile(file, xml, xmlLen, &written, NULL);
    DWORD writeError = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    SecureZeroMemory(xml, capacity);
    free(xml);
    if (!ok || written != xmlLen)
    {
        DeleteFileW(tempPath);
        WkFormatWin32Error(writeError, err, errCap);
        return FALSE;
    }
    if (!MoveFileExW(tempPath, g_configPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DWORD e = GetLastError();
        DeleteFileW(tempPath);
        WkFormatWin32Error(e, err, errCap);
        return FALSE;
    }
    return TRUE;
}

/* ---------- startup registry ---------- */

static const WCHAR kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR kRunValue[] = L"WifiKeeper";

BOOL WkStartupIsEnabled(void)
{
    HKEY key = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    {
        return FALSE;
    }
    WCHAR value[MAX_PATH * 4];
    DWORD type = 0;
    DWORD size = sizeof(value);
    LONG rc = RegQueryValueExW(key, kRunValue, NULL, &type, (LPBYTE)value, &size);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(WCHAR);
}

BOOL WkStartupSet(BOOL enable, WCHAR *err, size_t errCap)
{
    if (err != NULL && errCap > 0) err[0] = 0;
    HKEY key = NULL;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key);
    if (rc != ERROR_SUCCESS)
    {
        WkFormatWin32Error((DWORD)rc, err, errCap);
        return FALSE;
    }
    if (enable)
    {
        WCHAR command[MAX_PATH * 4 + 32];
        WkPrintf(command, WK_ARRAY_LEN(command), L"\"%s\" --autostart", g_exePath);
        DWORD bytes = (DWORD)((wcslen(command) + 1) * sizeof(WCHAR));
        rc = RegSetValueExW(key, kRunValue, 0, REG_SZ, (const BYTE *)command, bytes);
    }
    else
    {
        rc = RegDeleteValueW(key, kRunValue);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS)
    {
        WkFormatWin32Error((DWORD)rc, err, errCap);
        return FALSE;
    }
    return TRUE;
}
