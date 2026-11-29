// ИИ для командной строки: WinHTTP-запрос к GigaChat или OpenAI-совместимому серверу.
// Пароль/ключ в INI шифруется DPAPI — открытым текстом не лежит.
#include "ai.h"

#include "settings.h"
#include "util.h"

#include <winhttp.h>

#include <windows.h>
#include <wincrypt.h>

#include <chrono>
#include <cstring>
#include <cwchar>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace {

std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return {};
    std::string out((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), out.data(), need, nullptr, nullptr);
    return out;
}

std::wstring FromUtf8(const std::string& text) {
    if (text.empty()) return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    if (need <= 0) return {};
    std::wstring out((size_t)need, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), need);
    return out;
}

std::string Base64(const std::vector<BYTE>& data) {
    DWORD len = 0;
    if (!CryptBinaryToStringA(data.data(), (DWORD)data.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &len))
        return {};
    std::string out(len, '\0');
    if (!CryptBinaryToStringA(data.data(), (DWORD)data.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &len))
        return {};
    out.resize(len);
    return out;
}

bool UnBase64(const std::string& text, std::vector<BYTE>& out) {
    DWORD len = 0;
    if (!CryptStringToBinaryA(text.c_str(), (DWORD)text.size(), CRYPT_STRING_BASE64, nullptr, &len, nullptr, nullptr))
        return false;
    out.assign(len, 0);
    if (!CryptStringToBinaryA(text.c_str(), (DWORD)text.size(), CRYPT_STRING_BASE64, out.data(), &len, nullptr, nullptr))
        return false;
    out.resize(len);
    return true;
}

// ---------- HTTP через WinHTTP ----------

namespace {

// Коды WinHTTP, на которых уже спотыкались: без пояснения «код 12044» ничего не говорит.
std::wstring HttpErrorHint(DWORD code) {
    switch (code) {
        case 12002: return L": таймаут ожидания";
        case 12007: return L": имя сервера не разрешилось (DNS)";
        case 12029: return L": нет связи с сервером (сеть, порт или прокси)";
        case 12044: return L": WinHTTP пытался подставить клиентский сертификат";
        case 12175: return L": не проверена цепочка сертификата сервера";
        default: return L"";
    }
}

}  // namespace

