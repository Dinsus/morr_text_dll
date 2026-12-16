// src/3EngineHealthMonitorSystem/Core/EventStream.cpp
#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <shlwapi.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"

// --- Фаза 1.5: ринг-буфер + consumer-поток ---
// Раньше события копились в std::vector бесконечно и НИКОГДА не выписывались
// (дефект 7). Теперь: фиксированный ринг на EVENT_RING_CAPACITY слотов,
// вставка без аллокаций (memcpy фиксированного размера), фоновый поток
// снимает события и пишет их батчами в text_DLL\eventstream\eventstream_<ts>.log.
// При переполнении старейшие события перезаписываются (ринг, не unbounded).

// --- Наш "свиток" (ринг-буфер) и координация ---
static LogEvent g_ring[EVENT_RING_CAPACITY];
static volatile LONG g_writePos = 0;  // монотонный счётчик записей (next slot)
static volatile LONG g_readPos  = 0;  // монотонный счётчик чтений (next slot)
static CRITICAL_SECTION g_eventStreamLock;   // "Замок" координации производитель/потребитель
volatile bool g_eventStreamInitialized = false;

static HANDLE  g_wakeEvent      = NULL;  // сигнал "в буфере есть данные" / "стоп"
static HANDLE  g_consumerThread = NULL;
static volatile bool g_consumerStop = false;
static FILE*   g_outFile = NULL;

// Прямое логирование только для старта/останова (не из горячих путей).
static void DirectLogToFile(const char* message) {
    // ПРОВЕРЯЕМ: если сканер выключен - НЕ создаём лог!
    if (!g_scannerConfig.enableScanner) {
        return;
    }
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

        fprintf(logFile, "[%s] [EventStream] %s\n", timeBuffer, message);
        fclose(logFile);
    }
}

// Вывод одного события в открытый файл.
static void WriteEventLine(const LogEvent& e) {
    if (g_outFile == NULL) {
        return;
    }
    fprintf(g_outFile, "[%.3f] [Thread: %lu] [%s|%s:%d] %s\n",
            e.timestamp, e.threadId, e.sourceModule, e.functionName, e.line, e.message);
}

