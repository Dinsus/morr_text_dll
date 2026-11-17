// src/3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.h"
#include "MinHook.h"
// --- 1. Создаём "память" для хранения оригинальной функции ---
// Нам нужно сохранить указатель на настоящую CreateFileA, чтобы вызвать её после нашей работы.
typedef HANDLE(WINAPI* CREATEFILEA_T)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
CREATEFILEA_T pOriginal_CreateFileA = NULL;
static volatile bool g_inFileDetour = false; // Фаза 1.2: НЕ __declspec(thread)! CreateFileA может вызваться из ранней
// инициализации потока (LdrpGetNewTlsVector), когда TLS-вектор потока ещё не создан - доступ
// к TLS-переменной даст AV по нулевому __tls_array (см. MemoryMonitor.cpp).
// Фаза 1.4: лимиты логирования, чтобы не топить кучу CRT-вызовами во время
// горячей загрузки игры (FS+MEM вместе проявляли баг кучи Morrowind - краш
// в LFH-аллокаторе). Первые N вызовов логируются, дальше - только счётчики.
static const LONG kFsLogLimit = 200;   // лимит детальных логов успешных вызовов
static const LONG kFsErrLogLimit = 50; // лимит детальных логов ошибок
static volatile LONG g_fsCalls = 0;    // всего вызовов CreateFileA
static volatile LONG g_fsErrors = 0;   // из них неудачных
static volatile LONG g_fsLogged = 0;   // сколько уже залогировано детально
static volatile LONG g_fsErrLogged = 0; // сколько ошибок уже залогировано детально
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
    // Детально пишем только первые kFsLogLimit вызовов; дальше - счётчик.
    LONG callNo = InterlockedIncrement(&g_fsCalls);
    bool logThis = (callNo <= kFsLogLimit);
    if (logThis)
    {
        InterlockedIncrement(&g_fsLogged);
        DEEP_SCAN_LOG("Перехвачен вызов CreateFileA. Файл: \"%s\"", lpFileName);
    }
    // --- Шаг Б: Вызываем ОРИГИНАЛЬНУЮ функцию ---
    // Мы передаём все параметры "настоящему секретарю" Windows, чтобы он выполнил реальную работу.
    HANDLE hFile = pOriginal_CreateFileA(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile
    );
    // --- Шаг В: Анализируем результат ---
    // Проверяем, что вернула оригинальная функция.
    if (hFile == INVALID_HANDLE_VALUE)
    {
        // Ошибки логируем детально только первые kFsErrLogLimit (Фаза 1.4),
        // дальше - счётчик. Морровинд нормально "промахивается" мимо файлов,
        // сотни ошибок CREATE - штатное поведение поиска ресурсов.
        InterlockedIncrement(&g_fsErrors);
        if (InterlockedIncrement(&g_fsErrLogged) <= kFsErrLogLimit)
        {
            DWORD errorCode = GetLastError();
            char errorMsg[256];
            FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                        NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                        errorMsg, sizeof(errorMsg), NULL);
            DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: %lu - %s", errorCode, errorMsg);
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
    // --- Шаг Г: Возвращаем результат обратно в игру ---
    // Игра получает тот же самый результат, который она получила бы без нашего вмешательства.
    // Она даже не подозревает, что за ней следят.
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
    // Сбрасываем счётчики и лимиты перед новой сессией (Фаза 1.4).
    InterlockedExchange(&g_fsCalls, 0);
    InterlockedExchange(&g_fsErrors, 0);
    InterlockedExchange(&g_fsLogged, 0);
    InterlockedExchange(&g_fsErrLogged, 0);
    // Создаём хук:
    // 1. Цель: Функция CreateFileA из библиотеки kernel32.dll.
    // 2. Замена: Наша функция Detour_CreateFileA.
    // 3. Память: Сохраняем указатель на оригинальную функцию в pOriginal_CreateFileA.
    if (MH_CreateHook(&CreateFileA, &Detour_CreateFileA, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileA)) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось создать хук для CreateFileA!");
        return;
    }
    // Включаем хук. С этого момента все вызовы CreateFileA будут перенаправляться к нам.
    if (MH_EnableHook(&CreateFileA) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось включить хук для CreateFileA!");
        return;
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
    // Отключаем и удаляем хук, возвращая всё в исходное состояние.
    MH_DisableHook(&CreateFileA);
    MH_RemoveHook(&CreateFileA);
    // Итоговая сводка за сессию (Фаза 1.4).
    DEEP_SCAN_LOG("ИТОГИ СЕССИИ: вызовов = %d, ошибок = %d (детально: %d вызовов, %d ошибок)",
        (int)g_fsCalls, (int)g_fsErrors, (int)g_fsLogged, (int)g_fsErrLogged);
    DEEP_SCAN_LOG("Файловый Монитор отключен.");
}
/////////////////////////////////////////////////////////////////////////////