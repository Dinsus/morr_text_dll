// include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.h
#pragma once
#include <vector>
#include <string>
#include <map>

// Функция, которая принимает "Карту Конфликтов" и генерирует по ней отчёт.
void GenerateConflictReport(const std::map<std::string, std::vector<std::string>>& conflictMap);
/////////////////////////////////////////////////////////////////////////////