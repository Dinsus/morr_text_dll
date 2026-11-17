// src/2HelperFunctions/MorrowindEngineDiagnostic.cpp - Реализация движка диагностики
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MorrowindEngineDiagnostic.h"
#include <shlwapi.h>
#include <stdio.h>
#include <time.h>
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/StackTracer.h"
// Глобальная переменная для хранения пути к нашему лог-файлу.
// Она нужна, чтобы обработчик исключений знал, куда писать отчёт.
char g_engineLogPath[MAX_PATH] = { 0 };

// --------------------------------------------------------------------------
// SetEngineLogPath (Фаза 1.3): формирует имя отчёта log_session_crash_<ts>.txt
// в текущем каталоге игры (как log_session_Not_Critical_Warnings_*.txt).
// --------------------------------------------------------------------------
void SetEngineLogPath(void)
{
    time_t rawtime;
    struct tm timeinfo;
    time(&rawtime);
    localtime_s(&timeinfo, &rawtime);
    char timeBuffer[80];
    strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d_%H-%M-%S", &timeinfo);
    sprintf_s(g_engineLogPath, MAX_PATH, "log_session_crash_%s.txt", timeBuffer);
}
/////////////////////////////////////////////////////////////////////////////
// GenerateTextualCrashReport
// --------------------------------------------------------------------------
// ГЛАВНАЯ ФУНКЦИЯ-ПЕРЕХВАТЧИК. Вызывается СИСТЕМОЙ в момент КРАША.
/////////////////////////////////////////////////////////////////////////////
LONG WINAPI GenerateTextualCrashReport(LPEXCEPTION_POINTERS pExceptionInfo)
{
    FILE* logFile;
    if (g_engineLogPath[0] != 0 && fopen_s(&logFile, g_engineLogPath, "a") == 0)
    {
        fprintf(logFile, "\n============================================================\n");
        fprintf(logFile, "!!! КРИТИЧЕСКАЯ ОШИБКА ДВИЖКА ОБНАРУЖЕНА !!!\n");
        fprintf(logFile, "============================================================\n");
        // --- 1. Основная информация об ошибке ---
        PEXCEPTION_RECORD pRecord = pExceptionInfo->ExceptionRecord;
        DWORD exceptionCode = pRecord->ExceptionCode;
        PVOID exceptionAddr = pRecord->ExceptionAddress;
        // --- Определяем модуль, в котором произошёл сбой ---
        HMODULE hModule = NULL;
        char moduleName[MAX_PATH] = "Неизвестный модуль";
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCSTR)exceptionAddr, &hModule);
        if (hModule) {
            GetModuleFileNameA(hModule, moduleName, MAX_PATH);
        }

        fprintf(logFile, "Код исключения: 0x%X\n", exceptionCode);
        fprintf(logFile, "Адрес сбоя: 0x%p\n", exceptionAddr);
        fprintf(logFile, "Модуль сбоя: %s\n", moduleName); // <-- ВАЖНЕЙШАЯ ИНФОРМАЦИЯ

        // --- Расширенный список кодов исключений ---
        switch (exceptionCode)
        {
            case EXCEPTION_ACCESS_VIOLATION:
            {
                // --- Детальная информация о нарушении доступа ---
                const char* opType = (pRecord->ExceptionInformation[0] == 0) ? "чтения" : "записи";
                PVOID accessAddr = (PVOID)pRecord->ExceptionInformation[1];
                fprintf(logFile, "Тип: Нарушение доступа к памяти (попытка %s адреса 0x%p).\n", opType, accessAddr);
                break;
            }
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
                fprintf(logFile, "Тип: Деление на ноль.\n");
                break;
            case EXCEPTION_ILLEGAL_INSTRUCTION:
                fprintf(logFile, "Тип: Недопустимая инструкция процессора.\n");
                break;
            case EXCEPTION_STACK_OVERFLOW:
                fprintf(logFile, "Тип: Переполнение стека вызовов (вероятно, бесконечная рекурсия).\n");
                break;
            case EXCEPTION_PRIV_INSTRUCTION:
                fprintf(logFile, "Тип: Попытка выполнения привилегированной инструкции.\n");
                break;
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
                fprintf(logFile, "Тип: Выход за границы массива.\n");
                break;
            default:
                fprintf(logFile, "Тип: Неизвестное системное исключение.\n");
                break;
        }

        // --- 2. Состояние регистров (без изменений) ---
        PCONTEXT context = pExceptionInfo->ContextRecord;
        fprintf(logFile, "\n--- Состояние процессора (Регистры) ---\n");
        fprintf(logFile, "EAX: 0x%08X | EBX: 0x%08X | ECX: 0x%08X | EDX: 0x%08X\n", context->Eax, context->Ebx, context->Ecx, context->Edx);
        fprintf(logFile, "ESI: 0x%08X | EDI: 0x%08X | ESP: 0x%08X | EBP: 0x%08X\n", context->Esi, context->Edi, context->Esp, context->Ebp);
        fprintf(logFile, "EIP (Адрес сбоя): 0x%08X\n", context->Eip);

        // --- 3. Дамп стека (без изменений) ---
        std::string stackTrace = GetStackTrace(pExceptionInfo->ContextRecord);
            fprintf(logFile, "%s", stackTrace.c_str());
            fprintf(logFile, "\n============================================================\n");
            fclose(logFile);
    }
    return EXCEPTION_CONTINUE_SEARCH; // Продолжаем поиск обработчика (Фаза 1.3)
}
/////////////////////////////////////////////////////////////////////////////