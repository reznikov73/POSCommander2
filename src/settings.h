// Настройки в INI рядом с exe: окно, панели, вкладки, сортировка.
#pragma once

#include "common.h"

#include "ftp.h"

#include <string>
#include <vector>

struct Settings {
    int x = 0, y = 0, w = 1180, h = 760;
    bool hasPosition = false;
    bool maximized = false;

    int splitPercent = 50;
    bool showHidden = true;
    int uiFontPt = 9;                    // размер шрифта интерфейса
    bool syntaxHighlight = true;         // подсветка синтаксиса в просмотрщике
    std::vector<std::wstring> toolbarItems;   // состав тулбара (имена из каталога), пусто = по умолчанию
    int colWidth[4] = {240, 70, 100, 120};   // Имя, Тип, Размер, Дата
    int sortColumn = 0;
    bool sortReverse = false;

    std::vector<std::wstring> leftTabs, rightTabs;
    std::vector<std::wstring> leftTabNames, rightTabNames;   // пользовательские подписи вкладок
    std::vector<int> leftTabLocks, rightTabLocks;            // 1 — вкладка заблокирована
    std::vector<std::wstring> bookmarks;
    int leftActive = 0, rightActive = 0;
    int activeSide = 0;                                      // какая панель активна при запуске
    int leftCursor = 0, rightCursor = 0;                     // позиция курсора в панели
    std::vector<std::wstring> maskHistory;                   // последние маски файлов (общие, до 8)
    std::wstring leftMask = L"*.*", rightMask = L"*.*";      // текущие маски панелей
    std::vector<std::wstring> commandHistory;                // история командной строки (до 64)
    bool promptEnglishLayout = true;

    // ИИ для командной строки: «?фраза» → команда, которая только вставляется в строку.
    // Ключ в памяти открытый, в INI — DPAPI (base64), см. ai.cpp.
    bool aiEnabled = false;
    std::wstring aiProvider = L"gigachat";      // gigachat | openai
    std::wstring aiBaseUrl;                     // пусто — адрес по умолчанию для провайдера
    std::wstring aiModel = L"GigaChat";
    std::wstring aiScope = L"GIGACHAT_API_PERS";
    std::wstring aiKey;
    int aiTimeoutSec = 25;                         // вход в строку из панелей — английская раскладка

    // Сохранённые FTP-профили (пароль в памяти, в INI — обфусцированный).
    std::vector<FtpSite> ftpSites;
};

Settings& GetSettings();
void LoadSettings();
void SaveSettings();
std::wstring SettingsFilePath();
