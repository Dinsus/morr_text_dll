// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.h"
#include <map>
#include <string>
#include <vector>
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.h"     // Подключаем "Детектива"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.h"   // Подключаем "Аналитика Ритма"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/MemoryLeakAnalyzer.h" // Фаза 3.3: порядок загрузки модов
/////////////////////////////////////////////////////////////////////////////
// Фаза 3.3: "Пророк" — связки «мод X > событие Y».
// --------------------------------------------------------------------------
// Фоновый поток читает ринг событий и ищет события (ошибки, файлы не
// найдены), в тексте которых упоминается один из активных модов (по
// порядку загрузки из ModConflictAnalyzer). Каждая найденная связка
// логируется один раз и копится для финальной сводки сессии.
/////////////////////////////////////////////////////////////////////////////
static HANDLE g_hCorrelThread = NULL;
static volatile bool g_bStopCorrel = false;
static std::map<std::string, int> g_modEventLinks;   // "мод|тип" -> сколько раз
static long g_correlCursor = -1;
static LogEvent g_correlSnap[1024];
static DWORD g_lastCorrelReportTick = 0;
static const int kCorrelReportEverySec = 60;
static const char* kCorrelEventMarks[] = { "ОШИБКА", "НЕУДАЧА", "ФАЙЛ НЕ НАЙДЕН" };
static const char* kCorrelEventMarksEn[] = { "ERROR", "FAILURE", "FILE NOT FOUND" };
/////////////////////////////////////////////////////////////////////////////
// Возвращает true, если имя мода упоминается в тексте события.
/////////////////////////////////////////////////////////////////////////////
static bool ModMentionedInEvent(const char* modName, const LogEvent& e)
{
    if (modName == NULL || modName[0] == 0) {
        return false;
    }
    char needle[260];
    // Имя мода без расширения.
    char base[240];
    strncpy_s(base, sizeof(base), modName, _TRUNCATE);
    char* dot = strrchr(base, '.');
    if (dot != NULL) {
        *dot = 0;
    }
    // Короткие имена (<4 символов) дают ложные срабатывания - пропускаем.
    if (strlen(base) < 4) {
        return false;
    }
    // 1. Полное имя с расширением: "Mod.esp"
    sprintf_s(needle, sizeof(needle), "%s", modName);
    if (strstr(e.message, needle) != NULL || strstr(e.sourceModule, needle) != NULL) {
        return true;
    }
    // 2. Имя как папка: "\Mod\" или "Mod\" в путях Data Files.
    sprintf_s(needle, sizeof(needle), "\\%s\\", base);
    if (strstr(e.message, needle) != NULL) {
        return true;
    }
    sprintf_s(needle, sizeof(needle), "%s\\", base);
    if (strstr(e.message, needle) != NULL) {
        return true;
    }
    return false;
}
/////////////////////////////////////////////////////////////////////////////
// CorrelatorThread
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI CorrelatorThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(TEXT_RUEN("CorrelationEngine: Фоновый поток 'Пророка' запущен.", "CorrelationEngine: 'Prophet' background thread started."));
    g_lastCorrelReportTick = GetTickCount();
    g_correlCursor = GetEventCount();  // историю не разбираем, начинаем с хвоста
    while (!g_bStopCorrel)
    {
        Sleep(2000);
        // 1. Моды ещё не прочитаны (анализ идёт 5 сек после старта) - ждём.
        int modCount = GetActiveModCount();
        if (modCount <= 0) {
            continue;
        }
        // 2. Снимаем новые события ринга.
        long cursor = g_correlCursor;
        for (;;) {
            int n = SnapshotEventsSince(cursor, g_correlSnap, 1024);
            if (n <= 0) {
                break;
            }
            for (int i = 0; i < n; i++) {
                LogEvent& e = g_correlSnap[i];
                // Собственные сообщения не анализируем (анти-самоусиление).
                if (strstr(e.sourceModule, "CorrelationEngine") != NULL ||
                    strstr(e.sourceModule, "PatternMatcher") != NULL ||
                    strstr(e.sourceModule, "TemporalAnalyzer") != NULL) {
                    continue;
                }
                // Событие должно быть "негативным".
                bool negative = false;
                for (int k = 0; k < 3; k++) {
                    if (strstr(e.message, TEXT_RUEN(kCorrelEventMarks[k], kCorrelEventMarksEn[k])) != NULL) {
                        negative = true;
                        break;
                    }
                }
                if (!negative) {
                    continue;
                }
                // 3. Ищем упоминания модов.
                for (int m = 0; m < modCount; m++) {
                    char modName[260];
                    if (!GetActiveModName(m, modName, sizeof(modName))) {
                        continue;
                    }
                    if (ModMentionedInEvent(modName, e)) {
                        char key[280];
                        sprintf_s(key, sizeof(key), "%s", modName);
                        int cnt = ++g_modEventLinks[key];
                        if (cnt <= 3) {
                            DEEP_SCAN_LOG(TEXT_RUEN("СВЯЗКА: Мод \"%s\" -> событие [%s]: %.180s", "LINK: Mod \"%s\" -> event [%s]: %.180s"),
                                modName, e.sourceModule, e.message);
                        }
                    }
                }
            }
            cursor += n;
            if (n < 1024) {
                break;
            }
        }
        g_correlCursor = cursor;
        // 4. Периодическая сводка.
        DWORD now = GetTickCount();
        if (now - g_lastCorrelReportTick >= (DWORD)(kCorrelReportEverySec * 1000) && !g_modEventLinks.empty()) {
            DEEP_SCAN_LOG(TEXT_RUEN("СВОДКА СВЯЗОК: модов с событиями: %d", "LINK SUMMARY: mods with events: %d"), (int)g_modEventLinks.size());
            for (std::map<std::string, int>::const_iterator it = g_modEventLinks.begin(); it != g_modEventLinks.end(); ++it) {
                DEEP_SCAN_LOG(TEXT_RUEN("  %s -> %d событие(ий)", "  %s -> %d event(s)"), it->first.c_str(), it->second);
            }
            g_lastCorrelReportTick = now;
        }
    }
    // Финальная сводка.
    if (!g_modEventLinks.empty()) {
        DEEP_SCAN_LOG(TEXT_RUEN("ИТОГОВАЯ СВОДКА СВЯЗОК СЕССИИ:", "FINAL SESSION LINK SUMMARY:"));
        for (std::map<std::string, int>::const_iterator it = g_modEventLinks.begin(); it != g_modEventLinks.end(); ++it) {
            DEEP_SCAN_LOG(TEXT_RUEN("  Мод \"%s\" связан с %d негативным(и) событием(ями).", "  Mod \"%s\" is linked to %d negative event(s)."), it->first.c_str(), it->second);
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("CorrelationEngine: Фоновый поток 'Пророка' завершает работу.", "CorrelationEngine: 'Prophet' background thread is shutting down."));
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// InitCorrelationEngine
/////////////////////////////////////////////////////////////////////////////
void InitCorrelationEngine()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Интеллектуального Ядра (Система Корреляций)...", "Initializing Intelligent Core (Correlation System)..."));
    // Запускаем "Детектива" (PatternMatcher) - правила и паттерны.
    InitPatternMatcher();
    // Запускаем "Аналитика Ритма" (TemporalAnalyzer) - тренды и штормы.
    InitTemporalAnalyzer();
    InitMemoryLeakAnalyzer();
    // Запускаем "Пророка" (собственный поток) - связки «мод X > событие Y».
    g_bStopCorrel = false;
    g_hCorrelThread = CreateThread(NULL, 0, CorrelatorThread, NULL, 0, NULL);
    if (g_hCorrelThread == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать фоновый поток для 'Пророка'!", "ERROR: Failed to create background thread for 'Prophet'!"));
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("'Пророк' активирован: следит за связями модов и событий.", "'Prophet' activated: watching mod-event links."));
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Интеллектуальное Ядро: инициализация завершена.", "Intelligent Core: initialization complete."));
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownCorrelationEngine
/////////////////////////////////////////////////////////////////////////////
void ShutdownCorrelationEngine()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Интеллектуального Ядра...", "Shutting down Intelligent Core..."));
    // 1. Останавливаем "Пророка".
    g_bStopCorrel = true;
    if (g_hCorrelThread != NULL)
    {
        WaitForSingleObject(g_hCorrelThread, 3000);
        CloseHandle(g_hCorrelThread);
        g_hCorrelThread = NULL;
    }
    // 2. Останавливаем "Детектива" и "Аналитика Ритма".
    ShutdownPatternMatcher();
    ShutdownTemporalAnalyzer();
    ShutdownMemoryLeakAnalyzer();
    DEEP_SCAN_LOG(TEXT_RUEN("Интеллектуальное Ядро отключено.", "Intelligent Core shut down."));
}
/////////////////////////////////////////////////////////////////////////////