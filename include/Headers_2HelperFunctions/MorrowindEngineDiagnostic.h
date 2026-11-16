// include/Headers_2HelperFunctions/MorrowindEngineDiagnostic.h
#pragma once
#include <windows.h> // Нужно для LPEXCEPTION_POINTERS

// Объявляем нашу функцию для создания текстового отчёта
LONG WINAPI GenerateTextualCrashReport(LPEXCEPTION_POINTERS pExceptionInfo);
/////////////////////////////////////////////////////////////////////////////