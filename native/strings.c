#include "wk.h"

static int g_language = 0; /* 0 = zh-CN, 1 = en-US */

static const WCHAR *kChinese[] = {
#define WK_STR_ZH(id, zh, en) zh,
    WK_STRINGS(WK_STR_ZH)
#undef WK_STR_ZH
};

static const WCHAR *kEnglish[] = {
#define WK_STR_EN(id, zh, en) en,
    WK_STRINGS(WK_STR_EN)
#undef WK_STR_EN
};

static int SystemLanguage(void)
{
    LANGID id = GetUserDefaultUILanguage();
    return ((id & 0x03FF) == 0x0004) ? 0 : 1;
}

void WkSetLanguage(const WCHAR *setting)
{
    if (setting != NULL && wcscmp(setting, L"zh-CN") == 0)
    {
        g_language = 0;
    }
    else if (setting != NULL && wcscmp(setting, L"en-US") == 0)
    {
        g_language = 1;
    }
    else
    {
        g_language = SystemLanguage();
    }
}

const WCHAR *WkStr(WkStrId id)
{
    if (id < 0 || id >= WK_S_COUNT)
    {
        return L"";
    }
    return (g_language == 0) ? kChinese[id] : kEnglish[id];
}

const WCHAR *WkLanguageSettingFromIndex(int index)
{
    switch (index)
    {
        case 1: return L"zh-CN";
        case 2: return L"en-US";
        default: return L"auto";
    }
}

int WkLanguageIndexFromSetting(const WCHAR *setting)
{
    if (setting == NULL) return 0;
    if (wcscmp(setting, L"zh-CN") == 0) return 1;
    if (wcscmp(setting, L"en-US") == 0) return 2;
    return 0;
}
