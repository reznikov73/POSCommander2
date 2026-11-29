#include "settings.h"
#include "ai.h"
#include "util.h"

namespace {

Settings g_settings;

int ReadInt(const wchar_t* section, const wchar_t* key, int fallback) {
    return (int)GetPrivateProfileIntW(section, key, fallback, SettingsFilePath().c_str());
}

void WriteInt(const wchar_t* section, const wchar_t* key, int value) {
    wchar_t buf[32]{};
    swprintf(buf, 32, L"%d", value);
    WritePrivateProfileStringW(section, key, buf, SettingsFilePath().c_str());
}

std::wstring ReadStr(const wchar_t* section, const wchar_t* key, const wchar_t* fallback = L"") {
    wchar_t buf[2048]{};
    GetPrivateProfileStringW(section, key, fallback, buf, 2048, SettingsFilePath().c_str());
    return buf;
}

void WriteStr(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(section, key, value.c_str(), SettingsFilePath().c_str());
}

std::vector<std::wstring> ReadTabs(const wchar_t* section, const wchar_t* prefix) {
    std::vector<std::wstring> tabs;
    int count = ReadInt(section, (std::wstring(prefix) + L"Count").c_str(), 0);
    if (count < 0) count = 0;
    if (count > 32) count = 32;
    for (int i = 0; i < count; ++i) {
        std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        std::wstring value = ReadStr(section, key.c_str());
        if (!value.empty()) tabs.push_back(value);
    }
    return tabs;
}

void WriteTabs(const wchar_t* section, const wchar_t* prefix, const std::vector<std::wstring>& tabs) {
    WriteInt(section, (std::wstring(prefix) + L"Count").c_str(), (int)tabs.size());
    for (size_t i = 0; i < tabs.size(); ++i) {
        std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        WriteStr(section, key.c_str(), tabs[i]);
    }
}

std::vector<std::wstring> ReadNames(const wchar_t* section, const wchar_t* prefix, size_t count) {
    std::vector<std::wstring> out;
    for (size_t i = 0; i < count; ++i) {
        const std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        out.push_back(ReadStr(section, key.c_str()));
    }
    return out;
}

void WriteNames(const wchar_t* section, const wchar_t* prefix, const std::vector<std::wstring>& values) {
    for (size_t i = 0; i < values.size(); ++i) {
        const std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        WriteStr(section, key.c_str(), values[i]);
    }
}

std::vector<int> ReadFlags(const wchar_t* section, const wchar_t* prefix, size_t count) {
    std::vector<int> out;
    for (size_t i = 0; i < count; ++i) {
        const std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        out.push_back(ReadInt(section, key.c_str(), 0));
    }
    return out;
}

void WriteFlags(const wchar_t* section, const wchar_t* prefix, const std::vector<int>& values) {
    for (size_t i = 0; i < values.size(); ++i) {
        const std::wstring key = std::wstring(prefix) + std::to_wstring(i);
        WriteInt(section, key.c_str(), values[i]);
    }
}

std::wstring FtpKey(int index, const wchar_t* field) {
    return std::to_wstring(index) + L"." + field;
}

std::wstring ReadFtpStr(int index, const wchar_t* field, const wchar_t* fallback = L"") {
    const std::wstring key = FtpKey(index, field);
    return ReadStr(L"FTP", key.c_str(), fallback);
}

int ReadFtpInt(int index, const wchar_t* field, int fallback) {
    const std::wstring key = FtpKey(index, field);
    return ReadInt(L"FTP", key.c_str(), fallback);
}

void WriteFtpStr(int index, const wchar_t* field, const std::wstring& value) {
    const std::wstring key = FtpKey(index, field);
    WriteStr(L"FTP", key.c_str(), value);
}

void WriteFtpInt(int index, const wchar_t* field, int value) {
    const std::wstring key = FtpKey(index, field);
    WriteInt(L"FTP", key.c_str(), value);
}

}  // namespace

