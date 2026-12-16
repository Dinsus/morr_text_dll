// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
#include <map>
#include <string>
#include <vector>
// --- Глобальные переменные для фонового потока "Детектива" ---
static HANDLE g_hPatternMatcherThread = NULL;
static volatile bool g_bStopPatternMatcher = false;

// --- Фаза 3.1: рабочие накопители (фоновый поток - CRT разрешён) ---
static std::map<std::string, int> g_notFoundFiles;   // "файл не найден" -> сколько раз
static std::map<std::string, int> g_errorRepeat;     // "module|сообщение" -> сколько раз
static long g_pmCursor = -1;                         // курсор чтения ринга (свой, не потребителя)
static LogEvent g_snap[1024];                        // снимок новых событий
static DWORD g_lastReportTick = 0;                   // время последнего сводного отчёта
static DWORD g_lastWindowTick = 0;                   // время начала текущего окна (штормы)
static DWORD g_stormArmedAt = 0;                    // момент "вооружения" шторм-детектора (после загрузки игры)
static int g_windowCreateFile = 0;                   // CreateFile-событий в текущем окне
static std::vector<std::string> g_recentNotFound;    // файлы не-найдены за последние ~5 сек
static std::vector<double> g_recentNotFoundTime;     // их время (GetTickCount64/1000)
static const int kStormWindowSec = 5;                // окно шторма, сек
static const int kStormThreshold = 200;              // порог шторма открытий
static const int kRepeatThreshold = 10;              // порог повторов ошибки
static const int kReportEverySec = 30;               // сводка раз в 30 сек
static const double kCorrelWindowSec = 5.0;          // окно корреляции "файл -> ошибка"
/////////////////////////////////////////////////////////////////////////////
// Извлекает путь из сообщения вида ... Искали: "путь"
/////////////////////////////////////////////////////////////////////////////
static void ExtractNotFoundPath(const char* msg, char* out, size_t outSize)
{
    out[0] = 0;
    const char* needle = TEXT_RUEN("Искали: \"", "Looked for: \"");
    const char* p = strstr(msg, needle);
    if (p == NULL) {
        return;
    }
    p += strlen(needle);
    const char* q = strchr(p, '"');
    size_t len = (q != NULL) ? (size_t)(q - p) : strlen(p);
    if (len >= outSize) {
        len = outSize - 1;
    }
    memcpy(out, p, len);
    out[len] = 0;
}
/////////////////////////////////////////////////////////////////////////////
// Отсев собственных сообщений аналитиков (иначе самоусиление).
/////////////////////////////////////////////////////////////////////////////
static bool IsAnalystModule(const char* module)
{
    return strstr(module, "PatternMatcher") != NULL ||
           strstr(module, "TemporalAnalyzer") != NULL ||
           strstr(module, "CorrelationEngine") != NULL ||
           strstr(module, "ConflictReporter") != NULL;
}
/////////////////////////////////////////////////////////////////////////////
// Обработка одного события ринга.
/////////////////////////////////////////////////////////////////////////////
static void ProcessEvent(const LogEvent& e)
{
    const char* m = e.sourceModule;
    if (IsAnalystModule(m)) {
        return;
    }
    // --- Правило 1: "файл не найден" (FileSystemMonitor) ---
    if (strstr(m, "FileSystemMonitor") != NULL && strstr(e.message, TEXT_RUEN("ФАЙЛ НЕ НАЙДЕН", "FILE NOT FOUND")) != NULL) {
        char path[EVENT_TEXT_MAX];
        ExtractNotFoundPath(e.message, path, sizeof(path));
        if (path[0] != 0) {
            g_notFoundFiles[path]++;
            // Для корреляций запоминаем время не-найденного файла.
            g_recentNotFound.push_back(path);
            g_recentNotFoundTime.push_back(e.timestamp);
        }
    }
    // --- Правило 2: шторм открытий (счётчик в окне) ---
    if (strstr(m, "FileSystemMonitor") != NULL && strstr(e.message, TEXT_RUEN("Перехвачен вызов CreateFile", "Intercepted CreateFile call")) != NULL) {
        g_windowCreateFile++;
    }
    // --- Правило 3: повторы ошибок ---
    if (strstr(e.message, TEXT_RUEN("ОШИБКА", "ERROR")) != NULL || strstr(e.message, TEXT_RUEN("НЕУДАЧА", "FAILURE")) != NULL) {
        char key[EVENT_NAME_MAX + EVENT_TEXT_MAX + 4];
        sprintf_s(key, sizeof(key), "%s|%.80s", m, e.message);
        g_errorRepeat[key]++;
    }
    // --- Правило 4: "не найден X -> ошибка скрипта в течение 5 сек" ---
    if (strstr(m, "ScriptMonitor") != NULL && strstr(e.message, TEXT_RUEN("Ошибка", "Error")) != NULL) {
        for (size_t i = 0; i < g_recentNotFound.size(); i++) {
            if (e.timestamp - g_recentNotFoundTime[i] <= kCorrelWindowSec) {
                DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДПОЛОЖЕНИЕ: Ошибка скрипта связана с отсутствующим файлом \"%s\" (не найден %0.1f сек назад).", "HYPOTHESIS: Script error is related to missing file \"%s\" (not found %0.1f s ago)."),
                    g_recentNotFound[i].c_str(), e.timestamp - g_recentNotFoundTime[i]);
            }
        }
    }
    // --- Правило 5: "повреждённая текстура -> ошибка графики" ---
    if (strstr(m, "GraphicsMonitor") != NULL && strstr(e.message, TEXT_RUEN("ОШИБКА", "ERROR")) != NULL) {
        // Текстуры пока заглушка, но правило готово: если в ближайшие секунды
        // было событие TextureMonitor - связываем.
        DEEP_SCAN_LOG(TEXT_RUEN("Ошибка графики зафиксирована: %.120s", "Graphics error detected: %.120s"), e.message);
    }
}
/////////////////////////////////////////////////////////////////////////////
// Периодическая сводка.
/////////////////////////////////////////////////////////////////////////////
static void PrintReport()
{
    // Топ отсутствующих файлов (топ-5).
    if (!g_notFoundFiles.empty()) {
        DEEP_SCAN_LOG(TEXT_RUEN("ОТЧЁТ: файлы, которые игра искала и не нашла (всего уникальных: %d):", "REPORT: files the game looked for but did not find (total unique: %d):"), (int)g_notFoundFiles.size());
        std::vector<std::pair<std::string, int> > top;
        for (std::map<std::string, int>::const_iterator it = g_notFoundFiles.begin(); it != g_notFoundFiles.end(); ++it) {
            top.push_back(*it);
        }
        // Простая сортировка по убыванию счётчика (вставками - списки короткие).
        for (size_t i = 1; i < top.size(); i++) {
            for (size_t j = i; j > 0 && top[j].second > top[j - 1].second; j--) {
                std::pair<std::string, int> tmp = top[j];
                top[j] = top[j - 1];
                top[j - 1] = tmp;
            }
        }
        int shown = (top.size() > 5) ? 5 : (int)top.size();
        for (int i = 0; i < shown; i++) {
            DEEP_SCAN_LOG(TEXT_RUEN("  [%d] %s — %d раз(а)", "  [%d] %s — %d time(s)"), i + 1, top[i].first.c_str(), top[i].second);
        }
    }
    // Повторы ошибок.
    bool anyRepeat = false;
    for (std::map<std::string, int>::const_iterator it = g_errorRepeat.begin(); it != g_errorRepeat.end(); ++it) {
        if (it->second >= kRepeatThreshold) {
            if (!anyRepeat) {
                DEEP_SCAN_LOG(TEXT_RUEN("ОТЧЁТ: повторяющиеся ошибки:", "REPORT: recurring errors:"));
                anyRepeat = true;
            }
            DEEP_SCAN_LOG(TEXT_RUEN("  %d раз(а): %.140s", "  %d time(s): %.140s"), it->second, it->first.c_str());
        }
    }
}
/////////////////////////////////////////////////////////////////////////////
// PatternMatcherThread
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI PatternMatcherThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(TEXT_RUEN("PatternMatcher: Фоновый поток 'Детектива' запущен.", "PatternMatcher: 'Detective' background thread started."));
    g_lastReportTick = GetTickCount();
    g_lastWindowTick = GetTickCount();
    // Шторм-детектор вооружается через 30 сек: всплеск открытий при
    // загрузке игры - норма, а не аномалия.
    g_stormArmedAt = GetTickCount() + 30000;
    g_lastWindowTick = GetTickCount();
    // Начинаем с текущего хвоста ринга: историю не разбираем.
    g_pmCursor = GetEventCount();
    while (!g_bStopPatternMatcher)
    {
        Sleep(1000);
        // 1. Снимаем новые события из ринга (батчами по 1024).
        long cursor = g_pmCursor;
        for (;;) {
            int n = SnapshotEventsSince(cursor, g_snap, 1024);
            if (n <= 0) {
                break;
            }
            for (int i = 0; i < n; i++) {
                ProcessEvent(g_snap[i]);
            }
            cursor += n;
            if (n < 1024) {
                break;
            }
        }
        g_pmCursor = cursor;
        // 2. Проверка окна шторма.
        DWORD now = GetTickCount();
        if (g_stormArmedAt != 0 && now >= g_stormArmedAt && now - g_lastWindowTick >= (DWORD)(kStormWindowSec * 1000)) {
            if (g_windowCreateFile >= kStormThreshold) {
                DEEP_SCAN_LOG(TEXT_RUEN("ВНИМАНИЕ: ШТОРМ ОТКРЫТИЙ ФАЙЛОВ: %d вызовов CreateFile за %d сек!", "WARNING: FILE OPEN STORM: %d CreateFile calls in %d s!"), g_windowCreateFile, kStormWindowSec);
            }
            g_windowCreateFile = 0;
            g_lastWindowTick = now;
        }
        // 3. Чистка старых записей корреляции.
        double nowSec = static_cast<double>(GetTickCount64()) / 1000.0;
        while (!g_recentNotFoundTime.empty() && nowSec - g_recentNotFoundTime.front() > kCorrelWindowSec) {
            g_recentNotFoundTime.erase(g_recentNotFoundTime.begin());
            g_recentNotFound.erase(g_recentNotFound.begin());
        }
        // 4. Периодическая сводка.
        if (now - g_lastReportTick >= (DWORD)(kReportEverySec * 1000)) {
            PrintReport();
            g_lastReportTick = now;
        }
    }
    // Финальный отчёт перед завершением.
    PrintReport();
    DEEP_SCAN_LOG(TEXT_RUEN("PatternMatcher: Фоновый поток 'Детектива' завершает работу.", "PatternMatcher: 'Detective' background thread is shutting down."));
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// InitPatternMatcher
/////////////////////////////////////////////////////////////////////////////
void InitPatternMatcher()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация 'Детектива' (Pattern Matcher)...", "Initializing 'Detective' (Pattern Matcher)..."));
    g_bStopPatternMatcher = false;
    g_hPatternMatcherThread = CreateThread(NULL, 0, PatternMatcherThread, NULL, 0, NULL);
    if (g_hPatternMatcherThread == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать фоновый поток для 'Детектива'!", "ERROR: Failed to create background thread for 'Detective'!"));
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("'Детектив' активирован и приступил к анализу.", "'Detective' activated and started analyzing."));
    }
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownPatternMatcher
/////////////////////////////////////////////////////////////////////////////
void ShutdownPatternMatcher()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение 'Детектива' (Pattern Matcher)...", "Shutting down 'Detective' (Pattern Matcher)..."));
    g_bStopPatternMatcher = true;
    if (g_hPatternMatcherThread != NULL)
    {
        WaitForSingleObject(g_hPatternMatcherThread, 3000);
        CloseHandle(g_hPatternMatcherThread);
        g_hPatternMatcherThread = NULL;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("'Детектив' отключен.", "'Detective' shut down."));
}
/////////////////////////////////////////////////////////////////////////////