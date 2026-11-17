// src/3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.h"
#include "MinHook.h"
// --- 1. Создаём "память" для хранения оригинальных функций ---
// Нам нужно сохранить указатели на настоящие CreateFileA/CreateFileW, чтобы вызывать их после нашей работы.
typedef HANDLE(WINAPI* CREATEFILEA_T)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI* CREATEFILEW_T)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
CREATEFILEA_T pOriginal_CreateFileA = NULL;
CREATEFILEW_T pOriginal_CreateFileW = NULL;
static volatile bool g_inFileDetour = false; // Фаза 1.2: НЕ __declspec(thread)! CreateFileA может вызваться из ранней
// инициализации потока (LdrpGetNewTlsVector), когда TLS-вектор потока ещё не создан - доступ
// к TLS-переменной даст AV по нулевому __tls_array (см. MemoryMonitor.cpp).
// Фаза 1.4: лимиты логирования, чтобы не топить кучу CRT-вызовами во время
// горячей загрузки игры (FS+MEM вместе проявляли баг кучи Morrowind - краш
// в LFH-аллокаторе). Первые N вызовов логируются, дальше - только счётчики.
static const LONG kFsLogLimit = 200;   // лимит детальных логов успешных вызовов
static const LONG kFsErrLogLimit = 50; // лимит детальных логов ошибок
static volatile LONG g_fsCalls = 0;    // всего вызовов CreateFileA/W
static volatile LONG g_fsErrors = 0;   // из них неудачных
static volatile LONG g_fsNotFound = 0; // из них "файл не найден" (ERROR_FILE_NOT_FOUND/PATH_NOT_FOUND)
static volatile LONG g_fsLogged = 0;   // сколько уже залогировано детально
static volatile LONG g_fsErrLogged = 0; // сколько ошибок уже залогировано детально
// Фаза 2.1: префиксы системных путей - такие вызовы СЧИТАЕМ, но НЕ логируем
// детально (это шум Windows/рантайма, а не работа игры с ресурсами).
static char g_winDir[248] = { 0 };      // C:\Windows (реальный, с диска)
static char g_progFiles[248] = { 0 };   // Program Files
static char g_progFilesX86[248] = { 0 };// Program Files (x86)
static char g_tempPath[248] = { 0 };    // %TEMP%
static char g_ownTextDir[248] = { 0 };  // <каталог exe>\text_DLL - наши собственные логи/дампы
static size_t g_winDirLen = 0, g_progFilesLen = 0, g_progFilesX86Len = 0, g_tempPathLen = 0, g_ownTextDirLen = 0;
/////////////////////////////////////////////////////////////////////////////
// FsIsSystemPath
// --------------------------------------------------------------------------
// Быстрая проверка: системный ли это путь (по префиксу, без учёта регистра).
// Используется, чтобы не засорять диагностику шумом рантайма.
/////////////////////////////////////////////////////////////////////////////
static bool FsIsSystemPath(const char* path)
{
    if (path == NULL) return false;
    if (g_winDirLen && _strnicmp(path, g_winDir, g_winDirLen) == 0) return true;
    if (g_progFilesLen && _strnicmp(path, g_progFiles, g_progFilesLen) == 0) return true;
    if (g_progFilesX86Len && _strnicmp(path, g_progFilesX86, g_progFilesX86Len) == 0) return true;
    if (g_tempPathLen && _strnicmp(path, g_tempPath, g_tempPathLen) == 0) return true;
    if (g_ownTextDirLen && _strnicmp(path, g_ownTextDir, g_ownTextDirLen) == 0) return true;
    return false;
}
/////////////////////////////////////////////////////////////////////////////
// FsPreLog / FsPostLog
// --------------------------------------------------------------------------
// Общая логика для CreateFileA и CreateFileW: шаг А (до вызова оригинала)
// решает, логировать ли детально; шаг В (после) разбирает результат.
/////////////////////////////////////////////////////////////////////////////
static void FsPreLog(const char* path, LONG* callNo, bool* logThis)
{
    *callNo = InterlockedIncrement(&g_fsCalls);
    // Детально пишем только первые kFsLogLimit вызовов И только не-системные пути.
    *logThis = (*callNo <= kFsLogLimit) && !FsIsSystemPath(path);
    if (*logThis)
    {
        InterlockedIncrement(&g_fsLogged);
        DEEP_SCAN_LOG("Перехвачен вызов CreateFile. Файл: \"%s\"", path);
    }
}
static void FsPostLog(HANDLE hFile, const char* path, bool logThis)
{
    if (hFile == INVALID_HANDLE_VALUE)
    {
        // Ошибки логируем детально только первые kFsErrLogLimit (Фаза 1.4),
        // дальше - счётчик. Морровинд нормально "промахивается" мимо файлов,
        // сотни ошибок CREATE - штатное поведение поиска ресурсов.
        InterlockedIncrement(&g_fsErrors);
        if (InterlockedIncrement(&g_fsErrLogged) <= kFsErrLogLimit)
        {
            DWORD errorCode = GetLastError();
            // Фаза 2.1: отдельно помечаем "файл не найден" - это самый частый
            // и самый информативный для моддера случай (игра искала ресурс
            // и не нашла). Для него не нужен длинный системный текст.
            if (errorCode == ERROR_FILE_NOT_FOUND || errorCode == ERROR_PATH_NOT_FOUND)
            {
                InterlockedIncrement(&g_fsNotFound);
                DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. ФАЙЛ НЕ НАЙДЕН (код %lu). Искали: \"%s\"",
                    errorCode, path);
            }
            else
            {
                char errorMsg[256];
                FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                    NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                    errorMsg, sizeof(errorMsg), NULL);
                DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: %lu - %s", errorCode, errorMsg);
            }
        }
    }
    else
    {
        // Успех логируем только если вызов попал в лимит детального лога (Фаза 1.4).
        if (logThis)
        {
            DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: УСПЕХ. Хэндл файла: 0x%p", hFile);
        }
    }
}
/////////////////////////////////////////////////////////////////////////////
// Detour_CreateFileA
// --------------------------------------------------------------------------
// НАШ ШПИОН. Эта функция будет вызываться ВМЕСТО оригинальной CreateFileA.
/////////////////////////////////////////////////////////////////////////////
static HANDLE WINAPI Detour_CreateFileA(
    LPCSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
)
{
    // Защита от рекурсии: CreateFileA вызывается и из нашего же флаша логов.
    // Логируем только самый внешний вызов, вложенные пропускаем молча.
    if (g_inFileDetour)
    {
        return pOriginal_CreateFileA(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
            dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
    }
    g_inFileDetour = true;
    // --- Шаг А: Логируем факт запроса, но с лимитом (Фаза 1.4) ---
    LONG callNo = 0;
    bool logThis = false;
    FsPreLog(lpFileName ? lpFileName : "(null)", &callNo, &logThis);
    // --- Шаг Б: Вызываем ОРИГИНАЛЬНУЮ функцию ---
    HANDLE hFile = pOriginal_CreateFileA(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile
    );
    // --- Шаг В: Анализируем результат ---
    FsPostLog(hFile, lpFileName ? lpFileName : "(null)", logThis);
    // --- Шаг Г: Возвращаем результат обратно в игру ---
    g_inFileDetour = false;
    return hFile;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_CreateFileW
// --------------------------------------------------------------------------
// Фаза 2.1: тот же шпион для UNICODE-версии. Многие системные библиотеки
// и часть игры ходят в W-вариант, раньше мы их не видели.
/////////////////////////////////////////////////////////////////////////////
static HANDLE WINAPI Detour_CreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
)
{
    if (g_inFileDetour)
    {
        return pOriginal_CreateFileW(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
            dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
    }
    g_inFileDetour = true;
    // Конвертируем UNICODE-путь в ANSI для единого лога (буфер на стеке, без кучи).
    char pathA[520];
    pathA[0] = 0;
    if (lpFileName != NULL)
    {
        WideCharToMultiByte(CP_ACP, 0, lpFileName, -1, pathA, sizeof(pathA), NULL, NULL);
        pathA[sizeof(pathA) - 1] = 0;
    }
    else
    {
        strcpy_s(pathA, "(null)");
    }
    LONG callNo = 0;
    bool logThis = false;
    FsPreLog(pathA, &callNo, &logThis);
    HANDLE hFile = pOriginal_CreateFileW(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile
    );
    FsPostLog(hFile, pathA, logThis);
    g_inFileDetour = false;
    return hFile;
}
/////////////////////////////////////////////////////////////////////////////
// InitFileSystemMonitor
// --------------------------------------------------------------------------
// Активирует наш "шпионский" модуль.
/////////////////////////////////////////////////////////////////////////////
void InitFileSystemMonitor()
{
    DEEP_SCAN_LOG("Инициализация Файлового Монитора...");
    // Фаза 2.1: считаем системные префиксы ОДИН раз (до установки хуков).
    g_winDirLen = GetWindowsDirectoryA(g_winDir, sizeof(g_winDir) - 1);
    g_progFilesLen = GetEnvironmentVariableA("ProgramFiles", g_progFiles, sizeof(g_progFiles) - 1);
    g_progFilesX86Len = GetEnvironmentVariableA("ProgramFiles(x86)", g_progFilesX86, sizeof(g_progFilesX86) - 1);
    g_tempPathLen = GetTempPathA(sizeof(g_tempPath) - 1, g_tempPath);
    // <каталог exe>\text_DLL - каталог наших собственных логов (не считаем их "игрой").
    {
        char exePath[248];
        DWORD n = GetModuleFileNameA(NULL, exePath, sizeof(exePath) - 1);
        if (n > 0)
        {
            char* slash = strrchr(exePath, '\\');
            if (slash != NULL)
            {
                *slash = 0;
                sprintf_s(g_ownTextDir, "%s\\text_DLL", exePath);
                g_ownTextDirLen = strlen(g_ownTextDir);
            }
        }
    }
    // Сбрасываем счётчики и лимиты перед новой сессией (Фаза 1.4).
    InterlockedExchange(&g_fsCalls, 0);
    InterlockedExchange(&g_fsErrors, 0);
    InterlockedExchange(&g_fsNotFound, 0);
    InterlockedExchange(&g_fsLogged, 0);
    InterlockedExchange(&g_fsErrLogged, 0);
    // Создаём хуки. Цель - CreateFileA/CreateFileW из kernel32.dll.
    // Указатели берём через GetProcAddress, чтобы не зависеть от импорт-таблицы.
    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPVOID pCreateFileA = (LPVOID)GetProcAddress(hKernel32, "CreateFileA");
    LPVOID pCreateFileW = (LPVOID)GetProcAddress(hKernel32, "CreateFileW");
    if (MH_CreateHook(pCreateFileA, &Detour_CreateFileA, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileA)) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось создать хук для CreateFileA!");
        return;
    }
    if (MH_EnableHook(pCreateFileA) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось включить хук для CreateFileA!");
        return;
    }
    // Фаза 2.1: CreateFileW.
    if (pCreateFileW != NULL)
    {
        if (MH_CreateHook(pCreateFileW, &Detour_CreateFileW, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileW)) != MH_OK)
        {
            DEEP_SCAN_LOG("ПРЕДУПРЕЖДЕНИЕ: Не удалось создать хук для CreateFileW!");
        }
        else if (MH_EnableHook(pCreateFileW) != MH_OK)
        {
            DEEP_SCAN_LOG("ПРЕДУПРЕЖДЕНИЕ: Не удалось включить хук для CreateFileW!");
        }
        else
        {
            DEEP_SCAN_LOG("Хук на CreateFileW установлен.");
        }
    }
    else
    {
        DEEP_SCAN_LOG("ПРЕДУПРЕЖДЕНИЕ: CreateFileW не найден в kernel32.dll!");
    }
    DEEP_SCAN_LOG("Файловый Монитор активирован. Хук на CreateFileA установлен.");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownFileSystemMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownFileSystemMonitor()
{
    DEEP_SCAN_LOG("Отключение Файлового Монитора...");
    // Отключаем и удаляем хуки, возвращая всё в исходное состояние.
    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPVOID pCreateFileA = (LPVOID)GetProcAddress(hKernel32, "CreateFileA");
    LPVOID pCreateFileW = (LPVOID)GetProcAddress(hKernel32, "CreateFileW");
    MH_DisableHook(pCreateFileA);
    MH_RemoveHook(pCreateFileA);
    if (pCreateFileW != NULL)
    {
        MH_DisableHook(pCreateFileW);
        MH_RemoveHook(pCreateFileW);
    }
    // Итоговая сводка за сессию (Фаза 1.4/2.1).
    DEEP_SCAN_LOG("ИТОГИ СЕССИИ: вызовов = %d, ошибок = %d, из них \"файл не найден\" = %d (детально: %d вызовов, %d ошибок)",
        (int)g_fsCalls, (int)g_fsErrors, (int)g_fsNotFound, (int)g_fsLogged, (int)g_fsErrLogged);
    DEEP_SCAN_LOG("Файловый Монитор отключен.");
}
/////////////////////////////////////////////////////////////////////////////