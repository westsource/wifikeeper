#include "wk.h"

static void DescribeWlanError(DWORD code, WCHAR *out, size_t cap)
{
    if (code == ERROR_NOT_FOUND || code == 1168)
    {
        WkCopyW(out, cap, WkStr(S_WLAN_ERR_PROFILE_NOT_FOUND));
    }
    else if (code == ERROR_ACCESS_DENIED)
    {
        WkCopyW(out, cap, WkStr(S_WLAN_ERR_ACCESS_DENIED));
    }
    else if (code == ERROR_NOT_SUPPORTED)
    {
        WkCopyW(out, cap, WkStr(S_WLAN_ERR_NOT_SUPPORTED));
    }
    else
    {
        WkFormatWin32Error(code, out, cap);
    }
}

static BOOL OpenFirstInterface(HANDLE *outClient, GUID *outGuid, WCHAR *err, size_t errCap)
{
    DWORD negotiated = 0;
    HANDLE client = NULL;
    DWORD rc = WlanOpenHandle(2, NULL, &negotiated, &client);
    if (rc != ERROR_SUCCESS)
    {
        WCHAR e[160];
        DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_OPEN_SERVICE_FMT), e);
        return FALSE;
    }

    PWLAN_INTERFACE_INFO_LIST list = NULL;
    rc = WlanEnumInterfaces(client, NULL, &list);
    if (rc != ERROR_SUCCESS || list == NULL || list->dwNumberOfItems == 0)
    {
        if (rc != ERROR_SUCCESS)
        {
            WCHAR e[160];
            DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
            WkPrintf(err, errCap, WkStr(S_WLAN_ERR_ENUM_FAILED_FMT), e);
        }
        else
        {
            WkCopyW(err, errCap, WkStr(S_WLAN_ERR_NO_ADAPTER));
        }
        if (list != NULL) WlanFreeMemory(list);
        WlanCloseHandle(client, NULL);
        return FALSE;
    }

    *outGuid = list->InterfaceInfo[0].InterfaceGuid;
    WlanFreeMemory(list);
    *outClient = client;
    return TRUE;
}

static BOOL SsidBytesToWide(const UCHAR *bytes, ULONG len, WCHAR *out, size_t cap);

static DWORD CheckProfile(HANDLE client, const GUID *guid, const WCHAR *ssid, BOOL *outNonBroadcast, WCHAR *err, size_t errCap)
{
    if (outNonBroadcast != NULL) *outNonBroadcast = FALSE;
    LPWSTR xml = NULL;
    DWORD flags = 0;
    DWORD granted = 0;
    DWORD rc = WlanGetProfile(client, guid, ssid, NULL, &xml, &flags, &granted);
    if (rc == ERROR_SUCCESS && outNonBroadcast != NULL && xml != NULL)
    {
        *outNonBroadcast = wcsstr(xml, L"<nonBroadcast>true</nonBroadcast>") != NULL;
    }
    if (xml != NULL)
    {
        WlanFreeMemory(xml);
    }
    if (rc == ERROR_SUCCESS)
    {
        return ERROR_SUCCESS;
    }
    if (rc == ERROR_NOT_FOUND || rc == 1168)
    {
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_PROFILE_MISSING_FMT), ssid);
    }
    else
    {
        WCHAR e[160];
        DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_READ_PROFILE_FMT), e);
    }
    return rc;
}

static size_t EscapedLength(const WCHAR *src)
{
    size_t len = 0;
    for (; *src != 0; src++)
    {
        switch (*src)
        {
            case L'&': len += 5; break;
            case L'<':
            case L'>': len += 4; break;
            case L'"':
            case L'\'': len += 6; break;
            default: len += 1; break;
        }
    }
    return len;
}

