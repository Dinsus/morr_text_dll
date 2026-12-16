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
// AngelCrashHandler (naked-обёртка) + AngelCrashHandlerBody
// --------------------------------------------------------------------------
// ГЛАВНАЯ ФУНКЦИЯ-ПЕРЕХВАТЧИК. Вызывается СИСТЕМОЙ в момент КРАША.
// HealthEngine3: краш может случиться при исчерпании основного стека
// (0xC00000FD) или ВНУТРИ самого обработчика (вложенное исключение).
// Поэтому: (1) обработчик работает на отдельном статическом аварийном стеке,
// (2) гард повторного входа отсекает вложенные вызовы ДО переключения стека,
// (3) ветка DBG_PRINTEXCEPTION_C проверяется до гарда - она возвращает
// CONTINUE_EXECUTION, и процесс продолжает жить.
/////////////////////////////////////////////////////////////////////////////
__declspec(align(16)) static char g_crashStack[512 * 1024];
static volatile LONG g_inCrashHandler = 0;
static LONG WINAPI AngelCrashHandlerBody(LPEXCEPTION_POINTERS pExceptionInfo);

__declspec(naked) static LONG WINAPI AngelCrashHandler(LPEXCEPTION_POINTERS pExceptionInfo)
{
    __asm
    {
        // --- ШАГ -1 (Фаза 4.4d): ОБРАБОТКА DBG_PRINTEXCEPTION_C ---
        // OutputDebugStringA на Windows 10/11 ВСЕГДА вызывает RaiseException(0x40010006),
        // а системный UnhandledExceptionFilter для этого кода возвращает CONTINUE_EXECUTION.
        // Наш фильтр подменяет системный, поэтому обязан воспроизвести эту ветку,
        // иначе любой дебаг-вывод убивает игру (дамп 25344).
        mov  ecx, [esp + 4]            ; ecx = pExceptionInfo
        test ecx, ecx
        jz   not_dbg_print
        mov  eax, [ecx]                ; ExceptionRecord
        test eax, eax
        jz   not_dbg_print
        cmp  dword ptr [eax], 40010006h
        jne  not_dbg_print
        mov  eax, EXCEPTION_CONTINUE_EXECUTION
        ret  4
not_dbg_print:
        // --- ГАРД ПОВТОРНОГО ВХОДА (HealthEngine3) ---
        // Если исключение случилось ВНУТРИ нашего обработчика, вложенный вызов
        // фильтра рекурсивно исчерпывал стек и умирал на push (offset 0x12d1f).
        mov  eax, 1
        xchg dword ptr [g_inCrashHandler], eax
        test eax, eax
        jnz  already_in_handler
        // --- ПЕРЕКЛЮЧАЕМСЯ НА АВАРИЙНЫЙ СТЕК ---
        mov  ecx, [esp + 4]            ; ecx = pExceptionInfo (на исходном стеке)
        mov  edx, esp                  ; edx = исходный esp (для восстановления)
        mov  eax, OFFSET g_crashStack
        add  eax, 512 * 1024 - 16
        mov  esp, eax
        push ecx
        call AngelCrashHandlerBody
        mov  esp, edx
        ret  4
already_in_handler:
        mov  eax, EXCEPTION_CONTINUE_SEARCH
        ret  4
    }
}

