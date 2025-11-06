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
    // --- Шаг А: Логируем сам факт запроса ---
    // Мы записываем, какой файл игра пытается открыть, ещё до того, как операция произошла.
    DEEP_SCAN_LOG(
        "Перехвачен вызов CreateFileA. Файл: \"%s\"",
        "CreateFileA call intercepted. File: \"%s\"",
        lpFileName
    );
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
        // Если результат - ошибка (файл не открыт), мы немедленно логируем это
        // вместе с системным кодом ошибки. Это и есть наша улика!
        DWORD errorCode = GetLastError();
        char errorMsg[256];
        FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                    NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                    errorMsg, sizeof(errorMsg), NULL);
        DEEP_SCAN_LOG(
            "  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: %lu - %s",
            "  -> RESULT: FAILED. Error code: %lu - %s",
            errorCode, errorMsg
        );
    }
    else
    {
        // Если всё прошло успешно, мы можем (опционально) это залогировать.
        // Для чистоты лога можно закомментировать эту строку, чтобы видеть только ошибки.
        DEEP_SCAN_LOG(
            "  -> РЕЗУЛЬТАТ: УСПЕХ. Хэндл файла: 0x%p",
            "  -> RESULT: SUCCESS. File handle: 0x%p",
            hFile
        );
    }
    // --- Шаг Г: Возвращаем результат обратно в игру ---
    // Игра получает тот же самый результат, который она получила бы без нашего вмешательства.
    // Она даже не подозревает, что за ней следят.
    return hFile;
}
/////////////////////////////////////////////////////////////////////////////
// InitFileSystemMonitor
// --------------------------------------------------------------------------
// Активирует наш "шпионский" модуль.
/////////////////////////////////////////////////////////////////////////////
void InitFileSystemMonitor()
{
    DEEP_SCAN_LOG(
        "Инициализация Файлового Монитора...",
        "Initializing File System Monitor..."
    );
    // Создаём хук:
    // 1. Цель: Функция CreateFileA из библиотеки kernel32.dll.
    // 2. Замена: Наша функция Detour_CreateFileA.
    // 3. Память: Сохраняем указатель на оригинальную функцию в pOriginal_CreateFileA.
    if (MH_CreateHook(&CreateFileA, &Detour_CreateFileA, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileA)) != MH_OK)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось создать хук для CreateFileA!",
            "ERROR: Failed to create hook for CreateFileA!"
        );
        return;
    }
    // Включаем хук. С этого момента все вызовы CreateFileA будут перенаправляться к нам.
    if (MH_EnableHook(&CreateFileA) != MH_OK)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось включить хук для CreateFileA!",
            "ERROR: Failed to enable hook for CreateFileA!"
        );
        return;
    }
    DEEP_SCAN_LOG(
        "Файловый Монитор активирован. Хук на CreateFileA установлен.",
        "File System Monitor activated. Hook on CreateFileA established."
    );
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownFileSystemMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownFileSystemMonitor()
{
    DEEP_SCAN_LOG(
        "Отключение Файлового Монитора...",
        "Shutting down File System Monitor..."
    );
    // Отключаем и удаляем хук, возвращая всё в исходное состояние.
    MH_DisableHook(&CreateFileA);
    MH_RemoveHook(&CreateFileA);
    DEEP_SCAN_LOG(
        "Файловый Монитор отключен.",
        "File System Monitor shut down."
    );
}
/////////////////////////////////////////////////////////////////////////////