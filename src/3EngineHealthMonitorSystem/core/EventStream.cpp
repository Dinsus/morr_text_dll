// src/3EngineHealthMonitorSystem/Core/EventStream.cpp
#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <time.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"

// --- Наша "летопись" и её "страж" ---
std::vector<LogEvent> g_eventStream;
CRITICAL_SECTION g_eventStreamLock; // "Замок" для защиты от хаоса многопоточности
// Флаг, указывающий что EventStream инициализирован и готов принимать события
volatile bool g_eventStreamInitialized = false;
// Фикс Логирования без рекурсии - ТЕПЕРЬ С ПРОВЕРКОЙ СКАНЕРА
void DirectLogToFile(const char* message_ru, const char* message_en) {
    // ПРОВЕРЯЕМ: если сканер выключен - НЕ создаём лог!
    if (!g_scannerConfig.enableScanner) {
        return;
    }

    // ВЫБОР ЯЗЫКА
    const char* selected_message = CONSOLE_TEXT(message_ru, message_en);

    char logPath[MAX_PATH];
    GetCurrentDirectoryA(MAX_PATH, logPath);
    strcat_s(logPath, "\\text_DLL\\text_DLL_logs\\eventstream_direct.log");
    
    FILE* logFile = NULL;
    if (fopen_s(&logFile, logPath, "a") == 0) {
        time_t rawtime;
        time(&rawtime);
        struct tm timeinfo;
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        
        fprintf(logFile, "[%s] [EventStream] %s\n", timeBuffer, selected_message);
        fclose(logFile);
    }
}
/////////////////////////////////////////////////////////////////////////////
// InitEventStream
// --------------------------------------------------------------------------
// Готовит "Хранителя" к работе.
/////////////////////////////////////////////////////////////////////////////
void InitEventStream()
{
    // Прямое логирование
    DirectLogToFile(
        "EventStream: Инициализация 'Хранителя Летописи'...",
        "EventStream: Initializing 'Chronicle Keeper'..."
    );
    InitializeCriticalSection(&g_eventStreamLock);
    DirectLogToFile(
        "EventStream: 'Хранитель Летописи' готов к приёму данных.",
        "EventStream: 'Chronicle Keeper' ready to receive data."
    );
    g_eventStreamInitialized = true;
}
/////////////////////////////////////////////////////////////////////////////
// AddEventToStream
// --------------------------------------------------------------------------
// Безопасно добавляет новую запись в "летопись".
/////////////////////////////////////////////////////////////////////////////
void AddEventToStream(const LogEvent& event)
{
    // ВАЖНО: проверяем, что сканер включен перед записью
    if (!g_scannerConfig.enableScanner) {
        return;
    }
    // Также проверяем, что EventStream инициализирован
    if (!g_eventStreamInitialized) {
        return;
    }
    EnterCriticalSection(&g_eventStreamLock); // Закрываем "летопись" на "замок"
    g_eventStream.push_back(event);           // Добавляем запись
    LeaveCriticalSection(&g_eventStreamLock); // Открываем "замок"
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownEventStream
// --------------------------------------------------------------------------
// Корректно завершает работу "Хранителя".
/////////////////////////////////////////////////////////////////////////////
void ShutdownEventStream()
{
    DirectLogToFile(
        "EventStream: Отключение 'Хранителя Летописи'...",
        "EventStream: Shutting down 'Chronicle Keeper'..."
    );
    EnterCriticalSection(&g_eventStreamLock); // Закрываем на "замок" на всякий случай
    g_eventStream.clear();                    // Очищаем всю "летопись"
    LeaveCriticalSection(&g_eventStreamLock); // Открываем "замок"
    DeleteCriticalSection(&g_eventStreamLock); // Уничтожаем "замок"
    DirectLogToFile(
        "EventStream: 'Хранитель Летописи' отключен, память очищена.",
        "EventStream: 'Chronicle Keeper' shut down, memory cleared."
    );
        // Отмечаем, что поток событий больше не доступен
        g_eventStreamInitialized = false;
}
/////////////////////////////////////////////////////////////////////////////