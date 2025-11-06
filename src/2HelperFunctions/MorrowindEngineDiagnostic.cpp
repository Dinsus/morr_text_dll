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
        fprintf(logFile, "%s\n", CONSOLE_TEXT(
            "!!! КРИТИЧЕСКАЯ ОШИБКА ДВИЖКА ОБНАРУЖЕНА !!!",
            "!!! CRITICAL ENGINE ERROR DETECTED !!!"
        ));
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

        fprintf(logFile, "%s 0x%X\n", CONSOLE_TEXT(
            "Код исключения:",
            "Exception code:"
        ), exceptionCode);
        fprintf(logFile, "%s 0x%p\n", CONSOLE_TEXT(
            "Адрес сбоя:",
            "Fault address:"
        ), exceptionAddr);
        fprintf(logFile, "%s %s\n", CONSOLE_TEXT(
            "Модуль сбоя:",
            "Fault module:"
        ), moduleName);

        // --- Расширенный список кодов исключений ---
        switch (exceptionCode)
        {
            case EXCEPTION_ACCESS_VIOLATION:
            {
                // --- Детальная информация о нарушении доступа ---
                const char* opType = CONSOLE_TEXT(
                    (pRecord->ExceptionInformation[0] == 0) ? "чтения" : "записи",
                    (pRecord->ExceptionInformation[0] == 0) ? "read" : "write"
                );
                PVOID accessAddr = (PVOID)pRecord->ExceptionInformation[1];
                fprintf(logFile, "%s %s %s 0x%p).\n", CONSOLE_TEXT(
                    "Тип: Нарушение доступа к памяти (попытка",
                    "Type: Memory access violation (attempt to"
                ), opType, CONSOLE_TEXT(
                    "адреса",
                    "address"
                ), accessAddr);
                break;
            }
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Деление на ноль.",
                    "Type: Division by zero."
                ));
                break;
            case EXCEPTION_ILLEGAL_INSTRUCTION:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Недопустимая инструкция процессора.",
                    "Type: Illegal CPU instruction."
                ));
                break;
            case EXCEPTION_STACK_OVERFLOW:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Переполнение стека вызовов (вероятно, бесконечная рекурсия).",
                    "Type: Stack overflow (likely infinite recursion)."
                ));
                break;
            case EXCEPTION_PRIV_INSTRUCTION:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Попытка выполнения привилегированной инструкции.",
                    "Type: Attempt to execute privileged instruction."
                ));
                break;
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Выход за границы массива.",
                    "Type: Array bounds exceeded."
                ));
                break;
            default:
                fprintf(logFile, "%s\n", CONSOLE_TEXT(
                    "Тип: Неизвестное системное исключение.",
                    "Type: Unknown system exception."
                ));
                break;
        }

        // --- 2. Состояние регистров (без изменений) ---
        PCONTEXT context = pExceptionInfo->ContextRecord;
        fprintf(logFile, "\n--- %s ---\n", CONSOLE_TEXT(
            "Состояние процессора (Регистры)",
            "CPU State (Registers)"
        ));
        fprintf(logFile, "EAX: 0x%08X | EBX: 0x%08X | ECX: 0x%08X | EDX: 0x%08X\n", 
                context->Eax, context->Ebx, context->Ecx, context->Edx);
        fprintf(logFile, "ESI: 0x%08X | EDI: 0x%08X | ESP: 0x%08X | EBP: 0x%08X\n", 
                context->Esi, context->Edi, context->Esp, context->Ebp);
        fprintf(logFile, "%s 0x%08X\n", CONSOLE_TEXT(
            "EIP (Адрес сбоя):",
            "EIP (Fault address):"
        ), context->Eip);

        // --- 3. Дамп стека (без изменений) ---
            fprintf(logFile, "\n--- %s ---\n", CONSOLE_TEXT(
            "Трассировка стека вызовов",
            "Call stack trace"
            ));
        std::string stackTrace = GetStackTrace(pExceptionInfo->ContextRecord);
            fprintf(logFile, "%s", stackTrace.c_str());
            fprintf(logFile, "\n============================================================\n");
            fclose(logFile);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
/////////////////////////////////////////////////////////////////////////////