// include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/MemoryLeakAnalyzer.h
#pragma once

// "Ищейка" (MemoryLeakAnalyzer): фоновый поток, следящий за WorkingSet
// и связывающий всплески памяти с событиями загрузки клеток/текстур/сейвов.

void InitMemoryLeakAnalyzer();
void ShutdownMemoryLeakAnalyzer();