std::wstring SettingsFilePath() {
    static std::wstring cached;
    if (!cached.empty()) return cached;

    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring path = exe;
    size_t slash = path.find_last_of(L'\\');
    if (slash != std::wstring::npos) path.resize(slash + 1);
    cached = path + L"PosFiles.ini";

    // Переезд со старых имён: при первом запуске PosFiles.ini переименовывается
    // из старого файла (позиция окна и вкладки сохраняются). Старые имена после
    // успешной миграции удаляем, чтобы не путались с новым.
    const wchar_t* legacyNames[] = {L"POS Commander.ini", L"POSCommander2.ini"};
    if (GetFileAttributesW(cached.c_str()) == INVALID_FILE_ATTRIBUTES) {
        for (const wchar_t* name : legacyNames) {
            const std::wstring legacy = path + name;
            if (GetFileAttributesW(legacy.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
            if (MoveFileW(legacy.c_str(), cached.c_str())) break;
            if (CopyFileW(legacy.c_str(), cached.c_str(), FALSE)) {
                DeleteFileW(legacy.c_str());
                break;
            }
        }
    }
    if (GetFileAttributesW(cached.c_str()) != INVALID_FILE_ATTRIBUTES) {
        for (const wchar_t* name : legacyNames) {
            const std::wstring legacy = path + name;
            if (GetFileAttributesW(legacy.c_str()) != INVALID_FILE_ATTRIBUTES) DeleteFileW(legacy.c_str());
        }
    }
    return cached;
}

Settings& GetSettings() { return g_settings; }

void LoadSettings() {
    Settings& s = g_settings;

    int px = ReadInt(L"Window", L"X", -1);
    int py = ReadInt(L"Window", L"Y", -1);
    s.w = ReadInt(L"Window", L"W", 1180);
    s.h = ReadInt(L"Window", L"H", 760);
    s.hasPosition = px >= 0 && py >= 0;
    s.x = s.hasPosition ? px : 0;
    s.y = s.hasPosition ? py : 0;
    s.maximized = ReadInt(L"Window", L"Maximized", 0) != 0;
    if (s.w < 400) s.w = 1180;
    if (s.h < 300) s.h = 760;

    s.splitPercent = ReadInt(L"Layout", L"SplitPercent", 50);
    if (s.splitPercent < 15) s.splitPercent = 15;
    if (s.splitPercent > 85) s.splitPercent = 85;

    s.showHidden = ReadInt(L"View", L"ShowHidden", 1) != 0;
    s.uiFontPt = ReadInt(L"View", L"UiFontPt", 9);
    if (s.uiFontPt < 8) s.uiFontPt = 8;
    if (s.uiFontPt > 14) s.uiFontPt = 14;
    s.syntaxHighlight = ReadInt(L"View", L"Syntax", 1) != 0;

    s.toolbarItems.clear();
    {
        const std::wstring raw = ReadStr(L"Toolbar", L"Items", L"");
        std::wstring cur;
        for (wchar_t ch : raw) {
            if (ch == L',' || ch == L';') {
                if (!Trim(cur).empty()) s.toolbarItems.push_back(Trim(cur));
                cur.clear();
            } else {
                cur += ch;
            }
        }
        if (!Trim(cur).empty()) s.toolbarItems.push_back(Trim(cur));
    }
    s.sortColumn = ReadInt(L"View", L"SortColumn", 0);
    s.sortReverse = ReadInt(L"View", L"SortReverse", 0) != 0;

    s.colWidth[0] = ReadInt(L"View", L"ColName", 240);
    s.colWidth[1] = ReadInt(L"View", L"ColType", 70);
    s.colWidth[2] = ReadInt(L"View", L"ColSize", 100);
    s.colWidth[3] = ReadInt(L"View", L"ColDate", 120);
    for (int i = 0; i < 4; ++i) {
        if (s.colWidth[i] < 40) s.colWidth[i] = 40;
        if (s.colWidth[i] > 2000) s.colWidth[i] = 2000;
    }

    s.leftTabs = ReadTabs(L"Left", L"Tab");
    s.rightTabs = ReadTabs(L"Right", L"Tab");
    s.leftActive = ReadInt(L"Left", L"Active", 0);
    s.rightActive = ReadInt(L"Right", L"Active", 0);
    s.leftCursor = ReadInt(L"Left", L"Cursor", 0);
    s.rightCursor = ReadInt(L"Right", L"Cursor", 0);
    s.leftTabNames = ReadNames(L"Left", L"TabName", s.leftTabs.size());
    s.rightTabNames = ReadNames(L"Right", L"TabName", s.rightTabs.size());
    s.leftTabLocks = ReadFlags(L"Left", L"TabLock", s.leftTabs.size());
    s.rightTabLocks = ReadFlags(L"Right", L"TabLock", s.rightTabs.size());

    s.activeSide = ReadInt(L"Layout", L"ActiveSide", 0);
    if (s.activeSide != 1) s.activeSide = 0;

    s.bookmarks = ReadTabs(L"Bookmarks", L"Path");

    s.maskHistory = ReadTabs(L"Panels", L"Mask");
    s.commandHistory = ReadTabs(L"CommandLine", L"Hist");
    s.promptEnglishLayout = ReadInt(L"CommandLine", L"EnglishLayout", 1) != 0;

    s.aiEnabled = ReadInt(L"AI", L"Enabled", 0) != 0;
    s.aiProvider = ReadStr(L"AI", L"Provider", L"gigachat");
    s.aiBaseUrl = ReadStr(L"AI", L"BaseUrl");
    s.aiModel = ReadStr(L"AI", L"Model", L"GigaChat");
    s.aiScope = ReadStr(L"AI", L"Scope", L"GIGACHAT_API_PERS");
    {
        // В INI ключ лежит зашифрованным (DPAPI). Если вписали открытым текстом —
        // принимаем как есть: при следующем сохранении он зашифруется сам.
        const std::wstring rawKey = ReadStr(L"AI", L"Key");
        s.aiKey = AiUnprotectKey(rawKey);
        if (s.aiKey.empty() && !rawKey.empty()) s.aiKey = rawKey;
    }
    s.aiTimeoutSec = ReadInt(L"AI", L"Timeout", 25);
    if (s.aiTimeoutSec < 5) s.aiTimeoutSec = 5;
    if (s.aiTimeoutSec > 120) s.aiTimeoutSec = 120;
    s.leftMask = ReadStr(L"Left", L"Mask", L"*.*");
    s.rightMask = ReadStr(L"Right", L"Mask", L"*.*");

    // Сохранённые FTP-профили. Пароль в INI обфусцирован, в памяти — обычный.
    s.ftpSites.clear();
    int ftpCount = ReadInt(L"FTP", L"Count", 0);
    if (ftpCount < 0) ftpCount = 0;
    if (ftpCount > 64) ftpCount = 64;
    for (int i = 0; i < ftpCount; ++i) {
        FtpSite site;
        site.name = ReadFtpStr(i, L"Name");
        site.host = ReadFtpStr(i, L"Host");
        site.port = ReadFtpInt(i, L"Port", 21);
        site.user = ReadFtpStr(i, L"User");
        site.password = FtpDeobfuscatePassword(ReadFtpStr(i, L"Pass"));
        site.root = ReadFtpStr(i, L"Root", L"/");
        site.passive = ReadFtpInt(i, L"Passive", 1) != 0;
        if (site.port <= 0 || site.port > 65535) site.port = 21;
        if (site.root.empty()) site.root = L"/";
        if (site.root[0] != L'/') site.root = L"/" + site.root;
        if (site.host.empty()) continue;
        s.ftpSites.push_back(site);
        FtpRememberPassword(FtpMakeUrl(site, site.root), site.password);
    }
}

void SaveSettings() {
    Settings& s = g_settings;

    WriteInt(L"Window", L"X", s.x);
    WriteInt(L"Window", L"Y", s.y);
    WriteInt(L"Window", L"W", s.w);
    WriteInt(L"Window", L"H", s.h);
    WriteInt(L"Window", L"Maximized", s.maximized ? 1 : 0);

    WriteInt(L"Layout", L"SplitPercent", s.splitPercent);

    WriteInt(L"View", L"ShowHidden", s.showHidden ? 1 : 0);
    WriteInt(L"View", L"UiFontPt", s.uiFontPt);
    WriteInt(L"View", L"Syntax", s.syntaxHighlight ? 1 : 0);

    {
        std::wstring joined;
        for (size_t i = 0; i < s.toolbarItems.size(); ++i) {
            if (i) joined += L",";
            joined += s.toolbarItems[i];
        }
        WriteStr(L"Toolbar", L"Items", joined);
    }
    WriteInt(L"View", L"SortColumn", s.sortColumn);
    WriteInt(L"View", L"SortReverse", s.sortReverse ? 1 : 0);
    WriteInt(L"View", L"ColName", s.colWidth[0]);
    WriteInt(L"View", L"ColType", s.colWidth[1]);
    WriteInt(L"View", L"ColSize", s.colWidth[2]);
    WriteInt(L"View", L"ColDate", s.colWidth[3]);

    WriteTabs(L"Left", L"Tab", s.leftTabs);
    WriteInt(L"Left", L"Active", s.leftActive);
    WriteTabs(L"Right", L"Tab", s.rightTabs);
    WriteInt(L"Right", L"Active", s.rightActive);

    WriteInt(L"Left", L"Cursor", s.leftCursor);
    WriteInt(L"Right", L"Cursor", s.rightCursor);
    WriteNames(L"Left", L"TabName", s.leftTabNames);
    WriteNames(L"Right", L"TabName", s.rightTabNames);
    WriteFlags(L"Left", L"TabLock", s.leftTabLocks);
    WriteFlags(L"Right", L"TabLock", s.rightTabLocks);
    WriteInt(L"Layout", L"ActiveSide", s.activeSide);

    WriteInt(L"Bookmarks", L"PathCount", (int)s.bookmarks.size());
    for (size_t i = 0; i < s.bookmarks.size(); ++i) {
        std::wstring key = L"Path" + std::to_wstring(i);
        WriteStr(L"Bookmarks", key.c_str(), s.bookmarks[i]);
    }

    WriteTabs(L"Panels", L"Mask", s.maskHistory);
    WriteTabs(L"CommandLine", L"Hist", s.commandHistory);
    WriteInt(L"CommandLine", L"EnglishLayout", s.promptEnglishLayout ? 1 : 0);

    WriteInt(L"AI", L"Enabled", s.aiEnabled ? 1 : 0);
    WriteStr(L"AI", L"Provider", s.aiProvider);
    WriteStr(L"AI", L"BaseUrl", s.aiBaseUrl);
    WriteStr(L"AI", L"Model", s.aiModel);
    WriteStr(L"AI", L"Scope", s.aiScope);
    WriteStr(L"AI", L"Key", AiProtectKey(s.aiKey));
    WriteInt(L"AI", L"Timeout", s.aiTimeoutSec);
    WriteStr(L"Left", L"Mask", s.leftMask);
    WriteStr(L"Right", L"Mask", s.rightMask);

    // FTP-профили: пароль обфусцирован, чтобы не читался глазами (это не шифрование).
    WriteInt(L"FTP", L"Count", (int)s.ftpSites.size());
    for (size_t i = 0; i < s.ftpSites.size(); ++i) {
        const FtpSite& site = s.ftpSites[i];
        WriteFtpStr((int)i, L"Name", site.name);
        WriteFtpStr((int)i, L"Host", site.host);
        WriteFtpInt((int)i, L"Port", site.port);
        WriteFtpStr((int)i, L"User", site.user);
        WriteFtpStr((int)i, L"Pass", FtpObfuscatePassword(site.password));
        WriteFtpStr((int)i, L"Root", site.root.empty() ? L"/" : site.root);
        WriteFtpInt((int)i, L"Passive", site.passive ? 1 : 0);
    }
}
