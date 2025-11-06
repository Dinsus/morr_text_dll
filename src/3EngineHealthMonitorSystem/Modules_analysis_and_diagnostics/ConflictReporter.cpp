// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.h"
/////////////////////////////////////////////////////////////////////////////
// GenerateConflictReport
// --------------------------------------------------------------------------
// "Аналитик": анализирует "картотеку" и пишет финальный отчёт.
/////////////////////////////////////////////////////////////////////////////
void GenerateConflictReport(const std::map<std::string, std::vector<std::string>>& conflictMap)
{
    DEEP_SCAN_LOG(
        "ConflictReporter: Генерация отчёта о конфликтах...",
        "ConflictReporter: Generating conflict report..."
    );
    // TODO: Реализовать создание отдельного файла отчёта ModConflicts.txt
    // Для простоты пока выводим в наш основной лог
    int conflictCount = 0;
    for (const auto& pair : conflictMap)
    {
        // Если объект изменялся более чем одним модом - это конфликт!
        if (pair.second.size() > 1)
        {
            conflictCount++;
            std::string modList;
            for(size_t i = 0; i < pair.second.size(); ++i) {
                modList += pair.second[i];
                if (i < pair.second.size() - 1) {
                    modList += ", ";
                }
            }
            // Ограничиваем длину списка модов в логах, чтобы не генерировать сверхдлинные сообщения
            const size_t kMaxModListLogLen = 4096;
            if (modList.size() > kMaxModListLogLen) {
                std::string truncated = modList.substr(0, kMaxModListLogLen - 15) + "...(truncated)";
                DEEP_SCAN_LOG(
                    "КОНФЛИКТ [%d]: Объект '%s' изменён в модах: [%s]",
                    "CONFLICT [%d]: Object '%s' modified by mods: [%s]",
                    conflictCount, pair.first.c_str(), truncated.c_str()
                );
            } else {
                DEEP_SCAN_LOG(
                    "КОНФЛИКТ [%d]: Объект '%s' изменён в модах: [%s]",
                    "CONFLICT [%d]: Object '%s' modified by mods: [%s]",
                    conflictCount, pair.first.c_str(), modList.c_str()
                );
            }
            DEEP_SCAN_LOG(
                "  -> ПОБЕДИТЕЛЬ (загружен последним): %s",
                "  -> WINNER (loaded last): %s",
                pair.second.back().c_str()
            );
        }
    }
    if (conflictCount > 0) {
        DEEP_SCAN_LOG(
            "ConflictReporter: Отчёт о конфликтах завершён. Всего найдено конфликтов: %d",
            "ConflictReporter: Conflict report completed. Total conflicts found: %d",
            conflictCount
        );
    } else {
        DEEP_SCAN_LOG(
            "ConflictReporter: Отчёт о конфликтах завершён. Конфликтов не обнаружено.",
            "ConflictReporter: Conflict report completed. No conflicts detected."
        );
    }
}
/////////////////////////////////////////////////////////////////////////////