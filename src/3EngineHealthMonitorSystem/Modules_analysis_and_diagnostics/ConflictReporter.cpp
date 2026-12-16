// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.cpp
#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <time.h>
#include <shlwapi.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h" // Фаза 3.3: порядок загрузки
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h" // Фаза 3.4: сводка из летописи
#include <map>
#include <string>
#include <vector>
/////////////////////////////////////////////////////////////////////////////
// Фаза 3.4: читаемые отчёты text_DLL\reports\conflicts_<ts>.txt.
// --------------------------------------------------------------------------
// "Аналитик": анализирует "картотеку", дополняет сводкой из летописи
// событий (топ файлов не найдено, повторяющиеся ошибки) и пишет ВСЁ в
// отдельный текстовый файл отчёта. Также дублирует главные выводы в лог.
/////////////////////////////////////////////////////////////////////////////
// Извлекает путь из сообщения "... Искали: "путь""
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
// GenerateConflictReport
/////////////////////////////////////////////////////////////////////////////
void GenerateConflictReport(const std::map<std::string, std::vector<std::string>>& conflictMap)
{
    DEEP_SCAN_LOG(TEXT_RUEN("ConflictReporter: Генерация отчёта о конфликтах...", "ConflictReporter: Generating conflict report..."));
    // --- 1. Путь к файлу отчёта: text_DLL\reports\conflicts_<ts>.txt ---
    char basePath[MAX_PATH];
    if (GetModuleFileNameA(NULL, basePath, MAX_PATH) == 0) {
        GetCurrentDirectoryA(MAX_PATH, basePath);
    }
    PathRemoveFileSpecA(basePath);
    char reportDir[MAX_PATH];
    PathCombineA(reportDir, basePath, "text_DLL\\reports");
    CreateDirectoryA(reportDir, NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char reportPath[MAX_PATH];
    sprintf_s(reportPath, sizeof(reportPath), "%s\\conflicts_%04d-%02d-%02d_%02d-%02d-%02d.txt",
        reportDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    FILE* rep = NULL;
    if (fopen_s(&rep, reportPath, "w") != 0) {
        DEEP_SCAN_LOG(TEXT_RUEN("ConflictReporter: ОШИБКА: не удалось создать файл отчёта: %s", "ConflictReporter: ERROR: failed to create report file: %s"), reportPath);
        rep = NULL;
    }
    // --- 2. Шапка ---
    if (rep != NULL) {
        fprintf(rep, TEXT_RUEN("=== HealthEngine: Отчёт о конфликтах и аномалиях ===\n", "=== HealthEngine: Conflicts and anomalies report ===\n"));
        fprintf(rep, TEXT_RUEN("Сформирован: %04d-%02d-%02d %02d:%02d:%02d\n", "Generated: %04d-%02d-%02d %02d:%02d:%02d\n"), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        // --- 3. Порядок загрузки модов ---
        int modCount = GetActiveModCount();
        fprintf(rep, TEXT_RUEN("\n--- Порядок загрузки модов: %d ---\n", "\n--- Mod load order: %d ---\n"), modCount);
        for (int i = 0; i < modCount; i++) {
            char modName[260];
            if (GetActiveModName(i, modName, sizeof(modName))) {
                fprintf(rep, "  %d. %s\n", i + 1, modName);
            }
        }
        // --- 4. Таблица конфликтов ---
        int conflictCount = 0;
        fprintf(rep, TEXT_RUEN("\n--- Конфликты (объект изменён более чем одним модом) ---\n", "\n--- Conflicts (object modified by more than one mod) ---\n"));
        for (std::map<std::string, std::vector<std::string>>::const_iterator pair = conflictMap.begin(); pair != conflictMap.end(); ++pair) {
            if (pair->second.size() > 1) {
                conflictCount++;
                std::string modList;
                for (size_t i = 0; i < pair->second.size(); ++i) {
                    modList += pair->second[i];
                    if (i < pair->second.size() - 1) {
                        modList += ", ";
                    }
                }
                fprintf(rep, TEXT_RUEN("  [%d] Объект \"%s\" изменён в модах: %s\n", "  [%d] Object \"%s\" modified by mods: %s\n"), conflictCount, pair->first.c_str(), modList.c_str());
                fprintf(rep, TEXT_RUEN("      -> ПОБЕДИТЕЛЬ (загружен последним): %s\n", "      -> WINNER (loaded last): %s\n"), pair->second.back().c_str());
            }
        }
        if (conflictCount == 0) {
            fprintf(rep, TEXT_RUEN("  Конфликтов не обнаружено.\n", "  No conflicts detected.\n"));
        }
        // --- 5. Сводка из летописи: файлы не найдены ---
        std::map<std::string, int> notFound;
        std::map<std::string, int> errors;
        static LogEvent snap[1024];
        long cursor = 0;  // с самого начала живого ринга (Snapshot сам ограничит)
        for (;;) {
            int n = SnapshotEventsSince(cursor, snap, 1024);
            if (n <= 0) {
                break;
            }
            for (int i = 0; i < n; i++) {
                LogEvent& e = snap[i];
                if (strstr(e.message, TEXT_RUEN("ФАЙЛ НЕ НАЙДЕН", "FILE NOT FOUND")) != NULL) {
                    char path[EVENT_TEXT_MAX];
                    ExtractNotFoundPath(e.message, path, sizeof(path));
                    if (path[0] != 0) {
                        notFound[path]++;
                    }
                }
                if (strstr(e.message, TEXT_RUEN("ОШИБКА", "ERROR")) != NULL || strstr(e.message, TEXT_RUEN("НЕУДАЧА", "FAILURE")) != NULL) {
                    char key[EVENT_NAME_MAX + EVENT_TEXT_MAX + 4];
                    sprintf_s(key, sizeof(key), "%s|%.80s", e.sourceModule, e.message);
                    errors[key]++;
                }
            }
            cursor += n;
            if (n < 1024) {
                break;
            }
        }
        fprintf(rep, TEXT_RUEN("\n--- Файлы, которые игра искала и не нашла (из летописи) ---\n", "\n--- Files the game looked for but did not find (from the event log) ---\n"));
        if (notFound.empty()) {
            fprintf(rep, TEXT_RUEN("  Нет.\n", "  None.\n"));
        } else {
            for (std::map<std::string, int>::const_iterator it = notFound.begin(); it != notFound.end(); ++it) {
                fprintf(rep, TEXT_RUEN("  %s — %d раз(а)\n", "  %s — %d time(s)\n"), it->first.c_str(), it->second);
            }
        }
        fprintf(rep, TEXT_RUEN("\n--- Повторяющиеся ошибки (из летописи) ---\n", "\n--- Recurring errors (from the event log) ---\n"));
        bool anyErr = false;
        for (std::map<std::string, int>::const_iterator it = errors.begin(); it != errors.end(); ++it) {
            if (it->second >= 3) {
                fprintf(rep, TEXT_RUEN("  %d раз(а): %s\n", "  %d time(s): %s\n"), it->second, it->first.c_str());
                anyErr = true;
            }
        }
        if (!anyErr) {
            fprintf(rep, TEXT_RUEN("  Нет.\n", "  None.\n"));
        }
        fprintf(rep, TEXT_RUEN("\n=== Конец отчёта ===\n", "\n=== End of report ===\n"));
        fclose(rep);
        DEEP_SCAN_LOG(TEXT_RUEN("ConflictReporter: Файл отчёта создан: %s", "ConflictReporter: Report file created: %s"), reportPath);
    }
    // --- 6. Главные выводы в лог ---
    int conflictCount = 0;
    for (std::map<std::string, std::vector<std::string>>::const_iterator pair = conflictMap.begin(); pair != conflictMap.end(); ++pair) {
        if (pair->second.size() > 1) {
            conflictCount++;
        }
    }
    if (conflictCount > 0) {
        DEEP_SCAN_LOG(TEXT_RUEN("ConflictReporter: Отчёт завершён. Всего найдено конфликтов: %d", "ConflictReporter: Report complete. Total conflicts found: %d"), conflictCount);
    } else {
        DEEP_SCAN_LOG(TEXT_RUEN("ConflictReporter: Отчёт завершён. Конфликтов не обнаружено.", "ConflictReporter: Report complete. No conflicts detected."));
    }
}
/////////////////////////////////////////////////////////////////////////////