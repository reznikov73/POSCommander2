// Окно настроек: несколько практичных параметров, которые раньше правились только в INI.
#include "prefs.h"

#include "ai.h"
#include "settings.h"
#include "util.h"

#include <commctrl.h>

#include <string>

namespace {

const wchar_t* kPrefsClass = L"POSPrefs2";
const int kFontId = 800;
const int kHiddenId = 801;
const int kSyntaxId = 802;
const int kResetId = 803;
const int kPromptLangId = 804;

// Блок ИИ.
const int kAiEnabledId = 820;
const int kAiProviderId = 821;
const int kAiModelId = 822;
const int kAiScopeId = 823;
const int kAiBaseUrlId = 824;
const int kAiKeyId = 825;
const int kAiCheckId = 826;
const int kAiStatusId = 827;
const int kAiHintId = 828;
const int kAiProviderLabelId = 830;
const int kAiModelLabelId = 831;
const int kAiScopeLabelId = 832;
const int kAiBaseUrlLabelId = 833;
const int kAiKeyLabelId = 834;
const int kAiHeadingId = 835;

struct PrefsState {
    HWND hwnd = nullptr;
    HWND fontBox = nullptr;
    HWND hidden = nullptr;
    HWND syntax = nullptr;
    HWND promptLang = nullptr;
    HWND hint = nullptr;
    HWND aiEnabled = nullptr;
    HWND aiProvider = nullptr;
    HWND aiModel = nullptr;
    HWND aiScope = nullptr;
    HWND aiBaseUrl = nullptr;
    HWND aiKey = nullptr;
    HWND aiCheck = nullptr;
    HWND aiStatus = nullptr;
    HWND aiHint = nullptr;
    // Статус последней проверки: 0 не проверяли, 1 готов, 2 ошибка.
    int aiState = 0;
    std::wstring aiReason;
    Settings before;          // отмена возвращает настройки как были
    bool done = false;
    bool ok = false;
};

PrefsState g_prefs;

const int kLabelW = 200;
const int kRowH = 26;

void Layout(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int pad = 14;
    const int labelW = kLabelW;
    const int rowH = kRowH;
    const int ctrlX = pad + labelW + 8;
    const int ctrlW = rc.right - ctrlX - pad;

    int y = pad + 4;
    MoveWindow(GetDlgItem(hwnd, 810), pad, y + 4, labelW, 20, TRUE);
    MoveWindow(g_prefs.fontBox, ctrlX, y, 90, 200, TRUE);
    y += rowH;

    MoveWindow(g_prefs.hidden, pad, y, rc.right - 2 * pad, 20, TRUE);
    y += 24;
    MoveWindow(g_prefs.syntax, pad, y, rc.right - 2 * pad, 20, TRUE);
    y += 24;
    MoveWindow(g_prefs.promptLang, pad, y, rc.right - 2 * pad, 20, TRUE);
    y += 28;
    MoveWindow(g_prefs.hint, pad, y, rc.right - 2 * pad, 34, TRUE);

    // ---- блок ИИ ----
    y += 44;
    MoveWindow(GetDlgItem(hwnd, kAiHeadingId), pad, y, rc.right - 2 * pad, 18, TRUE);
    y += 22;
    MoveWindow(g_prefs.aiEnabled, pad, y, rc.right - 2 * pad, 20, TRUE);
    y += rowH;

    struct Row { int label, ctrl; };
    const Row rows[] = {
        {kAiProviderLabelId, kAiProviderId},
        {kAiModelLabelId, kAiModelId},
        {kAiScopeLabelId, kAiScopeId},
        {kAiBaseUrlLabelId, kAiBaseUrlId},
        {kAiKeyLabelId, kAiKeyId},
    };
    for (const Row& row : rows) {
        MoveWindow(GetDlgItem(hwnd, row.label), pad, y + 4, labelW, 20, TRUE);
        // У COMBOBOX высота — это высота раскрытого списка, у EDIT — реальная высота рамки.
        const int h = (row.ctrl == kAiProviderId) ? 200 : rowH - 4;
        MoveWindow(GetDlgItem(hwnd, row.ctrl), ctrlX, y, ctrlW, h, TRUE);
        y += rowH;
    }

    MoveWindow(g_prefs.aiStatus, pad, y + 4, rc.right - 2 * pad - 150, 20, TRUE);
    MoveWindow(g_prefs.aiCheck, rc.right - pad - 140, y, 140, 26, TRUE);
    y += 32;
    MoveWindow(g_prefs.aiHint, pad, y, rc.right - 2 * pad, 34, TRUE);

    MoveWindow(GetDlgItem(hwnd, kResetId), pad, rc.bottom - pad - 28, 260, 28, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDOK), rc.right - pad - 110, rc.bottom - pad - 28, 110, 28, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDCANCEL), rc.right - pad - 230, rc.bottom - pad - 28, 110, 28, TRUE);
}