bool HttpPost(const std::wstring& url, const std::wstring& headers, const std::string& body, int timeoutSec,
              std::string& response, int& status, std::wstring& error) {
    response.clear();
    status = 0;

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[4096]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
        error = L"Некорректный адрес сервиса: " + url;
        return false;
    }
    const bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;

    HINTERNET session = WinHttpOpen(L"PosFiles/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        error = L"WinHTTP: не удалось открыть сессию";
        return false;
    }
    // Системный прокси уважаем, но локальные адреса (127.0.0.1, localhost) — напрямую:
    // иначе запрос к локальной модели уходит в прокси и падает с 12029.
    WINHTTP_PROXY_INFO proxy{};
    proxy.dwAccessType = WINHTTP_ACCESS_TYPE_DEFAULT_PROXY;
    proxy.lpszProxy = nullptr;
    proxy.lpszProxyBypass = const_cast<LPWSTR>(L"<local>");
    WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &proxy, sizeof(proxy));

    WinHttpSetTimeouts(session, 5000, 5000, timeoutSec * 1000, timeoutSec * 1000);

    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) {
        error = L"Не удалось подключиться к " + std::wstring(host) + L":" + std::to_wstring(uc.nPort);
        WinHttpCloseHandle(session);
        return false;
    }

    HINTERNET request = WinHttpOpenRequest(connect, L"POST", path, nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
    if (!request) {
        error = L"WinHTTP: не удалось создать запрос";
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    // Клиентский сертификат нам не нужен ни одному провайдеру, а WinHTTP по умолчанию берёт
    // его из личного хранилища и падает на проверке отзыва — GigaChat отвечал 12044 ещё до
    // отправки запроса. WINHTTP_NO_CLIENT_CERT_CONTEXT говорит «сертификат не отправлять».
    if (secure) {
        WinHttpSetOption(request, WINHTTP_OPTION_CLIENT_CERT_CONTEXT, WINHTTP_NO_CLIENT_CERT_CONTEXT, 0);
    }

    bool ok = false;
    if (!WinHttpSendRequest(request, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                            headers.empty() ? 0 : (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(),
                            (DWORD)body.size(), 0)) {
        const DWORD code = GetLastError();
        error = L"Запрос не отправлен (код " + std::to_wstring(code) + HttpErrorHint(code) + L")";
    } else if (!WinHttpReceiveResponse(request, nullptr)) {
        error = L"Нет ответа от сервиса (таймаут " + std::to_wstring(timeoutSec) + L" с)";
    } else {
        DWORD code = 0;
        DWORD size = sizeof(code);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
        status = (int)code;

        char buf[4096];
        DWORD read = 0;
        while (WinHttpReadData(request, buf, (DWORD)sizeof(buf), &read) && read > 0) {
            response.append(buf, read);
        }
        ok = true;
        if (status < 200 || status >= 300) {
            // Тело ошибки короткое и по-английски — покажем хвост, он помогает с диагностикой.
            std::wstring detail = FromUtf8(response.substr(0, 300));
            error = L"Сервис вернул " + std::to_wstring(status) + (detail.empty() ? L"" : (L": " + detail));
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

// Достать строковое значение из плоского JSON: "ключ":"значение" или "ключ": "значение".
bool JsonString(const std::string& json, const std::string& key, std::string& value) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    std::string out;
    while (pos < json.size()) {
        const char ch = json[pos++];
        if (ch == '"') break;
        if (ch == '\\' && pos < json.size()) {
            const char esc = json[pos++];
            switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'u': {
                    if (pos + 4 > json.size()) break;
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char h = json[pos + i];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                    }
                    pos += 4;
                    // UTF-16 → UTF-8 (суррогаты не разворачиваем: в командах не встречаются).
                    wchar_t wbuf[2] = {(wchar_t)code, 0};
                    out += ToUtf8(std::wstring(wbuf, 1));
                    break;
                }
                default: out.push_back(esc); break;
            }
        } else {
            out.push_back(ch);
        }
    }
    value = out;
    return true;
}

// ---------- токен GigaChat ----------

std::mutex g_tokenMu;
std::wstring g_token;
ULONGLONG g_tokenUntil = 0;

std::wstring DefaultBaseUrl(const std::wstring& provider) {
    if (provider == L"gigachat") return L"https://gigachat.devices.sberbank.ru/api/v1";
    return L"";   // OpenAI-совместимый: адрес задаётся в настройках
}

bool GigachatToken(const Settings& st, std::wstring& token, std::wstring& error) {
    {
        std::lock_guard<std::mutex> lock(g_tokenMu);
        if (!g_token.empty() && GetTickCount64() < g_tokenUntil) {
            token = g_token;
            return true;
        }
    }

    const std::wstring scope = st.aiScope.empty() ? L"GIGACHAT_API_PERS" : st.aiScope;
    const std::vector<std::pair<std::wstring, std::wstring>> headers = {
        {L"Authorization", L"Basic " + st.aiKey},
        {L"RqUID", L"6f1a1d3c-2f6b-4a1e-9c3d-2b7e5a4c1d88"},
        {L"Content-Type", L"application/x-www-form-urlencoded"},
        {L"Accept", L"application/json"},
    };
    std::wstring hdr;
    for (const auto& h : headers) hdr += h.first + L": " + h.second + L"\r\n";

    std::string body = "scope=" + ToUtf8(scope);
    std::string response;
    int status = 0;
    if (!HttpPost(L"https://ngw.devices.sberbank.ru:9443/api/v2/oauth", hdr, body, st.aiTimeoutSec, response, status, error))
        return false;

    std::string value;
    if (!JsonString(response, "access_token", value) || value.empty()) {
        if (status == 400 || status == 401) {
            error = L"GigaChat: ключ авторизации не принят (HTTP " + std::to_wstring(status) +
                    L") — проверьте [AI] Key (ключ из личного кабинета) и Scope";
        } else {
            error = L"GigaChat: в ответе нет access_token (HTTP " + std::to_wstring(status) + L")";
        }
        return false;
    }
    token = FromUtf8(value);
    // expires_at у GigaChat — метка в миллисекундах; подстрахуемся и просто «на 25 минут».
    ULONGLONG until = GetTickCount64() + 25ull * 60ull * 1000ull;
    std::string expires;
    if (JsonString(response, "expires_at", expires)) {
        // оставляем запас в минуту до истечения
        const ULONGLONG ms = _wcstoui64(FromUtf8(expires).c_str(), nullptr, 10);
        const ULONGLONG nowMs = (ULONGLONG)std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::system_clock::now().time_since_epoch())
                                    .count();
        if (ms > nowMs + 60000) until = GetTickCount64() + (ms - nowMs - 60000);
    }

    {
        std::lock_guard<std::mutex> lock(g_tokenMu);
        g_token = token;
        g_tokenUntil = until;
    }
    return true;
}

}  // namespace

bool AiEnabled() { return GetSettings().aiEnabled; }

