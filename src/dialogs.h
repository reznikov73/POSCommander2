// Диалоги: ввод строки и просмотрщик текста.
#pragma once

#include "common.h"
#include "ftp.h"

// Модальный ввод строки. Возвращает false при отмене.
// Диалог распаковки: каталог назначения и пароль (пусто — без пароля).
bool UnpackDialog(HWND owner, const std::wstring& archiveName, std::wstring& target, std::wstring& password);

bool InputBox(HWND owner, const std::wstring& title, const std::wstring& prompt, std::wstring& value,
              bool isPath);

// Параметры копирования/перемещения (F5/F6), как в TC: путь, маска, «перезаписать», «в фоне».
struct CopyMoveOptions {
    std::wstring target;
    std::wstring mask;          // пусто — все файлы
    bool overwriteAll = false;  // не спрашивать при совпадении имён
    bool background = false;    // поставить в очередь операций
};

bool CopyMoveBox(HWND owner, const std::wstring& title, const std::wstring& prompt, CopyMoveOptions& options);

// Упаковка: имя архива и выбор панели назначения (текущая или напротив).
bool PackBox(HWND owner, const std::wstring& currentDir, const std::wstring& otherDir, std::wstring& path);

// Подключение к FTP: сохранённые профили, адрес, порт, логин, пароль, пассивный режим.
struct FtpConnectOptions {
    FtpSite site;
    bool saveSite = false;
};

bool FtpConnectBox(HWND owner, FtpConnectOptions& options, const std::vector<FtpSite>& sites);

// Окно прогресса FTP-передачи. Одно на приложение; Update возвращает false при отмене.
void FtpProgressOpen(HWND owner, const std::wstring& title, const std::wstring& target = L"");
// filesDone < 0 — счётчик файлов не показывать; bytesDone — всего скопировано.
bool FtpProgressUpdate(const std::wstring& file, ULONGLONG done, ULONGLONG total,
                       int filesDone = -1, ULONGLONG bytesDone = 0);
void FtpProgressClose();

// Просмотр файла (F3) в отдельном окне.
// siblings — файлы панели для N/P и Alt+←/→ (пусто — переходы недоступны).
void ShowLister(HWND owner, const std::wstring& path, const std::vector<std::wstring>& siblings = {});

// Закрыть окно просмотрщика, если оно открыто (вызывается при выходе из приложения).
void CloseLister();

// Регрессия Markdown-таблиц: стримит RTF в RichEdit и проверяет, что пара
// «таблица 2 колонки → таблица 3 колонки» принимается целиком.
bool MarkdownTableRtfSelfTest(std::wstring& detail);

// Поиск по истории команд (Ctrl+R в командной строке): живой фильтр, Enter —
// вставить выбранную строку. Возвращает false при отмене.
bool CommandHistorySearch(HWND owner, const std::vector<std::wstring>& history, std::wstring& chosen);

// Палитра команд (Ctrl+P): действия приложения, его история команд и программы из PATH.
struct PaletteEntry {
    int command = 0;          // >0 — команда приложения (IDM_*)
    std::wstring title;       // что показываем
    std::wstring keys;        // подпись справа (клавиши / источник)
    std::wstring run;         // не пусто — выполнить как команду (PATH, история)
    std::wstring insert;      // не пусто — вставить в командную строку (cd, z)

    PaletteEntry() = default;
    PaletteEntry(int cmd, std::wstring name, std::wstring hint)
        : command(cmd), title(std::move(name)), keys(std::move(hint)) {}
};
// Возвращает индекс выбранного элемента в items.
bool CommandPalette(HWND owner, const std::vector<PaletteEntry>& items, int& index);

// «О программе»: версия, разработчик и контакты (ссылки кликабельны).
void ShowAbout(HWND owner);