// Поля диалога → настройки (без сохранения в INI: это делает вызывающий).
void ReadFields(Settings& s) {
    s.uiFontPt = 8 + (int)SendMessageW(g_prefs.fontBox, CB_GETCURSEL, 0, 0);
    if (s.uiFontPt < 8 || s.uiFontPt > 14) s.uiFontPt = 9;
    s.showHidden = SendMessageW(g_prefs.hidden, BM_GETCHECK, 0, 0) == BST_CHECKED;
    s.syntaxHighlight = SendMessageW(g_prefs.syntax, BM_GETCHECK, 0, 0) == BST_CHECKED;
    s.promptEnglishLayout = SendMessageW(g_prefs.promptLang, BM_GETCHECK, 0, 0) == BST_CHECKED;

    s.aiEnabled = SendMessageW(g_prefs.aiEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const int provider = (int)SendMessageW(g_prefs.aiProvider, CB_GETCURSEL, 0, 0);
    s.aiProvider = provider == 1 ? L"openai" : L"gigachat";

    auto text = [](HWND edit) {
        wchar_t buf[1024]{};
        GetWindowTextW(edit, buf, 1024);
        return Trim(buf);
    };
    s.aiModel = text(g_prefs.aiModel);
    if (s.aiModel.empty()) s.aiModel = L"GigaChat";
    s.aiScope = text(g_prefs.aiScope);
    if (s.aiScope.empty()) s.aiScope = L"GIGACHAT_API_PERS";
    s.aiBaseUrl = text(g_prefs.aiBaseUrl);
    s.aiKey = text(g_prefs.aiKey);
}

void SetAiStatus(const std::wstring& text, int state) {
    g_prefs.aiState = state;
    const std::wstring shown = (state == 1 ? L"● " : (state == 2 ? L"● " : L"● ")) + text;
    SetWindowTextW(g_prefs.aiStatus, shown.c_str());
    InvalidateRect(g_prefs.aiStatus, nullptr, TRUE);
}

// Поля ИИ доступны, только когда ИИ включён; Scope нужен лишь GigaChat.
void UpdateAiEnabledState() {
    const BOOL on = SendMessageW(g_prefs.aiEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
    for (HWND h : {g_prefs.aiProvider, g_prefs.aiModel, g_prefs.aiBaseUrl, g_prefs.aiKey, g_prefs.aiCheck}) {
        EnableWindow(h, on);
    }
    const BOOL gigachat = SendMessageW(g_prefs.aiProvider, CB_GETCURSEL, 0, 0) == 0;
    EnableWindow(g_prefs.aiScope, on && gigachat);
    if (!on) SetAiStatus(L"ИИ выключен: строка с «?» работает как обычная команда", 0);
}

LRESULT CALLBACK PrefsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_prefs.hwnd = hwnd;
            g_prefs.before = GetSettings();
            const HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            HWND label = CreateWindowExW(0, L"STATIC", L"Шрифт интерфейса, пт:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                         0, 0, 10, 10, hwnd, (HMENU)810, nullptr, nullptr);
            g_prefs.fontBox = CreateWindowExW(0, L"COMBOBOX", L"",
                                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                              0, 0, 10, 10, hwnd, (HMENU)kFontId, nullptr, nullptr);
            for (int pt = 8; pt <= 14; ++pt) {
                wchar_t buf[16]{};
                swprintf(buf, 16, L"%d", pt);
                SendMessageW(g_prefs.fontBox, CB_ADDSTRING, 0, (LPARAM)buf);
            }

            g_prefs.hidden = CreateWindowExW(0, L"BUTTON", L"Показывать скрытые и системные файлы",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10, hwnd,
                                            (HMENU)kHiddenId, nullptr, nullptr);
            g_prefs.syntax = CreateWindowExW(0, L"BUTTON", L"Подсветка синтаксиса в просмотрщике",
                                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10, hwnd,
                                             (HMENU)kSyntaxId, nullptr, nullptr);
            g_prefs.promptLang = CreateWindowExW(0, L"BUTTON",
                                                L"Переключать раскладку на английскую при входе в командную строку",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10,
                                                hwnd, (HMENU)kPromptLangId, nullptr, nullptr);
            g_prefs.hint = CreateWindowExW(0, L"STATIC",
                                           L"Подсветку можно временно выключить в просмотрщике клавишей C.",
                                           WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10, hwnd, (HMENU)811, nullptr,
                                           nullptr);

            // ---- ИИ ----
            HWND aiHeading = CreateWindowExW(0, L"STATIC", L"ИИ в командной строке: «?фраза» + Enter",
                                             WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10, hwnd,
                                             (HMENU)kAiHeadingId, nullptr, nullptr);
            g_prefs.aiEnabled = CreateWindowExW(0, L"BUTTON", L"Включить ИИ (подсказывает команду, но не выполняет её)",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10,
                                                hwnd, (HMENU)kAiEnabledId, nullptr, nullptr);

            const wchar_t* labels[] = {L"Провайдер:", L"Модель:", L"Scope (только GigaChat):",
                                       L"Адрес сервиса (пусто — по умолчанию):", L"Ключ авторизации:"};
            const int labelIds[] = {kAiProviderLabelId, kAiModelLabelId, kAiScopeLabelId, kAiBaseUrlLabelId,
                                    kAiKeyLabelId};
            HWND labelControls[5]{};
            for (int i = 0; i < 5; ++i) {
                labelControls[i] = CreateWindowExW(0, L"STATIC", labels[i], WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0,
                                                   10, 10, hwnd, (HMENU)(INT_PTR)labelIds[i], nullptr, nullptr);
            }

            g_prefs.aiProvider = CreateWindowExW(0, L"COMBOBOX", L"",
                                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                                 0, 0, 10, 10, hwnd, (HMENU)kAiProviderId, nullptr, nullptr);
            SendMessageW(g_prefs.aiProvider, CB_ADDSTRING, 0, (LPARAM)L"GigaChat (Сбер)");
            SendMessageW(g_prefs.aiProvider, CB_ADDSTRING, 0, (LPARAM)L"OpenAI-совместимый (Ollama, llama.cpp)");

            g_prefs.aiModel = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10,
                                              hwnd, (HMENU)kAiModelId, nullptr, nullptr);
            g_prefs.aiScope = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10,
                                              hwnd, (HMENU)kAiScopeId, nullptr, nullptr);
            g_prefs.aiBaseUrl = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10,
                                                hwnd, (HMENU)kAiBaseUrlId, nullptr, nullptr);
            g_prefs.aiKey = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD, 0, 0,
                                            10, 10, hwnd, (HMENU)kAiKeyId, nullptr, nullptr);

            g_prefs.aiStatus = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
                                               0, 0, 10, 10, hwnd, (HMENU)kAiStatusId, nullptr, nullptr);
            g_prefs.aiCheck = CreateWindowExW(0, L"BUTTON", L"Проверить ИИ",
                                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10, 10, hwnd,
                                              (HMENU)kAiCheckId, nullptr, nullptr);
            g_prefs.aiHint = CreateWindowExW(0, L"STATIC",
                                             L"Ключ хранится в PosFiles.ini зашифрованным (DPAPI). "
                                             L"GigaChat: ключ из личного кабинета, блок [AI] Provider=gigachat.",
                                             WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10, hwnd,
                                             (HMENU)kAiHintId, nullptr, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Сбросить размеры окон", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                            0, 0, 10, 10, hwnd, (HMENU)kResetId, nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Сохранить", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0,
                            10, 10, hwnd, (HMENU)IDOK, nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Отмена", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10, 10,
                            hwnd, (HMENU)IDCANCEL, nullptr, nullptr);

            for (HWND h : {label, g_prefs.fontBox, g_prefs.hidden, g_prefs.syntax, g_prefs.promptLang,
                           g_prefs.hint, GetDlgItem(hwnd, kResetId), GetDlgItem(hwnd, IDOK),
                           GetDlgItem(hwnd, IDCANCEL), aiHeading, g_prefs.aiEnabled, g_prefs.aiProvider,
                           g_prefs.aiModel, g_prefs.aiScope, g_prefs.aiBaseUrl, g_prefs.aiKey, g_prefs.aiStatus,
                           g_prefs.aiCheck, g_prefs.aiHint, labelControls[0], labelControls[1], labelControls[2],
                           labelControls[3], labelControls[4]}) {
                SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
            }

            // Текущие значения
            const Settings& st = GetSettings();
            const int index = st.uiFontPt - 8;
            SendMessageW(g_prefs.fontBox, CB_SETCURSEL, index >= 0 && index <= 6 ? index : 1, 0);
            SendMessageW(g_prefs.hidden, BM_SETCHECK, st.showHidden ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(g_prefs.syntax, BM_SETCHECK, st.syntaxHighlight ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(g_prefs.promptLang, BM_SETCHECK, st.promptEnglishLayout ? BST_CHECKED : BST_UNCHECKED, 0);

            SendMessageW(g_prefs.aiEnabled, BM_SETCHECK, st.aiEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(g_prefs.aiProvider, CB_SETCURSEL, st.aiProvider == L"openai" ? 1 : 0, 0);
            SetWindowTextW(g_prefs.aiModel, st.aiModel.c_str());
            SetWindowTextW(g_prefs.aiScope, st.aiScope.c_str());
            SetWindowTextW(g_prefs.aiBaseUrl, st.aiBaseUrl.c_str());
            SetWindowTextW(g_prefs.aiKey, st.aiKey.c_str());
            if (st.aiEnabled) {
                g_prefs.aiState = 0;
                SetAiStatus(L"не проверяли — нажмите «Проверить ИИ»", 0);
            }
            UpdateAiEnabledState();

            Layout(hwnd);
            return 0;
        }

        case WM_SIZE:
            Layout(hwnd);
            return 0;

        case WM_CTLCOLORSTATIC: {
            // Цвет точки статуса: зелёная — готов, красная — ошибка, серая — выключен.
            HDC dc = (HDC)wp;
            HWND ctl = (HWND)lp;
            if (ctl == g_prefs.aiStatus) {
                if (g_prefs.aiState == 1) SetTextColor(dc, RGB(0x1E, 0x7D, 0x32));
                else if (g_prefs.aiState == 2) SetTextColor(dc, RGB(0xB0, 0x2A, 0x25));
                else SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            break;
        }

        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (id == kAiEnabledId && HIWORD(wp) == BN_CLICKED) {
                UpdateAiEnabledState();
                return 0;
            }
            if (id == kAiProviderId && HIWORD(wp) == CBN_SELCHANGE) {
                UpdateAiEnabledState();
                return 0;
            }
            if (id == kResetId) {
                const std::wstring ini = SettingsFilePath();
                for (const wchar_t* key : {L"X", L"Y", L"W", L"H"}) {
                    WritePrivateProfileStringW(L"Search", key, nullptr, ini.c_str());
                    WritePrivateProfileStringW(L"Lister", key, nullptr, ini.c_str());
                }
                MessageBoxW(hwnd, L"Размеры окон поиска и просмотра сброшены.", L"Настройки",
                            MB_ICONINFORMATION | MB_OK);
                return 0;
            }
            if (id == kAiCheckId) {
                // Проверяем ровно то, что сейчас в полях: на время проверки кладём их в настройки.
                Settings& live = GetSettings();
                const Settings keep = live;
                ReadFields(live);
                EnableWindow(g_prefs.aiCheck, FALSE);
                SetCursor(LoadCursorW(nullptr, IDC_WAIT));
                std::wstring reason;
                const bool ok = AiCheckReady(reason);
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                EnableWindow(g_prefs.aiCheck, TRUE);
                if (ok) {
                    SetAiStatus(L"Готов: " + reason, 1);
                } else {
                    SetAiStatus(L"Не работает: " + reason, 2);
                }
                (void)keep;   // поля остаются в g_settings: их всё равно запишет «Сохранить»
                return 0;
            }
            if (id == IDOK) {
                g_prefs.ok = true;
                g_prefs.done = true;
                return 0;
            }
            if (id == IDCANCEL) {
                g_prefs.done = true;
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            g_prefs.done = true;
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool ShowPreferences(HWND owner) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PrefsProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = kPrefsClass;
        RegisterClassExW(&wc);
        registered = true;
    }

    g_prefs = PrefsState{};

    RECT orc{};
    GetWindowRect(owner, &orc);
    const int w = 640, h = 520;
    const int x = orc.left + ((orc.right - orc.left) - w) / 2;
    const int y = orc.top + ((orc.bottom - orc.top) - h) / 2;

    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, kPrefsClass, L"Настройки",
                                WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, owner, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) return false;

    EnableWindow(owner, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (!g_prefs.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    Settings edited = GetSettings();
    if (g_prefs.ok) ReadFields(edited);

    DestroyWindow(hwnd);
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);

    if (!g_prefs.ok) {
        GetSettings() = g_prefs.before;   // «Проверить» трогала живые настройки — вернуть
        return false;
    }

    GetSettings() = edited;
    SaveSettings();
    return true;
}
