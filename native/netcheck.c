#include "wk.h"

typedef struct Endpoint {
    const WCHAR *host;
    const WCHAR *path;
} Endpoint;

static const Endpoint kEndpoints[] = {
    { L"connect.rom.miui.com", L"/generate_204" },
    { L"connectivitycheck.platform.hicloud.com", L"/generate_204" },
    { L"wifi.vivo.com.cn", L"/generate_204" }
};

static BOOL ProbeOne(HINTERNET session, const Endpoint *endpoint, int timeoutMs)
{
    HINTERNET connect = WinHttpConnect(session, endpoint->host, INTERNET_DEFAULT_HTTP_PORT, 0);
    if (connect == NULL)
    {
        return FALSE;
    }

    HINTERNET request = WinHttpOpenRequest(
        connect,
        L"GET",
        endpoint->path,
        NULL,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        0);
    BOOL online = FALSE;
    if (request != NULL)
    {
        WinHttpSetTimeouts(request, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
        if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, NULL))
        {
            DWORD status = 0;
            DWORD size = sizeof(status);
            if (WinHttpQueryHeaders(
                    request,
                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX,
                    &status,
                    &size,
                    WINHTTP_NO_HEADER_INDEX))
            {
                online = (status == 204);
            }
        }
        WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
    return online;
}

static BOOL ProbeEndpoints(int count, int timeoutMs)
{
    HINTERNET session = WinHttpOpen(
        L"WifiKeeper/1.0",
        WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (session == NULL)
    {
        return FALSE;
    }
    WinHttpSetTimeouts(session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    BOOL online = FALSE;
    int max = (int)WK_ARRAY_LEN(kEndpoints);
    if (count > max) count = max;
    for (int i = 0; i < count; i++)
    {
        if (ProbeOne(session, &kEndpoints[i], timeoutMs))
        {
            online = TRUE;
            break;
        }
    }
    WinHttpCloseHandle(session);
    return online;
}

BOOL NetCheckIsOnline(void)
{
    return ProbeEndpoints(3, 3000);
}

BOOL NetCheckQuick(void)
{
    return ProbeEndpoints(2, 1500);
}