static WCHAR *XmlEscapeAlloc(const WCHAR *src)
{
    size_t len = EscapedLength(src);
    WCHAR *out = (WCHAR *)malloc((len + 1) * sizeof(WCHAR));
    if (out == NULL) return NULL;
    WCHAR *w = out;
    for (; *src != 0; src++)
    {
        switch (*src)
        {
            case L'&': wcscpy(w, L"&amp;"); w += 5; break;
            case L'<': wcscpy(w, L"&lt;"); w += 4; break;
            case L'>': wcscpy(w, L"&gt;"); w += 4; break;
            case L'"': wcscpy(w, L"&quot;"); w += 6; break;
            case L'\'': wcscpy(w, L"&apos;"); w += 6; break;
            default: *w++ = *src; break;
        }
    }
    *w = 0;
    return out;
}

static WCHAR *BuildEapXml(const WkConfig *cfg)
{
    WCHAR user[WK_MAX_CRED];
    WkCopyW(user, WK_ARRAY_LEN(user), cfg->username);
    WkTrimW(user);
    WCHAR domain[WK_MAX_CRED];
    domain[0] = 0;
    WCHAR *slash = wcschr(user, L'\\');
    if (slash != NULL && slash != user && slash[1] != 0)
    {
        size_t domainLen = (size_t)(slash - user);
        if (domainLen >= WK_ARRAY_LEN(domain)) domainLen = WK_ARRAY_LEN(domain) - 1;
        memcpy(domain, user, domainLen * sizeof(WCHAR));
        domain[domainLen] = 0;
        WCHAR *rest = slash + 1;
        size_t restLen = wcslen(rest);
        memmove(user, rest, (restLen + 1) * sizeof(WCHAR));
    }

    WCHAR *eu = XmlEscapeAlloc(user);
    WCHAR *ed = XmlEscapeAlloc(domain);
    WCHAR *ep = XmlEscapeAlloc(cfg->password);
    if (eu == NULL || ed == NULL || ep == NULL)
    {
        if (eu) { SecureZeroMemory(eu, (EscapedLength(user) + 1) * sizeof(WCHAR)); free(eu); }
        if (ed) { SecureZeroMemory(ed, (EscapedLength(domain) + 1) * sizeof(WCHAR)); free(ed); }
        if (ep) { SecureZeroMemory(ep, (EscapedLength(cfg->password) + 1) * sizeof(WCHAR)); free(ep); }
        return NULL;
    }

    size_t cap = 4096 + wcslen(eu) + wcslen(ed) + wcslen(ep);
    WCHAR *xml = (WCHAR *)malloc(cap * sizeof(WCHAR));
    if (xml == NULL)
    {
        SecureZeroMemory(eu, (wcslen(eu) + 1) * sizeof(WCHAR));
        SecureZeroMemory(ed, (wcslen(ed) + 1) * sizeof(WCHAR));
        SecureZeroMemory(ep, (wcslen(ep) + 1) * sizeof(WCHAR));
        free(eu);
        free(ed);
        free(ep);
        return NULL;
    }
    xml[0] = 0;

    WkCatW(xml, cap,
        L"<?xml version=\"1.0\" ?>"
        L"<EapHostUserCredentials xmlns=\"http://www.microsoft.com/provisioning/EapHostUserCredentials\" "
        L"xmlns:eapCommon=\"http://www.microsoft.com/provisioning/EapCommon\" "
        L"xmlns:baseEap=\"http://www.microsoft.com/provisioning/BaseEapMethodUserCredentials\">"
        L"<EapMethod><eapCommon:Type>25</eapCommon:Type><eapCommon:AuthorId>0</eapCommon:AuthorId></EapMethod>"
        L"<Credentials xmlns:eapUser=\"http://www.microsoft.com/provisioning/EapUserPropertiesV1\" "
        L"xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" "
        L"xmlns:baseEap=\"http://www.microsoft.com/provisioning/BaseEapUserPropertiesV1\" "
        L"xmlns:MsPeap=\"http://www.microsoft.com/provisioning/MsPeapUserPropertiesV1\" "
        L"xmlns:MsChapV2=\"http://www.microsoft.com/provisioning/MsChapV2UserPropertiesV1\">"
        L"<baseEap:Eap><baseEap:Type>25</baseEap:Type><MsPeap:EapType>");
    WkCatW(xml, cap, L"<MsPeap:RoutingIdentity>");
    WkCatW(xml, cap, eu);
    WkCatW(xml, cap,
        L"</MsPeap:RoutingIdentity>"
        L"<baseEap:Eap><baseEap:Type>26</baseEap:Type><MsChapV2:EapType>"
        L"<MsChapV2:Username>");
    WkCatW(xml, cap, eu);
    WkCatW(xml, cap, L"</MsChapV2:Username><MsChapV2:Password>");
    WkCatW(xml, cap, ep);
    WkCatW(xml, cap, L"</MsChapV2:Password>");
    if (domain[0] != 0)
    {
        WkCatW(xml, cap, L"<MsChapV2:LogonDomain>");
        WkCatW(xml, cap, ed);
        WkCatW(xml, cap, L"</MsChapV2:LogonDomain>");
    }
    WkCatW(xml, cap,
        L"</MsChapV2:EapType></baseEap:Eap></MsPeap:EapType></baseEap:Eap>"
        L"</Credentials></EapHostUserCredentials>");

    SecureZeroMemory(eu, (wcslen(eu) + 1) * sizeof(WCHAR));
    SecureZeroMemory(ed, (wcslen(ed) + 1) * sizeof(WCHAR));
    SecureZeroMemory(ep, (wcslen(ep) + 1) * sizeof(WCHAR));
    free(eu);
    free(ed);
    free(ep);

    if (wcslen(xml) + 1 >= cap)
    {
        SecureZeroMemory(xml, cap * sizeof(WCHAR));
        free(xml);
        return NULL;
    }
    return xml;
}