static LONG WINAPI AngelCrashHandlerBody(LPEXCEPTION_POINTERS pExceptionInfo)
{
    // --- ШАГ 0.0: СНИМАЕМ ВСЕ ХУКИ СКАНЕРА (Фаза 1.2) ---
    // Обработка краша не должна идти через наши же детуры: fopen отчёта и дампа,
    // флаш логов и аллокации вызывали бы CreateFileA/HeapAlloc и вторичный AV
    // прямо внутри фильтра (тихая смерть без отчёта и WER-дампа).
    if (g_minHookInitialized)
    {
        MH_DisableHook(MH_ALL_HOOKS);
    }
    // --- ШАГ 0: ВЫЗЫВАЕМ "ПАРАМЕДИКА" ДЛЯ БЫСТРОГО ОТЧЁТА (HealthEngine3: ПЕРВЫМ) ---
    // Текстовый отчёт содержит код и адрес ИСХОДНОГО исключения - главный
    // диагностический след. Пишем его ДО флаша логов, чтобы он не потерялся.
    GenerateTextualCrashReport(pExceptionInfo);
    // --- ШАГ 0.5: ВЫПИСЫВАЕМ НАКОПЛЕННЫЙ ЛОГ (Фаза 1.1) ---
    // В аварийном режиме: без аллокаций и без ожидания чужого замка.
    // Так последние события перед крашем не потеряются в буфере.
    FlushAngelLogs(true);
    DEEP_SCAN_LOG(TEXT_RUEN("!!! КРИТИЧЕСКАЯ ОШИБКА ДВИЖКА ОБНАРУЖЕНА !!! Начинаю создание аварийного дампа...", "!!! CRITICAL ENGINE ERROR DETECTED !!! Starting crash dump creation..."));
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
    DEEP_SCAN_LOG(TEXT_RUEN("Путь для сохранения дампа: %s", "Dump save path: %s"), finalDumpPath);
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
            DEEP_SCAN_LOG(TEXT_RUEN("Аварийный дамп успешно создан.", "Crash dump created successfully."));
        } else {
            DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: MiniDumpWriteDump не сработал!%s", "ERROR: MiniDumpWriteDump failed!%s"), GetLastErrorString());
        }
        CloseHandle(hDumpFile);
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("КРИТИЧЕСКАЯ ОШИБКА: Не удалось создать файл для дампа!%s", "CRITICAL ERROR: Failed to create dump file!%s"), GetLastErrorString());
    }
    // --- ШАГ 4: Дописываем в отчёт, где лежит дамп (Фаза 1.3) ---
    if (g_engineLogPath[0] != 0)
    {
        FILE* reportFile = NULL;
        if (fopen_s(&reportFile, g_engineLogPath, "a") == 0)
        {
            fprintf(reportFile, TEXT_RUEN("Аварийный дамп: %s", "Crash dump: %s"), finalDumpPath);
            fclose(reportFile);
        }
    }
    // Выписываем и строки, созданные самим краш-обработчиком (Фаза 1.1).
    FlushAngelLogs(true);
    // Возвращаем управление, чтобы система могла показать стандартное окно "приложение не отвечает"
    return EXCEPTION_CONTINUE_SEARCH;
}
/////////////////////////////////////////////////////////////////////////////
// ЛОВУШКА «ТИХОГО ВЫХОДА» (HealthEngine3 G.3)
// --------------------------------------------------------------------------
// Вылет загрузки из главного меню (13:28/13:36/13:45) НЕ порождал дамп:
// UnhandledExceptionFilter был установлен всегда, но не срабатывал. Значит,
// игра умирает тихо — через ExitProcess/TerminateProcess/msvcrt!exit/_exit
// (после съеденного SEH-исключения или напрямую). Ловим эти точки, пишем
// вызывающего (_ReturnAddress) и снимаем дамп «на горячем» ДО ухода.
/////////////////////////////////////////////////////////////////////////////
static BOOL(WINAPI* pOriginal_ExitProcess)(UINT) = NULL;
static BOOL(WINAPI* pOriginal_TerminateProcess)(HANDLE, UINT) = NULL;
static void(__cdecl* pOriginal_MsvcrtExit)(int) = NULL;
static void(__cdecl* pOriginal_MsvcrtExit2)(int) = NULL;
static volatile LONG g_inExitDump = 0;

// G.8 (29.11.2026): мод «Expeditious Exit» (MWSE, NullCascade\exit) при штатном
// выходе из меню зовёт os.exit() -> ExitProcess(1) прямо из MWSE.dll, минуя
// движковый теардаун. Это НЕ краш. Проверяем, лежит ли вызывающий внутри
// образа MWSE.dll (base + SizeOfImage из PE-заголовков), чтобы не снимать
// ложный дамп на каждый выход игрока.
static bool IsCallerInMWSE(DWORD caller)
{
    if (caller == 0)
        return false;
    HMODULE hMwse = GetModuleHandleA("MWSE.dll");
    if (hMwse == NULL)
        return false;
    const BYTE* base = (const BYTE*)hMwse;
    if (IsBadReadPtr(base, sizeof(IMAGE_DOS_HEADER)))
        return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    if (IsBadReadPtr(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS)))
        return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return false;
    DWORD size = nt->OptionalHeader.SizeOfImage;
    return caller >= (DWORD)(DWORD_PTR)base && caller < (DWORD)(DWORD_PTR)base + size;
}

