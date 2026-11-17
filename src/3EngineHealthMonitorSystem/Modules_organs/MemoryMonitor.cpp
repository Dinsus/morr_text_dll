// src/3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <psapi.h>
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
typedef BOOL(WINAPI* HEAPFREE_T)(HANDLE, DWORD, LPVOID);
HEAPFREE_T pOriginal_HeapFree = NULL;
// Фаза 1.4: детуры больше НЕ логируют каждую операцию (CRT в детуре HeapAlloc
// сдвигает карту кучи и проявляет баг игры + риск рекурсии). Вместо этого -
// лёгкие счётчики InterlockedIncrement (без CRT, без аллокаций, без гонок).
// Итоги пишутся один раз в ShutdownMemoryMonitor.
static volatile LONG g_vaCalls = 0;   // всего вызовов VirtualAlloc
static volatile LONG g_vaErrors = 0;  // из них неудачных
static volatile LONG g_vaBytes = 0;   // суммарно запрошено байт (Фаза 2.2)
static volatile LONG g_haCalls = 0;   // всего вызовов HeapAlloc
static volatile LONG g_haErrors = 0;  // из них неудачных
static volatile LONG g_haBytes = 0;   // суммарно запрошено байт (Фаза 2.2)
static volatile LONG g_hfCalls = 0;   // всего вызовов HeapFree (Фаза 2.2)
static volatile LONG g_hfErrors = 0;  // неудачных HeapFree = индикатор double-free (Фаза 2.2)
static volatile LONG g_vfCalls = 0;   // всего вызовов VirtualFree
static volatile LONG g_vfErrors = 0;  // из них неудачных
// Фаза 2.2: снимки памяти процесса в начале и конце сессии (рост кучи).
// Снимаются ВНЕ детуров (Init/Shutdown), поэтому здесь можно CRT.
static PROCESS_MEMORY_COUNTERS g_memStart = { 0 };
static PROCESS_MEMORY_COUNTERS g_memEnd = { 0 };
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
        InterlockedExchangeAdd(&g_vaBytes, (LONG)dwSize); // Фаза 2.2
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
        InterlockedExchangeAdd(&g_haBytes, (LONG)dwBytes); // Фаза 2.2
    }
    LPVOID result = pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    if (result == NULL && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_haErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_HeapFree
// --------------------------------------------------------------------------
// Фаза 2.2: шпион для HeapFree. Неудачный HeapFree почти всегда означает
// double-free или освобождение чужого/битого указателя - ценный сигнал
// для диагностики повреждений кучи.
/////////////////////////////////////////////////////////////////////////////
static BOOL WINAPI Detour_HeapFree(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem)
{
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_hfCalls);
    }
    BOOL result = pOriginal_HeapFree(hHeap, dwFlags, lpMem);
    if (!result && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_hfErrors);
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
    
    // Фаза 2.2: снимок памяти процесса ДО начала мониторинга (рост кучи).
    g_memStart.cb = sizeof(g_memStart);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &g_memStart, sizeof(g_memStart)))
    {
        SafeMemoryLog("Память процесса на старте: %u КБ (пик: %u КБ)",
            (unsigned)(g_memStart.WorkingSetSize / 1024), (unsigned)(g_memStart.PeakWorkingSetSize / 1024));
    }
    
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
    InterlockedExchange(&g_vaBytes, 0);
    InterlockedExchange(&g_haCalls, 0);
    InterlockedExchange(&g_haErrors, 0);
    InterlockedExchange(&g_haBytes, 0);
    InterlockedExchange(&g_hfCalls, 0);
    InterlockedExchange(&g_hfErrors, 0);
    InterlockedExchange(&g_vfCalls, 0);
    InterlockedExchange(&g_vfErrors, 0);
    
    // Создаём и включаем хуки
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
    
    // 3. HeapFree (Фаза 2.2)
    status = MH_CreateHook(&HeapFree, &Detour_HeapFree, reinterpret_cast<LPVOID*>(&pOriginal_HeapFree));
    SafeMemoryLog("6. Создание хука HeapFree: статус = %d", status);
    
    status = MH_EnableHook(&HeapFree);
    SafeMemoryLog("7. Включение хука HeapFree: статус = %d", status);
    
    // 4. VirtualFree
    status = MH_CreateHook(&VirtualFree, &Detour_VirtualFree, reinterpret_cast<LPVOID*>(&pOriginal_VirtualFree));
    SafeMemoryLog("8. Создание хука VirtualFree: статус = %d", status);
    
    status = MH_EnableHook(&VirtualFree);
    SafeMemoryLog("9. Включение хука VirtualFree: статус = %d", status);
    
    // ФИНАЛЬНЫЙ ФЛАГ И УВЕДОМЛЕНИЕ
    g_memoryMonitorInitialized = true;
    
    SafeMemoryLog("================================================");
    SafeMemoryLog(" МОНИТОР ПАМЯТИ УСПЕШНО АКТИВИРОВАН!");
    SafeMemoryLog(" Все четыре функции перехвачены:");
    SafeMemoryLog("   - VirtualAlloc");
    SafeMemoryLog("   - HeapAlloc");
    SafeMemoryLog("   - HeapFree");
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
    
    status = MH_DisableHook(&HeapFree);
    SafeMemoryLog("5. Отключение HeapFree: статус = %d", status);
    
    status = MH_RemoveHook(&HeapFree);
    SafeMemoryLog("6. Удаление HeapFree: статус = %d", status);
    
    status = MH_DisableHook(&VirtualFree);
    SafeMemoryLog("7. Отключение VirtualFree: статус = %d", status);
    
    status = MH_RemoveHook(&VirtualFree);
    SafeMemoryLog("8. Удаление VirtualFree: статус = %d", status);
    
    // Фаза 2.2: снимок памяти в конце сессии > рост кучи.
    g_memEnd.cb = sizeof(g_memEnd);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &g_memEnd, sizeof(g_memEnd)))
    {
        long long grew = (long long)g_memEnd.WorkingSetSize - (long long)g_memStart.WorkingSetSize;
        SafeMemoryLog("Память процесса в конце: %u КБ (пик: %u КБ), рост за сессию: %+lld КБ",
            (unsigned)(g_memEnd.WorkingSetSize / 1024), (unsigned)(g_memEnd.PeakWorkingSetSize / 1024), grew / 1024);
    }
    
    // Итоговая сводка счётчиков за сессию (Фаза 1.4/2.2).
    SafeMemoryLog("ИТОГИ СЕССИИ (счётчики):");
    SafeMemoryLog("  VirtualAlloc: вызовов = %d, ошибок = %d, запрошено = %d байт", (int)g_vaCalls, (int)g_vaErrors, (int)g_vaBytes);
    SafeMemoryLog("  HeapAlloc:    вызовов = %d, ошибок = %d, запрошено = %d байт", (int)g_haCalls, (int)g_haErrors, (int)g_haBytes);
    SafeMemoryLog("  HeapFree:     вызовов = %d, ошибок = %d (ошибка - признак double-free!)", (int)g_hfCalls, (int)g_hfErrors);
    SafeMemoryLog("  VirtualFree:  вызовов = %d, ошибок = %d", (int)g_vfCalls, (int)g_vfErrors);
    SafeMemoryLog("  Баланс блоков кучи (грубый индикатор): %d alloc - %d free = %+d; сильный плюс - возможна утечка, минус - норма (free блоков, созданных до хуков)",
        (int)g_haCalls, (int)g_hfCalls, (int)g_haCalls - (int)g_hfCalls);
    SafeMemoryLog("================================================");
    SafeMemoryLog("МОНИТОР ПАМЯТИ КОРРЕКТНО ОТКЛЮЧЕН");
    SafeMemoryLog("================================================");
}
/////////////////////////////////////////////////////////////////////////////