// ИИ для командной строки: «?фраза» превращается в одну команду, которая вставляется
// в строку и НЕ выполняется сама. Провайдеры: GigaChat (OAuth + /chat/completions)
// и любой OpenAI-совместимый сервер (локальный Ollama, llama.cpp и т. п.).
#pragma once

#include "common.h"

#include <string>

// Включён ли ИИ в настройках (без этого строка с «?» остаётся обычной командой).
bool AiEnabled();

// Строка — запрос к ИИ? Признак: первый непробельный символ '?'.
bool AiIsQuery(const std::wstring& line);
// Убрать ведущий '?' и пробелы — получается фраза для модели.
std::wstring AiPhrase(const std::wstring& line);

// Запрос к модели. Блокирующий — вызывать из фонового потока.
// dir — каталог активной панели (подсказка модели, куда она попадёт).
// answer — одна строка-команда, готовая к вставке в командную строку.
bool AiAsk(const std::wstring& phrase, const std::wstring& dir, std::wstring& answer,
           std::wstring& error);

// Готовность для индикатора: для GigaChat — только OAuth (ключ, сеть, TLS), без модели;
// для OpenAI-совместимого — короткий пробный запрос. Блокирующий — из фонового потока.
// reason — почему не готов или чем именно готов (её показывает подсказка точки).
bool AiCheckReady(std::wstring& reason);

// Сбросить кэш токена GigaChat: после смены ключа/провайдера в Параметрах.
void AiForgetToken();

// Ключ в INI: DPAPI (привязан к пользователю), наружу — base64.
std::wstring AiProtectKey(const std::wstring& plain);
std::wstring AiUnprotectKey(const std::wstring& stored);

// Чистые помощники — без сети, проверяются в --selftest.
std::string AiJsonEscape(const std::wstring& text);                  // UTF-8 + экранирование JSON
bool AiParseContent(const std::string& json, std::wstring& content);  // choices[].message.content
std::wstring AiCleanAnswer(const std::wstring& raw);                  // одна строка, без ``` и префиксов