static void WriteSilentExitReport(const char* what, DWORD code, DWORD caller, DWORD threadId)
{
    // Пишем В ОБХОД AngelLogger: при тихом выходе буфер логгера может не дожить до флаша.
    char dllPath[MAX_PATH];
    extern HMODULE g_hModule;
    GetModuleFileNameA(g_hModule, dllPath, MAX_PATH);
    PathRemoveFileSpecA(dllPath);
    char reportPath[MAX_PATH];
    PathCombineA(reportPath, dllPath, "text_DLL");
    CreateDirectoryA(reportPath, NULL);
    PathCombineA(reportPath, reportPath, "log_SilentExit.txt");
    FILE* f = NULL;
    if (fopen_s(&f, reportPath, "a") == 0)
    {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, TEXT_RUEN("%02d:%02d:%02d %s: код=0x%X, вызывающий=0x%08X, поток=%u\r\n", "%02d:%02d:%02d %s: code=0x%X, caller=0x%08X, thread=%u\r\n"),
            st.wHour, st.wMinute, st.wSecond, what, code, caller, threadId);
        fclose(f);
    }
    FlushAngelLogs(true);
    // G.8: вызывающий внутри MWSE.dll = штатный force-exit мода Expeditious Exit
    // (NullCascade\exit). Дамп не снимаем (ложная тревога), пометку в лог пишем.
    if (IsCallerInMWSE(caller))
    {
        FILE* f2 = NULL;
        if (fopen_s(&f2, reportPath, "a") == 0)
        {
            SYSTEMTIME st2;
            GetLocalTime(&st2);
            fprintf(f2, TEXT_RUEN("%02d:%02d:%02d   -> MWSE force-exit (Expeditious Exit): дамп не снимаю.\r\n", "%02d:%02d:%02d   -> MWSE force-exit (Expeditious Exit): dump skipped.\r\n"),
                st2.wHour, st2.wMinute, st2.wSecond);
            fclose(f2);
        }
        return;
    }

    // Снимок памяти без exception-info (исключения могло и не быть — тихий выход).
    char dumpPath[MAX_PATH];
    PathCombineA(dumpPath, dllPath, "text_DLL");
    CreateDirectoryA(dumpPath, NULL);
    PathCombineA(dumpPath, dumpPath, "CrashDumps");
    CreateDirectoryA(dumpPath, NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char finalDumpPath[MAX_PATH];
    sprintf_s(finalDumpPath, MAX_PATH, "%s\\Morrowind_SilentExit_%02d%02d%02d_%02d%02d%02d.dmp", dumpPath,
        st.wYear % 100, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    HANDLE h = CreateFileA(finalDumpPath, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE)
    {
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), h, MiniDumpNormal, NULL, NULL, NULL);
        CloseHandle(h);
    }
}

static void WINAPI Detour_ExitProcess(UINT uExitCode)
{
    if (InterlockedExchange(&g_inExitDump, 1) == 0)
        WriteSilentExitReport("ExitProcess", uExitCode, (DWORD)_ReturnAddress(), GetCurrentThreadId());
    pOriginal_ExitProcess(uExitCode);
}

static BOOL WINAPI Detour_TerminateProcess(HANDLE hProcess, UINT uExitCode)
{
    if (InterlockedExchange(&g_inExitDump, 1) == 0)
        WriteSilentExitReport("TerminateProcess", uExitCode, (DWORD)_ReturnAddress(), GetCurrentThreadId());
    return pOriginal_TerminateProcess(hProcess, uExitCode);
}

static void __cdecl Detour_MsvcrtExit(int code)
{
    if (InterlockedExchange(&g_inExitDump, 1) == 0)
        WriteSilentExitReport("msvcrt!exit", (DWORD)code, (DWORD)_ReturnAddress(), GetCurrentThreadId());
    pOriginal_MsvcrtExit(code);
}