static DWORD SetEapCredentials(HANDLE client, const GUID *guid, const WkConfig *cfg)
{
    WCHAR *xml = BuildEapXml(cfg);
    if (xml == NULL)
    {
        return ERROR_OUTOFMEMORY;
    }
    DWORD rc = WlanSetProfileEapXmlUserData(
        client,
        guid,
        cfg->ssid,
        WLAN_SET_EAPHOST_DATA_ALL_USERS,
        xml,
        NULL);
    if (rc != ERROR_SUCCESS)
    {
        rc = WlanSetProfileEapXmlUserData(client, guid, cfg->ssid, 0, xml, NULL);
    }
    SecureZeroMemory(xml, (wcslen(xml) + 1) * sizeof(WCHAR));
    free(xml);
    return rc;
}

BOOL WlanTrySetCredentials(const WkConfig *cfg, WCHAR *err, size_t errCap)
{
    if (err != NULL && errCap > 0) err[0] = 0;
    HANDLE client = NULL;
    GUID guid;
    if (!OpenFirstInterface(&client, &guid, err, errCap))
    {
        return FALSE;
    }

    DWORD rc = CheckProfile(client, &guid, cfg->ssid, NULL, err, errCap);
    if (rc == ERROR_SUCCESS)
    {
        rc = SetEapCredentials(client, &guid, cfg);
        if (rc != ERROR_SUCCESS)
        {
            WCHAR e[160];
            DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
            WkPrintf(err, errCap, WkStr(S_WLAN_ERR_SET_CREDS_FMT), e);
        }
    }
    WlanCloseHandle(client, NULL);
    return rc == ERROR_SUCCESS;
}

static BOOL SsidMatchesEntry(const WLAN_AVAILABLE_NETWORK *entry, const WCHAR *ssid)
{
    if (entry->strProfileName[0] != 0 && wcscmp(entry->strProfileName, ssid) == 0)
    {
        return TRUE;
    }
    if (entry->dot11Ssid.uSSIDLength == 0 || entry->dot11Ssid.uSSIDLength > 32)
    {
        return FALSE;
    }
    WCHAR decoded[WK_MAX_SSID];
    if (!SsidBytesToWide(entry->dot11Ssid.ucSSID, entry->dot11Ssid.uSSIDLength, decoded, WK_ARRAY_LEN(decoded)))
    {
        return FALSE;
    }
    return wcscmp(decoded, ssid) == 0;
}

