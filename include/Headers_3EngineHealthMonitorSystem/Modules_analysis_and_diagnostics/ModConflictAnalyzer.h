// include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h
#pragma once

// Функция для инициализации и активации Анализатора Конфликтов
void InitModConflictAnalyzer();

// Функция для корректного отключения Анализатора
void ShutdownModConflictAnalyzer();

// --- Фаза 3.3: порядок загрузки модов (для CorrelationEngine) ---
// Возвращает число активных модов в порядке загрузки (Morrowind.ini).
int GetActiveModCount();

// Копирует имя мода с индексом index (0..count-1) в out. Возвращает true при успехе.
bool GetActiveModName(int index, char* out, size_t outSize);
/////////////////////////////////////////////////////////////////////////////