bool AiIsQuery(const std::wstring& line) {
    for (wchar_t ch : line) {
        if (ch == L' ' || ch == L'\t') continue;
        return ch == L'?';
    }
    return false;
}

std::wstring AiPhrase(const std::wstring& line) {
    std::wstring text = Trim(line);
    if (!text.empty() && text.front() == L'?') text = Trim(text.substr(1));
    return text;
}

std::string AiJsonEscape(const std::wstring& text) {
    std::string out;
    for (wchar_t ch : text) {
        switch (ch) {
            case L'"': out += "\\\""; break;
            case L'\\': out += "\\\\"; break;
            case L'\n': out += "\\n"; break;
            case L'\r': out += "\\r"; break;
            case L'\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    char buf[8]{};
                    snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)ch);
                    out += buf;
                } else {
                    out += ToUtf8(std::wstring(1, ch));
                }
                break;
        }
    }
    return out;
}

bool AiParseContent(const std::string& json, std::wstring& content) {
    // Ищем первый content внутри choices[].message — у GigaChat и OpenAI поле одно и то же.
    size_t pos = json.find("\"message\"");
    size_t from = (pos == std::string::npos) ? 0 : pos;
    pos = json.find("\"content\"", from);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos);
    if (pos == std::string::npos) return false;
    size_t q = json.find('"', pos);
    if (q == std::string::npos) return false;

    std::string raw;
    size_t i = q + 1;
    while (i < json.size()) {
        const char ch = json[i++];
        if (ch == '"') break;
        if (ch == '\\' && i < json.size()) {
            const char esc = json[i++];
            switch (esc) {
                case 'n': raw.push_back('\n'); break;
                case 'r': raw.push_back('\r'); break;
                case 't': raw.push_back('\t'); break;
                case '"': raw.push_back('"'); break;
                case '\\': raw.push_back('\\'); break;
                case '/': raw.push_back('/'); break;
                case 'u': {
                    if (i + 4 > json.size()) break;
                    unsigned code = 0;
                    for (int k = 0; k < 4; ++k) {
                        const char h = json[i + k];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                    }
                    i += 4;
                    wchar_t wbuf[2] = {(wchar_t)code, 0};
                    raw += ToUtf8(std::wstring(wbuf, 1));
                    break;
                }
                default: raw.push_back(esc); break;
            }
        } else {
            raw.push_back(ch);
        }
    }
    content = FromUtf8(raw);
    return true;
}

std::wstring AiCleanAnswer(const std::wstring& raw) {
    std::wstring text = Trim(raw);

    // ```cmd ... ``` — берём начинку.
    if (text.rfind(L"```", 0) == 0) {
        const size_t firstNl = text.find(L'\n');
        if (firstNl != std::wstring::npos) text = text.substr(firstNl + 1);
        const size_t close = text.find(L"```");
        if (close != std::wstring::npos) text = text.substr(0, close);
        text = Trim(text);
    }

    // Несколько строк — ищем строку-команду: без «#», «-», «*» и без двоеточия в конце
    // (модель любит начинать с «Вот команда:» и лишь потом давать саму команду).
    if (text.find(L'\n') != std::wstring::npos) {
        std::wstring best;
        size_t start = 0;
        while (start <= text.size()) {
            const size_t end = text.find(L'\n', start);
            std::wstring line = Trim(text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start));
            start = (end == std::wstring::npos) ? text.size() + 1 : end + 1;
            if (line.empty()) continue;
            if (line[0] == L'#' || line.rfind(L"- ", 0) == 0 || line.rfind(L"* ", 0) == 0) continue;
            if (line.back() == L':') continue;
            best = line;
            break;
        }
        if (!best.empty()) text = best;
    }

    // Привычные префиксы ответов модели.
    for (const wchar_t* prefix : {L"$ ", L"> ", L"cmd> ", L"C:\\> "}) {
        const size_t len = wcslen(prefix);
        if (text.size() > len && text.compare(0, len, prefix) == 0) text = Trim(text.substr(len));
    }
    return Trim(text);
}