static BOOL QueryTargetSignal(HANDLE client, const GUID *guid, const WCHAR *ssid, BOOL *outHasSignal)
{
    *outHasSignal = FALSE;
    PWLAN_AVAILABLE_NETWORK_LIST available = NULL;
    DWORD rc = WlanGetAvailableNetworkList(
        client,
        guid,
        3,
        NULL,
        &available);
    if (rc != ERROR_SUCCESS || available == NULL)
    {
        if (available != NULL) WlanFreeMemory(available);
        return FALSE;
    }
    for (DWORD i = 0; i < available->dwNumberOfItems; i++)
    {
        const WLAN_AVAILABLE_NETWORK *entry = &available->Network[i];
        if (SsidMatchesEntry(entry, ssid) && entry->wlanSignalQuality > 0)
        {
            *outHasSignal = TRUE;
            break;
        }
    }
    WlanFreeMemory(available);
    return TRUE;
}

static BOOL InterfaceUsesProfile(HANDLE client, const GUID *guid, const WCHAR *ssid)
{
    PWLAN_CONNECTION_ATTRIBUTES attrs = NULL;
    DWORD size = 0;
    DWORD rc = WlanQueryInterface(
        client,
        guid,
        wlan_intf_opcode_current_connection,
        NULL,
        &size,
        (PVOID *)&attrs,
        NULL);
    BOOL match = FALSE;
    if (rc == ERROR_SUCCESS && attrs != NULL && size >= sizeof(WLAN_CONNECTION_ATTRIBUTES))
    {
        if (attrs->isState != wlan_interface_state_disconnected &&
            attrs->strProfileName[0] != 0 &&
            wcscmp(attrs->strProfileName, ssid) == 0)
        {
            match = TRUE;
        }
    }
    if (attrs != NULL) WlanFreeMemory(attrs);
    return match;
}

static BOOL TargetInRange(HANDLE client, const GUID *guid, const WCHAR *ssid)
{
    if (InterfaceUsesProfile(client, guid, ssid))
    {
        return TRUE;
    }

    BOOL hasSignal = FALSE;
    if (!QueryTargetSignal(client, guid, ssid, &hasSignal))
    {
        return TRUE;
    }
    if (hasSignal)
    {
        return TRUE;
    }

    DWORD scanRc = WlanScan(client, guid, NULL, NULL, NULL);
    if (scanRc != ERROR_SUCCESS)
    {
        return FALSE;
    }
    Sleep(2500);
    if (!QueryTargetSignal(client, guid, ssid, &hasSignal))
    {
        return TRUE;
    }
    return hasSignal;
}

