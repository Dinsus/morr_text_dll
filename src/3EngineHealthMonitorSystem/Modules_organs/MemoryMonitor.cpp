// src/3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"
#include "MinHook.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"

// Флаги для отладки и безопасного логирования
static volatile bool g_memoryMonitorInitialized = false;
static volatile bool g_inDetour = false; // Фаза 1.2: НЕ __declspec(thread)! Хук HeapAlloc вызывается из LdrpGetNewTlsVector
// (ntdll) ДО создания TLS-вектора потока: доступ к TLS-переменной внутри хука = чтение [fs:2Ch+idx*4]
// с нулевым __tls_array = AV C0000005 (краш всех 10 прогонов батареи 1.2g).

// Безопасная функция логирования БЕЗ рекурсии 
void SafeMemoryLog(const char* format, ...)
{
    // Защита от рекурсии - если мы уже внутри детора, не логируем
    if (g_inDetour) {
        return;
    }
    
    char buffer[2048]; // Увеличиваем буфер для полных сообщений
    va_list args;
    va_start(args, format);
    _vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, format, args);
    va_end(args);
    
    // Используем наш стандартный логгер, но с защитой от рекурсии
    g_inDetour = true;
    DEEP_SCAN_LOG("%s", buffer);
    g_inDetour = false;
}