bool AiAsk(const std::wstring& phrase, const std::wstring& dir, std::wstring& answer, std::wstring& error) {
    answer.clear();
    error.clear();

    const Settings& st = GetSettings();
    if (phrase.empty()) {
        error = L"Пустой запрос: после «?» нужна фраза";
        return false;
    }
    if (st.aiKey.empty()) {
        error = L"Не задан ключ ИИ. «Параметры» → блок ИИ, либо [AI] Key в PosFiles.ini";
        return false;
    }

    std::wstring baseUrl = st.aiBaseUrl.empty() ? DefaultBaseUrl(st.aiProvider) : st.aiBaseUrl;
    if (baseUrl.empty()) {
        error = L"Не задан адрес сервиса ([AI] BaseUrl)";
        return false;
    }
    while (!baseUrl.empty() && baseUrl.back() == L'/') baseUrl.pop_back();

    std::wstring authHeader;
    if (st.aiProvider == L"gigachat") {
        std::wstring token;
        if (!GigachatToken(st, token, error)) return false;
        authHeader = L"Bearer " + token;
    } else {
        authHeader = L"Bearer " + st.aiKey;
    }

    const std::wstring system =
        L"Ты помогаешь в файловом менеджере для Windows. Ответь ОДНОЙ строкой — командой для cmd.exe. "
        L"Без пояснений, без markdown, без ```. Если задача требует нескольких шагов, выбери самую близкую "
        L"одиночную команду. Не используй PowerShell, если хватает cmd. Активный каталог панели — текущий.";

    std::string body = "{\"model\":\"" + AiJsonEscape(st.aiModel) + "\",\"temperature\":0.2,\"max_tokens\":200,\"messages\":[";
    body += "{\"role\":\"system\",\"content\":\"" + AiJsonEscape(system) + "\"},";
    body += "{\"role\":\"user\",\"content\":\"" + AiJsonEscape(phrase) +
            (dir.empty() ? std::string() : ("\\n\\nКаталог: " + AiJsonEscape(dir))) + "\"}";
    body += "]}";

    std::wstring hdr = L"Authorization: " + authHeader + L"\r\nContent-Type: application/json\r\nAccept: application/json\r\n";

    std::string response;
    int status = 0;
    if (!HttpPost(baseUrl + L"/chat/completions", hdr, body, st.aiTimeoutSec, response, status, error)) return false;

    std::wstring content;
    if (!AiParseContent(response, content)) {
        error = L"Ответ сервиса без текста команды (HTTP " + std::to_wstring(status) + L")";
        return false;
    }

    const std::wstring clean = AiCleanAnswer(content);
    if (clean.empty()) {
        error = L"Модель вернула пустой ответ";
        return false;
    }
    answer = clean;
    LogDebug(L"AI: '" + phrase + L"' -> '" + answer + L"'");
    return true;
}

// Готовность ИИ для индикатора: GigaChat проверяем только OAuth (ключ, сеть, TLS),
// без запроса к модели — иначе каждая проверка тратила бы токены.
bool AiCheckReady(std::wstring& reason) {
    const Settings& st = GetSettings();
    if (!st.aiEnabled) {
        reason = L"в настройках ([AI] Enabled=0)";
        return false;
    }
    if (st.aiProvider == L"gigachat") {
        if (st.aiKey.empty()) {
            reason = L"не задан ключ GigaChat ([AI] Key)";
            return false;
        }
        std::wstring token, error;
        if (!GigachatToken(st, token, error)) {
            reason = error;
            return false;
        }
        reason = L"GigaChat, ключ принят, модель " + st.aiModel;
        return true;
    }

    const std::wstring base = st.aiBaseUrl.empty() ? DefaultBaseUrl(st.aiProvider) : st.aiBaseUrl;
    if (base.empty()) {
        reason = L"не задан адрес сервиса ([AI] BaseUrl)";
        return false;
    }
    std::wstring answer, error;
    if (!AiAsk(L"ответь одним словом: готов", L"", answer, error)) {
        reason = error;
        return false;
    }
    reason = L"сервер " + base + L" отвечает";
    return true;
}

void AiForgetToken() {
    std::lock_guard<std::mutex> lock(g_tokenMu);
    g_token.clear();
    g_tokenUntil = 0;
}

std::wstring AiProtectKey(const std::wstring& plain) {
    if (plain.empty()) return {};
    std::vector<BYTE> data(plain.size() * sizeof(wchar_t));
    memcpy(data.data(), plain.data(), data.size());

    DATA_BLOB in{};
    in.pbData = data.data();
    in.cbData = (DWORD)data.size();
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"PosFiles AI key", nullptr, nullptr, nullptr, 0, &out)) return {};
    std::string b64 = Base64(std::vector<BYTE>(out.pbData, out.pbData + out.cbData));
    LocalFree(out.pbData);
    return FromUtf8(b64);
}

std::wstring AiUnprotectKey(const std::wstring& stored) {
    if (stored.empty()) return {};
    std::vector<BYTE> data;
    if (!UnBase64(ToUtf8(stored), data) || data.empty()) return {};

    DATA_BLOB in{};
    in.pbData = data.data();
    in.cbData = (DWORD)data.size();
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) return {};
    std::wstring plain((const wchar_t*)out.pbData, out.cbData / sizeof(wchar_t));
    LocalFree(out.pbData);
    return plain;
}
