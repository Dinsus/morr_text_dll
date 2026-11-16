// include/Headers_2HelperFunctions/AngelLogger.h - Заголовок логгера Angel
#pragma once
//////////////////////////////////////////////////////////////////////
// --- Удобный макрос для логирования ---
//////////////////////////////////////////////////////////////////////
// Используйте ANGEL_LOG("fmt", args...) в коде для автоматической подстановки функции/файла/строки.
#define ANGEL_LOG(...) LogAngel(__func__, __FILE__, __LINE__, __VA_ARGS__)

// Основная функция логирования, определение в AngelLogger.cpp
void PRIVATE LogAngel(const char* functionName, const char* sourceFile, int line, const char* format, ...);
//////////////////////////////////////////////////////////////////////