// Фоновый потребитель: ждёт сигнал (или таймаут 1 с), снимает всё накопленное.
static DWORD WINAPI EventStreamConsumer(LPVOID /*param*/) {
    for (;;) {
        WaitForSingleObject(g_wakeEvent, 1000);

        // Снимаем всё, что есть (батчем, под короткими блокировками).
        for (;;) {
            EnterCriticalSection(&g_eventStreamLock);
            LONG w = g_writePos;
            LONG r = g_readPos;
            if (w == r) {
                LeaveCriticalSection(&g_eventStreamLock);
                break;
            }
            LogEvent copy = g_ring[r & EVENT_RING_MASK];
            g_readPos = r + 1;
            LeaveCriticalSection(&g_eventStreamLock);
            WriteEventLine(copy);
        }

        if (g_outFile != NULL) {
            fflush(g_outFile);  // события видны на диске сразу (устойчивость к крашу)
        }

        if (g_consumerStop) {
            break;  // ShutdownEventStream взвёл стоп-флаг и сигнал: выходим после drain
        }
    }
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// GetEventCount / SnapshotEventsSince (Фаза 3)
// --------------------------------------------------------------------------
// Публичное чтение ринга для аналитиков. НЕ трогаем g_readPos (курсор
// потребителя) - каждый аналитик ведёт собственный курсор sinceIndex.
/////////////////////////////////////////////////////////////////////////////
long GetEventCount()
{
    return g_writePos;
}

int SnapshotEventsSince(long sinceIndex, LogEvent* out, int maxOut)
{
    if (out == NULL || maxOut <= 0) {
        return 0;
    }
    EnterCriticalSection(&g_eventStreamLock);
    long w = g_writePos;
    long first = w - EVENT_RING_CAPACITY;  // старейший ещё живой индекс
    long from = (sinceIndex < first) ? first : sinceIndex;
    int count = 0;
    while (from < w && count < maxOut) {
        out[count] = g_ring[from & EVENT_RING_MASK];
        count++;
        from++;
    }
    LeaveCriticalSection(&g_eventStreamLock);
    return count;
}
/////////////////////////////////////////////////////////////////////////////
// InitEventStream
// --------------------------------------------------------------------------
// Готовит "Хранителя" к работе: ринг, файл eventstream_<ts>.log, поток.
/////////////////////////////////////////////////////////////////////////////
void InitEventStream()
{
    DirectLogToFile(TEXT_RUEN("EventStream: Инициализация ринг-буфера (Фаза 1.5)...", "EventStream: Initializing ring buffer (Phase 1.5)..."));
    InitializeCriticalSection(&g_eventStreamLock);
    g_writePos = 0;
    g_readPos  = 0;
    g_consumerStop = false;

    // Файл летописи: <каталог процесса>\text_DLL\eventstream\eventstream_<ts>.log
    char exePath[MAX_PATH];
    char dir[MAX_PATH];
    char filePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    PathRemoveFileSpecA(exePath);
    PathCombineA(dir, exePath, "text_DLL");
    CreateDirectoryA(dir, NULL);
    PathCombineA(dir, dir, "eventstream");
    CreateDirectoryA(dir, NULL);

    SYSTEMTIME st;
    GetLocalTime(&st);
    char ts[32];
    sprintf_s(ts, sizeof(ts), "%04d-%02d-%02d_%02d-%02d-%02d",
              (int)st.wYear, (int)st.wMonth, (int)st.wDay,
              (int)st.wHour, (int)st.wMinute, (int)st.wSecond);
    sprintf_s(filePath, MAX_PATH, "%s\\eventstream_%s.log", dir, ts);
    fopen_s(&g_outFile, filePath, "w");

    g_wakeEvent = CreateEventA(NULL, FALSE, FALSE, NULL);  // auto-reset
    if (g_wakeEvent != NULL) {
        g_consumerThread = CreateThread(NULL, 0, EventStreamConsumer, NULL, 0, NULL);
    }

    g_eventStreamInitialized = true;
    DirectLogToFile(TEXT_RUEN("EventStream: 'Хранитель Летописи' готов к приёму данных.", "EventStream: 'Chronicle Keeper' ready to receive data."));
}
/////////////////////////////////////////////////////////////////////////////
// AddEventToStream
// --------------------------------------------------------------------------
// Быстро и безопасно добавляет событие в ринг (без аллокаций).
/////////////////////////////////////////////////////////////////////////////
void AddEventToStream(const LogEvent& event)
{
    // ВАЖНО: проверяем, что сканер включен и поток инициализирован
    if (!g_scannerConfig.enableScanner) {
        return;
    }
    if (!g_eventStreamInitialized) {
        return;
    }
    EnterCriticalSection(&g_eventStreamLock);
    LONG w = g_writePos;
    LONG r = g_readPos;
    if (w - r >= EVENT_RING_CAPACITY) {
        // Переполнение: перезаписываем старейшее событие (ринг, не unbounded).
        g_readPos = w - EVENT_RING_CAPACITY + 1;
    }
    g_ring[w & EVENT_RING_MASK] = event;  // memcpy фиксированного размера
    g_writePos = w + 1;
    LeaveCriticalSection(&g_eventStreamLock);

    if (g_wakeEvent != NULL) {
        SetEvent(g_wakeEvent);  // разбудить потребителя
    }
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownEventStream
// --------------------------------------------------------------------------
// Корректно завершает работу "Хранителя": стоп-флаг, drain, закрытие файла.
/////////////////////////////////////////////////////////////////////////////
void ShutdownEventStream()
{
    if (!g_eventStreamInitialized) {
        return;
    }
    DirectLogToFile(TEXT_RUEN("EventStream: Отключение 'Хранителя Летописи'...", "EventStream: Shutting down 'Chronicle Keeper'..."));
    g_consumerStop = true;
    if (g_wakeEvent != NULL) {
        SetEvent(g_wakeEvent);
    }
    if (g_consumerThread != NULL) {
        WaitForSingleObject(g_consumerThread, 3000);  // даём выписать остаток
        CloseHandle(g_consumerThread);
        g_consumerThread = NULL;
    }
    if (g_outFile != NULL) {
        fclose(g_outFile);
        g_outFile = NULL;
    }
    if (g_wakeEvent != NULL) {
        CloseHandle(g_wakeEvent);
        g_wakeEvent = NULL;
    }
    g_eventStreamInitialized = false;
    DeleteCriticalSection(&g_eventStreamLock);
    DirectLogToFile(TEXT_RUEN("EventStream: 'Хранитель Летописи' отключен, буфер выписан в eventstream_*.log.", "EventStream: 'Chronicle Keeper' shut down, buffer written to eventstream_*.log."));
}
/////////////////////////////////////////////////////////////////////////////