WkReconnectResult WlanTryReconnect(const WkConfig *cfg, WCHAR *err, size_t errCap)
{
    if (err != NULL && errCap > 0) err[0] = 0;
    HANDLE client = NULL;
    GUID guid;
    if (!OpenFirstInterface(&client, &guid, err, errCap))
    {
        return WK_RECONNECT_FAILED;
    }

    BOOL nonBroadcast = FALSE;
    DWORD rc = CheckProfile(client, &guid, cfg->ssid, &nonBroadcast, err, errCap);
    if (rc != ERROR_SUCCESS)
    {
        WlanCloseHandle(client, NULL);
        return WK_RECONNECT_FAILED;
    }

    if (!nonBroadcast && !TargetInRange(client, &guid, cfg->ssid))
    {
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_NO_SIGNAL_FMT), cfg->ssid);
        WlanCloseHandle(client, NULL);
        return WK_RECONNECT_NO_SIGNAL;
    }

    rc = SetEapCredentials(client, &guid, cfg);
    if (rc != ERROR_SUCCESS)
    {
        WCHAR e[160];
        DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_SET_CREDS_FMT), e);
        WlanCloseHandle(client, NULL);
        return WK_RECONNECT_FAILED;
    }

    DWORD disconnectRc = WlanDisconnect(client, &guid, NULL);
    if (disconnectRc == ERROR_SUCCESS)
    {
        Sleep(250);
    }

    WLAN_CONNECTION_PARAMETERS params;
    ZeroMemory(&params, sizeof(params));
    params.wlanConnectionMode = wlan_connection_mode_profile;
    params.strProfile = cfg->ssid;
    params.dot11BssType = dot11_BSS_type_infrastructure;
    params.dwFlags = 0;

    rc = WlanConnect(client, &guid, &params, NULL);
    WlanCloseHandle(client, NULL);
    if (rc != ERROR_SUCCESS)
    {
        WCHAR e[160];
        DescribeWlanError(rc, e, WK_ARRAY_LEN(e));
        WkPrintf(err, errCap, WkStr(S_WLAN_ERR_CONNECT_FMT), e);
        return WK_RECONNECT_FAILED;
    }
    return WK_RECONNECT_STARTED;
}

const WCHAR *WlanAuthText(BOOL security, int auth)
{
    if (!security) return WkStr(S_AUTH_OPEN);
    switch (auth)
    {
        case 6: return WkStr(S_AUTH_WPA2_ENT);
        case 8:
        case 11: return WkStr(S_AUTH_WPA3_ENT);
        case 3: return WkStr(S_AUTH_WPA);
        case 4: return WkStr(S_AUTH_WPA_PERSONAL);
        case 7: return WkStr(S_AUTH_WPA2_PERSONAL);
        case 9: return WkStr(S_AUTH_WPA3_PERSONAL);
        case 10: return WkStr(S_AUTH_OWE);
        default: return WkStr(S_AUTH_ENCRYPTED);
    }
}

static BOOL SsidBytesToWide(const UCHAR *bytes, ULONG len, WCHAR *out, size_t cap)
{
    out[0] = 0;
    if (bytes == NULL || len == 0 || len > 32) return FALSE;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (LPCCH)bytes, (int)len, out, (int)cap - 1);
    if (n <= 0)
    {
        n = MultiByteToWideChar(CP_ACP, 0, (LPCCH)bytes, (int)len, out, (int)cap - 1);
    }
    if (n <= 0)
    {
        out[0] = 0;
        return FALSE;
    }
    out[n] = 0;
    return TRUE;
}

static int __cdecl CompareNetworks(const void *a, const void *b)
{
    const WkNetwork *na = (const WkNetwork *)a;
    const WkNetwork *nb = (const WkNetwork *)b;
    if (na->signal != nb->signal)
    {
        return (nb->signal > na->signal) ? 1 : -1;
    }
    return wcscmp(na->ssid, nb->ssid);
}

static WkNetwork *FindOrAddNetwork(WkNetwork *out, int *count, int maxCount, const WCHAR *ssid)
{
    for (int i = 0; i < *count; i++)
    {
        if (wcscmp(out[i].ssid, ssid) == 0)
        {
            return &out[i];
        }
    }
    if (*count >= maxCount) return NULL;
    WkNetwork *n = &out[(*count)++];
    ZeroMemory(n, sizeof(*n));
    WkCopyW(n->ssid, WK_ARRAY_LEN(n->ssid), ssid);
    n->signal = -1;
    return n;
}