static void __cdecl Detour_MsvcrtExit2(int code)
{
    if (InterlockedExchange(&g_inExitDump, 1) == 0)
        WriteSilentExitReport("msvcrt!_exit", (DWORD)code, (DWORD)_ReturnAddress(), GetCurrentThreadId());
    pOriginal_MsvcrtExit2(code);
}
/////////////////////////////////////////////////////////////////////////////
// InitCrashDumpSystem
// --------------------------------------------------------------------------
// Активирует "Патологоанатома".
/////////////////////////////////////////////////////////////////////////////
void InitCrashDumpSystem()
{
    // v1.1e: ключ MorrowindEngineDiagnostic=0 означает "выключен = тишина":
    // фильтр не ставится, отчёт и дампы не пишутся, DEEP_SCAN_LOG не работает.
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineDiagnostic", 0, ".\\Angel.ini") == 0)
    {
        return;
    }
    // Формируем путь отчёта о краше (Фаза 1.3): log_session_crash_<ts>.txt в каталоге игры.
    SetEngineLogPath();
    DEEP_SCAN_LOG(TEXT_RUEN("Путь отчёта о краше: %s", "Crash report path: %s"), g_engineLogPath);
    // Устанавливаем наш обработчик как главный по перехвату всех необработанных исключений.
    SetUnhandledExceptionFilter(AngelCrashHandler);
    DEEP_SCAN_LOG(TEXT_RUEN("Система Аварийных Дампов активирована. 'Патологоанатом' на дежурстве.", "Crash Dump System activated. 'Pathologist' on duty."));
}
/////////////////////////////////////////////////////////////////////////////
// InstallSilentExitTrap (HealthEngine3 G.3)
// --------------------------------------------------------------------------
// Ставит хуки на ExitProcess/TerminateProcess/msvcrt!exit/_exit и вызывается
// В КОНЦЕ InitCoreScanner, ПОСЛЕ успешной инициализации MinHook и всех
// мониторов. УРОК (дамп 14:10:42): если вызвать MH_Initialize отсюда ДО
// InitCoreScanner, повторный MH_Initialize в CoreScanner возвращает ошибку,
// а MH_Uninitialize в Shutdown освобождает trampoline-буферы уже стоящих
// хуков — прыжок в мусор и краш на старте. Поэтому: никакого MH_Initialize
// здесь — только проверка g_minHookInitialized.
/////////////////////////////////////////////////////////////////////////////
void InstallSilentExitTrap()
{
    // v1.1e: ловушка тихого выхода ставится только при включённой диагностике
    // (MorrowindEngineDiagnostic=1). При 0 — тихий выход: ни хуков, ни
    // log_SilentExit.txt, ни CrashDumps\*.dmp.
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineDiagnostic", 0, ".\\Angel.ini") == 0)
    {
        return;
    }
    static bool s_exitHooksDone = false;
    if (s_exitHooksDone)
        return;
    if (!g_minHookInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Ловушка тихого выхода ПРОПУЩЕНА: MinHook ещё не инициализирован.", "Silent exit trap SKIPPED: MinHook is not initialized yet."));
        return;
    }
    HMODULE hK32 = GetModuleHandleA("kernel32.dll");
    HMODULE hCrt = GetModuleHandleA("msvcrt.dll");
    if (hK32 != NULL)
    {
        LPVOID p1 = (LPVOID)GetProcAddress(hK32, "ExitProcess");
        if (p1 != NULL && MH_CreateHook(p1, Detour_ExitProcess, (LPVOID*)&pOriginal_ExitProcess) == MH_OK)
            MH_EnableHook(p1);
        LPVOID p2 = (LPVOID)GetProcAddress(hK32, "TerminateProcess");
        if (p2 != NULL && MH_CreateHook(p2, Detour_TerminateProcess, (LPVOID*)&pOriginal_TerminateProcess) == MH_OK)
            MH_EnableHook(p2);
    }
    if (hCrt != NULL)
    {
        LPVOID p3 = (LPVOID)GetProcAddress(hCrt, "exit");
        if (p3 != NULL && MH_CreateHook(p3, Detour_MsvcrtExit, (LPVOID*)&pOriginal_MsvcrtExit) == MH_OK)
            MH_EnableHook(p3);
        LPVOID p4 = (LPVOID)GetProcAddress(hCrt, "_exit");
        if (p4 != NULL && MH_CreateHook(p4, Detour_MsvcrtExit2, (LPVOID*)&pOriginal_MsvcrtExit2) == MH_OK)
            MH_EnableHook(p4);
    }
    s_exitHooksDone = true;
    DEEP_SCAN_LOG(TEXT_RUEN("Ловушка тихого выхода установлена: ExitProcess/TerminateProcess/msvcrt!exit/_exit.", "Silent exit trap installed: ExitProcess/TerminateProcess/msvcrt!exit/_exit."));
}
/////////////////////////////////////////////////////////////////////////////
