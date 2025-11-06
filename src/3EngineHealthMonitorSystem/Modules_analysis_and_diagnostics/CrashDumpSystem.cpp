// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.h"
#include <shlwapi.h>
#include <dbghelp.h> // Подключаем библиотеку для работы с дампами
#include <stdio.h>
#include <time.h>
#include "Headers_2HelperFunctions/MorrowindEngineDiagnostic.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"
/////////////////////////////////////////////////////////////////////////////
// AngelCrashHandler
// --------------------------------------------------------------------------
// ГЛАВНАЯ ФУНКЦИЯ-ПЕРЕХВАТЧИК. Вызывается СИСТЕМОЙ в момент КРАША.
/////////////////////////////////////////////////////////////////////////////
static LONG WINAPI AngelCrashHandler(LPEXCEPTION_POINTERS pExceptionInfo)
{
    // --- ШАГ 0: ВЫЗЫВАЕМ "ПАРАМЕДИКА" ДЛЯ БЫСТРОГО ОТЧЁТА ---
    // Прежде чем делать что-либо ещё, мы создаём простой текстовый лог.
    GenerateTextualCrashReport(pExceptionInfo);

    DEEP_SCAN_LOG(
        "!!! КРИТИЧЕСКАЯ ОШИБКА ДВИЖКА ОБНАРУЖЕНА !!! Начинаю создание аварийного дампа...", 
        "!!! CRITICAL ENGINE ERROR DETECTED !!! Starting emergency dump creation..."
    );

    // --- 1. Подготовка пути и имени файла дампа ---
    char dllPath[MAX_PATH];
    char dumpPath[MAX_PATH];
    extern HMODULE g_hModule;
    GetModuleFileNameA(g_hModule, dllPath, MAX_PATH);
    PathRemoveFileSpecA(dllPath);
    PathCombineA(dumpPath, dllPath, "text_DLL");
    CreateDirectoryA(dumpPath, NULL);
    PathCombineA(dumpPath, dumpPath, "CrashDumps"); // Создаём отдельную папку для дампов
    CreateDirectoryA(dumpPath, NULL);
    time_t rawtime;
    struct tm timeinfo;
    time(&rawtime);
    localtime_s(&timeinfo, &rawtime);
    char timeBuffer[80];
    strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d_%H-%M-%S", &timeinfo);
    char finalDumpPath[MAX_PATH];
    sprintf_s(finalDumpPath, MAX_PATH, "%s\\Morrowind_Crash_%s.dmp", dumpPath, timeBuffer);

    DEEP_SCAN_LOG(
        "Путь для сохранения дампа: %s", 
        "Dump save path: %s", 
        finalDumpPath
    );

    // --- 2. Создание файла дампа ---
    HANDLE hDumpFile = CreateFileA(finalDumpPath, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hDumpFile != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION dumpInfo;
        dumpInfo.ThreadId = GetCurrentThreadId();
        dumpInfo.ExceptionPointers = pExceptionInfo;
        dumpInfo.ClientPointers = TRUE;
        // --- 3. ЗАПИСЬ ДАМПА ---
        // Это - сердце "Патологоанатома". Мы делаем полный снимок памяти.
        BOOL success = MiniDumpWriteDump(
            GetCurrentProcess(),
            GetCurrentProcessId(),
            hDumpFile,
            MiniDumpWithDataSegs, // Включаем все сегменты данных, как советовала Звезда
            &dumpInfo,
            NULL,
            NULL
        );
        if (success) {
            DEEP_SCAN_LOG(
                "Аварийный дамп успешно создан.", 
                "Emergency dump successfully created."
            );
        } else {
            DEEP_SCAN_LOG(
                "ОШИБКА: MiniDumpWriteDump не сработал!%s", 
                "ERROR: MiniDumpWriteDump failed!%s", 
                GetLastErrorString()
            );
        }
        CloseHandle(hDumpFile);
    }
    else
    {
        DEEP_SCAN_LOG(
            "КРИТИЧЕСКАЯ ОШИБКА: Не удалось создать файл для дампа!%s", 
            "CRITICAL ERROR: Failed to create dump file!%s", 
            GetLastErrorString()
        );
    }
    // Возвращаем управление, чтобы система могла показать стандартное окно "приложение не отвечает"
    return EXCEPTION_CONTINUE_SEARCH;
}
/////////////////////////////////////////////////////////////////////////////
// InitCrashDumpSystem
// --------------------------------------------------------------------------
// Активирует "Патологоанатома".
/////////////////////////////////////////////////////////////////////////////
void InitCrashDumpSystem()
{
    // Устанавливаем наш обработчик как главный по перехвату всех необработанных исключений.
    SetUnhandledExceptionFilter(AngelCrashHandler);
    DEEP_SCAN_LOG("Система Аварийных Дампов активирована. 'Патологоанатом' на дежурстве.", 
        "Emergency Dump System activated. 'Pathologist' is on duty.");
}
/////////////////////////////////////////////////////////////////////////////