int WlanGetNetworks(WkNetwork *out, int maxCount, BOOL scan, WCHAR *err, size_t errCap)
{
    if (err != NULL && errCap > 0) err[0] = 0;
    if (out == NULL || maxCount <= 0) return -1;

    HANDLE client = NULL;
    GUID guid;
    if (!OpenFirstInterface(&client, &guid, err, errCap))
    {
        return -1;
    }

    if (scan)
    {
        DWORD scanRc = WlanScan(client, &guid, NULL, NULL, NULL);
        if (scanRc == ERROR_SUCCESS)
        {
            Sleep(2500);
        }
    }

    int count = 0;
    WCHAR *savedNames = NULL;
    int savedCount = 0;

    PWLAN_PROFILE_INFO_LIST profiles = NULL;
    DWORD rc = WlanGetProfileList(client, &guid, NULL, &profiles);
    if (rc == ERROR_SUCCESS && profiles != NULL)
    {
        savedCount = (int)profiles->dwNumberOfItems;
        if (savedCount > 256) savedCount = 256;
        if (savedCount > 0)
        {
            savedNames = (WCHAR *)calloc((size_t)savedCount, 257 * sizeof(WCHAR));
            if (savedNames != NULL)
            {
                for (int i = 0; i < savedCount; i++)
                {
                    WkCopyW(savedNames + (size_t)i * 257, 257, profiles->ProfileInfo[i].strProfileName);
                }
            }
            else
            {
                savedCount = 0;
            }
        }
        WlanFreeMemory(profiles);
    }

    PWLAN_AVAILABLE_NETWORK_LIST available = NULL;
    rc = WlanGetAvailableNetworkList(client, &guid, 3, NULL, &available);
    if (rc == ERROR_SUCCESS && available != NULL)
    {
        for (DWORD i = 0; i < available->dwNumberOfItems; i++)
        {
            const WLAN_AVAILABLE_NETWORK *an = &available->Network[i];
            if (an->dot11Ssid.uSSIDLength == 0 || an->dot11Ssid.uSSIDLength > 32)
            {
                continue;
            }
            WCHAR ssid[WK_MAX_SSID];
            if (!SsidBytesToWide(an->dot11Ssid.ucSSID, an->dot11Ssid.uSSIDLength, ssid, WK_ARRAY_LEN(ssid)))
            {
                continue;
            }
            BOOL saved = an->strProfileName[0] != 0;
            if (!saved && savedNames != NULL)
            {
                for (int s = 0; s < savedCount; s++)
                {
                    if (wcscmp(savedNames + (size_t)s * 257, ssid) == 0)
                    {
                        saved = TRUE;
                        break;
                    }
                }
            }
            WkNetwork *n = FindOrAddNetwork(out, &count, maxCount, ssid);
            if (n == NULL) continue;
            int signal = (int)an->wlanSignalQuality;
            if (n->signal < 0 || signal > n->signal)
            {
                n->signal = signal;
                n->security = an->bSecurityEnabled ? TRUE : FALSE;
                n->auth = (int)an->dot11DefaultAuthAlgorithm;
            }
            if (saved) n->saved = TRUE;
        }
        WlanFreeMemory(available);
    }

    if (savedNames != NULL)
    {
        for (int s = 0; s < savedCount; s++)
        {
            const WCHAR *name = savedNames + (size_t)s * 257;
            if (name[0] == 0) continue;
            WkNetwork *n = FindOrAddNetwork(out, &count, maxCount, name);
            if (n != NULL)
            {
                n->saved = TRUE;
                n->security = TRUE;
            }
        }
        free(savedNames);
    }

    qsort(out, (size_t)count, sizeof(WkNetwork), CompareNetworks);

    for (int i = 0; i < count; i++)
    {
        WkNetwork *n = &out[i];
        if (n->signal < 0)
        {
            WkPrintf(n->display, WK_ARRAY_LEN(n->display), WkStr(S_NET_NOT_VISIBLE_FMT), n->ssid);
        }
        else
        {
            WkPrintf(
                n->display,
                WK_ARRAY_LEN(n->display),
                WkStr(S_NET_DISPLAY_FMT),
                n->ssid,
                n->signal,
                WlanAuthText(n->security, n->auth),
                n->saved ? WkStr(S_NET_SAVED) : WkStr(S_NET_NOT_SAVED));
        }
    }

    WlanCloseHandle(client, NULL);
    return count;
}