// --- 1. Память для хранения оригинальных функций ---
typedef LPVOID(WINAPI* VIRTUALALLOC_T)(LPVOID, SIZE_T, DWORD, DWORD);
VIRTUALALLOC_T pOriginal_VirtualAlloc = NULL;
typedef LPVOID(WINAPI* HEAPALLOC_T)(HANDLE, DWORD, SIZE_T);
HEAPALLOC_T pOriginal_HeapAlloc = NULL;
typedef BOOL(WINAPI* VIRTUALFREE_T)(LPVOID, SIZE_T, DWORD);
VIRTUALFREE_T pOriginal_VirtualFree = NULL;
// Фаза 1.4: детуры больше НЕ логируют каждую операцию (CRT в детуре HeapAlloc
// сдвигает карту кучи и проявляет баг игры + риск рекурсии). Вместо этого -
// лёгкие счётчики InterlockedIncrement (без CRT, без аллокаций, без гонок).
// Итоги пишутся один раз в ShutdownMemoryMonitor. Полноценный ринг-буфер
// событий без CRT вернётся в Фазе 1.6 (защита горячих путей).
static volatile LONG g_vaCalls = 0;   // всего вызовов VirtualAlloc
static volatile LONG g_vaErrors = 0;  // из них неудачных
static volatile LONG g_haCalls = 0;   // всего вызовов HeapAlloc
static volatile LONG g_haErrors = 0;  // из них неудачных
static volatile LONG g_vfCalls = 0;   // всего вызовов VirtualFree
static volatile LONG g_vfErrors = 0;  // из них неудачных
/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_VirtualAlloc(LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура
    // (хук вызывается и из ранней инициализации потоков, где CRT опасен).
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vaCalls);
    }
    LPVOID result = pOriginal_VirtualAlloc(lpAddress, dwSize, flAllocationType, flProtect);
    if (result == NULL && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vaErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_HeapAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для HeapAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_HeapAlloc(HANDLE hHeap, DWORD dwFlags, SIZE_T dwBytes)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура
    // (хук вызывается и из LdrpGetNewTlsVector ДО создания TLS-вектора потока).
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_haCalls);
    }
    LPVOID result = pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    if (result == NULL && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_haErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualFree
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualFree.
/////////////////////////////////////////////////////////////////////////////
static BOOL WINAPI Detour_VirtualFree(LPVOID lpAddress, SIZE_T dwSize, DWORD dwFreeType)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура.
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vfCalls);
    }
    BOOL result = pOriginal_VirtualFree(lpAddress, dwSize, dwFreeType);
    if (!result && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vfErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// InitMemoryMonitor
// --------------------------------------------------------------------------
// Активирует "шпионов" за памятью.
/////////////////////////////////////////////////////////////////////////////
void InitMemoryMonitor()
{
    // ДЕТАЛЬНОЕ ЛОГИРОВАНИЕ ИНИЦИАЛИЗАЦИИ
    SafeMemoryLog("================================================");
    SafeMemoryLog(" ИНИЦИАЛИЗАЦИЯ МОНИТОРА ПАМЯТИ - НАЧАЛО");
    SafeMemoryLog("================================================");
    
    // MinHook инициализируется ТОЛЬКО Ядром Сканера (синглтон, Фаза 1.2).
    // Здесь мы лишь проверяем флаг готовности и не трогаем MH_Initialize.
    SafeMemoryLog("1. MinHook готов (инициализирован Ядром Сканера).");
    
    if (!g_minHookInitialized) {
        SafeMemoryLog(" ОШИБКА: MinHook не инициализирован Ядром Сканера! Хуки не установлены.");
        return;
    }
    
    // Сбрасываем счётчики перед новой сессией мониторинга (Фаза 1.4).
    InterlockedExchange(&g_vaCalls, 0);
    InterlockedExchange(&g_vaErrors, 0);
    InterlockedExchange(&g_haCalls, 0);
    InterlockedExchange(&g_haErrors, 0);
    InterlockedExchange(&g_vfCalls, 0);
    InterlockedExchange(&g_vfErrors, 0);
    
    // Создаём и включаем хуки для всех трёх функций
    MH_STATUS status;
    
    // 1. VirtualAlloc
    status = MH_CreateHook(&VirtualAlloc, &Detour_VirtualAlloc, reinterpret_cast<LPVOID*>(&pOriginal_VirtualAlloc));
    SafeMemoryLog("2. Создание хука VirtualAlloc: статус = %d", status);
    
    status = MH_EnableHook(&VirtualAlloc);
    SafeMemoryLog("3. Включение хука VirtualAlloc: статус = %d", status);
    
    // 2. HeapAlloc
    status = MH_CreateHook(&HeapAlloc, &Detour_HeapAlloc, reinterpret_cast<LPVOID*>(&pOriginal_HeapAlloc));
    SafeMemoryLog("4. Создание хука HeapAlloc: статус = %d", status);
    
    status = MH_EnableHook(&HeapAlloc);
    SafeMemoryLog("5. Включение хука HeapAlloc: статус = %d", status);
    
    // 3. VirtualFree
    status = MH_CreateHook(&VirtualFree, &Detour_VirtualFree, reinterpret_cast<LPVOID*>(&pOriginal_VirtualFree));
    SafeMemoryLog("6. Создание хука VirtualFree: статус = %d", status);
    
    status = MH_EnableHook(&VirtualFree);
    SafeMemoryLog("7. Включение хука VirtualFree: статус = %d", status);
    
    // ФИНАЛЬНЫЙ ФЛАГ И УВЕДОМЛЕНИЕ
    g_memoryMonitorInitialized = true;
    
    SafeMemoryLog("================================================");
    SafeMemoryLog(" МОНИТОР ПАМЯТИ УСПЕШНО АКТИВИРОВАН!");
    SafeMemoryLog(" Все три функции перехвачены:");
    SafeMemoryLog("   - VirtualAlloc");
    SafeMemoryLog("   - HeapAlloc"); 
    SafeMemoryLog("   - VirtualFree");
    SafeMemoryLog(" Готов к мониторингу ВСЕХ операций с памятью");
    SafeMemoryLog("================================================");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownMemoryMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownMemoryMonitor()
{
    SafeMemoryLog("================================================");
    SafeMemoryLog("ОТКЛЮЧЕНИЕ МОНИТОРА ПАМЯТИ - НАЧАЛО");
    SafeMemoryLog("================================================");
    
    g_memoryMonitorInitialized = false;
    
    // Отключаем и удаляем все хуки с детальным логированием
    MH_STATUS status;
    
    status = MH_DisableHook(&VirtualAlloc);
    SafeMemoryLog("1. Отключение VirtualAlloc: статус = %d", status);
    
    status = MH_RemoveHook(&VirtualAlloc);
    SafeMemoryLog("2. Удаление VirtualAlloc: статус = %d", status);
    
    status = MH_DisableHook(&HeapAlloc);
    SafeMemoryLog("3. Отключение HeapAlloc: статус = %d", status);
    
    status = MH_RemoveHook(&HeapAlloc);
    SafeMemoryLog("4. Удаление HeapAlloc: статус = %d", status);
    
    status = MH_DisableHook(&VirtualFree);
    SafeMemoryLog("5. Отключение VirtualFree: статус = %d", status);
    
    status = MH_RemoveHook(&VirtualFree);
    SafeMemoryLog("6. Удаление VirtualFree: статус = %d", status);
    
    // Итоговая сводка счётчиков за сессию (Фаза 1.4).
    SafeMemoryLog("ИТОГИ СЕССИИ (счётчики):");
    SafeMemoryLog("  VirtualAlloc: вызовов = %d, ошибок = %d", (int)g_vaCalls, (int)g_vaErrors);
    SafeMemoryLog("  HeapAlloc:    вызовов = %d, ошибок = %d", (int)g_haCalls, (int)g_haErrors);
    SafeMemoryLog("  VirtualFree:  вызовов = %d, ошибок = %d", (int)g_vfCalls, (int)g_vfErrors);
    SafeMemoryLog("================================================");
    SafeMemoryLog("МОНИТОР ПАМЯТИ КОРРЕКТНО ОТКЛЮЧЕН");
    SafeMemoryLog("================================================");
}
/////////////////////////////////////////////////////////////////////////////