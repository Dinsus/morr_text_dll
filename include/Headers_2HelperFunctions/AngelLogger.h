// include/Headers_2HelperFunctions/AngelLogger.h - Заголовок логгера Angel
#pragma once
//////////////////////////////////////////////////////////////////////
// --- Удобный макрос для логирования ---
//////////////////////////////////////////////////////////////////////
// Используйте ANGEL_LOG("fmt", args...) в коде для автоматической подстановки функции/файла/строки.
// Используйте ANGEL_LOG("fmt_ru", "fmt_en", args...) для билингвального логирования
#define ANGEL_LOG(format_ru, format_en, ...) LogAngel(__func__, __FILE__, __LINE__, format_ru, format_en, __VA_ARGS__)

// Основная функция логирования, определение в AngelLogger.cpp
void PRIVATE LogAngel(const char* functionName, const char* sourceFile, int line, 
                    const char* format_ru, const char* format_en, ...);
//////////////////////////////////////////////////////////////////////