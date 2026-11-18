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
#include "Headers_2HelperFunctions/AngelLogger.h" // Фаза 1.1: FlushAngelLogs при краше
#include "Headers_2HelperFunctions/ErrorUtils.h"
#include "MinHook.h" // Фаза 1.2: MH_DisableHook(MH_ALL_HOOKS) в краш-обработчике
/////////////////////////////////////////////////////////////////////////////
// AngelCrashHandler
// --------------------------------------------------------------------------
// ГЛАВНАЯ ФУНКЦИЯ-ПЕРЕХВАТЧИК. Вызывается СИСТЕМОЙ в момент КРАША.
/////////////////////////////////////////////////////////////////////////////
static LONG WINAPI AngelCrashHandler(LPEXCEPTION_POINTERS pExceptionInfo)
{
    // --- ШАГ -1 (Фаза 4.4d): ОБРАБОТКА DBG_PRINTEXCEPTION_C ---
    // OutputDebugStringA на Windows 10/11 ВСЕГДА вызывает RaiseException(0x40010006),
    // а системный UnhandledExceptionFilter для этого кода возвращает CONTINUE_EXECUTION.
    // Наш фильтр подменяет системный, поэтому обязан воспроизвести эту ветку,
    // иначе любой дебаг-вывод убивает игру (дамп 25344).
    if (pExceptionInfo != NULL && pExceptionInfo->ExceptionRecord != NULL &&
        pExceptionInfo->ExceptionRecord->ExceptionCode == 0x40010006)
    {
        return EXCEPTION_CONTINUE_EXECUTION;
    }

    // --- ШАГ 0.0: СНИМАЕМ ВСЕ ХУКИ СКАНЕРА (Фаза 1.2) ---
    // Обработка краша не должна идти через наши же детуры: fopen отчёта и дампа,
    // флаш логов и аллокации вызывали бы CreateFileA/HeapAlloc и вторичный AV
    // прямо внутри фильтра (тихая смерть без отчёта и WER-дампа).
    if (g_minHookInitialized)
    {
        MH_DisableHook(MH_ALL_HOOKS);
    }
    // --- ШАГ 0.5: ВЫПИСЫВАЕМ НАКОПЛЕННЫЙ ЛОГ (Фаза 1.1) ---
    // В аварийном режиме: без аллокаций и без ожидания чужого замка.
    // Так последние события перед крашем не потеряются в буфере.
    FlushAngelLogs(true);
    // --- ШАГ 0: ВЫЗЫВАЕМ "ПАРАМЕДИКА" ДЛЯ БЫСТРОГО ОТЧЁТА ---
    // Прежде чем делать что-либо ещё, мы создаём простой текстовый лог.
    GenerateTextualCrashReport(pExceptionInfo);
    DEEP_SCAN_LOG("!!! КРИТИЧЕСКАЯ ОШИБКА ДВИЖКА ОБНАРУЖЕНА !!! Начинаю создание аварийного дампа...");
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
    DEEP_SCAN_LOG("Путь для сохранения дампа: %s", finalDumpPath);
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
            DEEP_SCAN_LOG("Аварийный дамп успешно создан.");
        } else {
            DEEP_SCAN_LOG("ОШИБКА: MiniDumpWriteDump не сработал!%s", GetLastErrorString());
        }
        CloseHandle(hDumpFile);
    }
    else
    {
        DEEP_SCAN_LOG("КРИТИЧЕСКАЯ ОШИБКА: Не удалось создать файл для дампа!%s", GetLastErrorString());
    }
    // --- ШАГ 4: Дописываем в отчёт, где лежит дамп (Фаза 1.3) ---
    if (g_engineLogPath[0] != 0)
    {
        FILE* reportFile = NULL;
        if (fopen_s(&reportFile, g_engineLogPath, "a") == 0)
        {
            fprintf(reportFile, "Аварийный дамп: %s", finalDumpPath);
            fclose(reportFile);
        }
    }
    // Выписываем и строки, созданные самим краш-обработчиком (Фаза 1.1).
    FlushAngelLogs(true);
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
    // Формируем путь отчёта о краше (Фаза 1.3): log_session_crash_<ts>.txt в каталоге игры.
    SetEngineLogPath();
    DEEP_SCAN_LOG("Путь отчёта о краше: %s", g_engineLogPath);
    // Устанавливаем наш обработчик как главный по перехвату всех необработанных исключений.
    SetUnhandledExceptionFilter(AngelCrashHandler);
    DEEP_SCAN_LOG("Система Аварийных Дампов активирована. 'Патологоанатом' на дежурстве.");
}
/////////////////////////////////////////////////////////////////////////////
