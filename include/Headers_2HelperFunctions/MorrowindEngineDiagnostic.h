// include/Headers_2HelperFunctions/MorrowindEngineDiagnostic.h
#pragma once
#include <windows.h> // Нужно для LPEXCEPTION_POINTERS

// Объявляем нашу функцию для создания текстового отчёта
LONG WINAPI GenerateTextualCrashReport(LPEXCEPTION_POINTERS pExceptionInfo);

// Глобальный путь к отчёту о краше (log_session_crash_<ts>.txt), заполняется в InitCrashDumpSystem (Фаза 1.3).
extern char g_engineLogPath[MAX_PATH];
// Формирует имя отчёта с меткой времени сессии (Фаза 1.3).
void SetEngineLogPath(void);
/////////////////////////////////////////////////////////////////////////////