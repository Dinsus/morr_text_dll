// src/3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"
#include "MinHook.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"

// Флаги для отладки и безопасного логирования
static volatile bool g_memoryMonitorInitialized = false;
static volatile bool g_inDetour = false;

// Безопасная функция логирования БЕЗ рекурсии 
void SafeMemoryLog(const char* format_ru, const char* format_en, ...)
{
    // Защита от рекурсии - если мы уже внутри детора, не логируем
    if (g_inDetour) {
        return;
    }
    
    // ВЫБОР ЯЗЫКА
    const char* selected_format = CONSOLE_TEXT(format_ru, format_en);

    char buffer[2048]; // Увеличиваем буфер для полных сообщений
    va_list args;
    va_start(args, format_en); // format_en стал последним именованным параметром
    _vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, selected_format, args);
    va_end(args);
    
    // Используем наш стандартный логгер, но с защитой от рекурсии
    g_inDetour = true;
    DEEP_SCAN_LOG("%s", "%s", buffer);
    g_inDetour = false;
}

// --- 1. Память для хранения оригинальных функций ---
typedef LPVOID(WINAPI* VIRTUALALLOC_T)(LPVOID, SIZE_T, DWORD, DWORD);
VIRTUALALLOC_T pOriginal_VirtualAlloc = NULL;
typedef LPVOID(WINAPI* HEAPALLOC_T)(HANDLE, DWORD, SIZE_T);
HEAPALLOC_T pOriginal_HeapAlloc = NULL;
typedef BOOL(WINAPI* VIRTUALFREE_T)(LPVOID, SIZE_T, DWORD);
VIRTUALFREE_T pOriginal_VirtualFree = NULL;
/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_VirtualAlloc(LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect)
{
    // Защита от рекурсии и ранних вызовов
    if (g_inDetour || !g_memoryMonitorInitialized) {
        return pOriginal_VirtualAlloc(lpAddress, dwSize, flAllocationType, flProtect);
    }
    
    g_inDetour = true;
    
    // ЛОГИРУЕМ ВСЕ ОПЕРАЦИИ, а не только большие
    SafeMemoryLog("VirtualAlloc >> Запрос: Адрес=0x%p, Размер=%u байт, Тип=0x%X, Защита=0x%X", 
                "VirtualAlloc >> Request: Address=0x%p, Size=%u bytes, Type=0x%X, Protection=0x%X",
                lpAddress, dwSize, flAllocationType, flProtect);
    
    LPVOID result = pOriginal_VirtualAlloc(lpAddress, dwSize, flAllocationType, flProtect);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (result == NULL) {
        DWORD error = GetLastError();
        SafeMemoryLog("VirtualAlloc << ОШИБКА: Не удалось выделить память. Код ошибки: %u (%s)", 
                    "VirtualAlloc << ERROR: Failed to allocate memory. Error code: %u (%s)",
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("VirtualAlloc << УСПЕХ: Память выделена по адресу: 0x%p", 
                    "VirtualAlloc << SUCCESS: Memory allocated at address: 0x%p",
                    result);
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ для анализа
        if (dwSize == 0) {
            SafeMemoryLog("VirtualAlloc !! ВНИМАНИЕ: Запрошен размер 0 байт",
                        "VirtualAlloc !! WARNING: Requested size 0 bytes");
        }
        if (flAllocationType & MEM_COMMIT) {
            SafeMemoryLog("VirtualAlloc -- Выделение: MEM_COMMIT",
                        "VirtualAlloc -- Allocation: MEM_COMMIT");
        }
        if (flAllocationType & MEM_RESERVE) {
            SafeMemoryLog("VirtualAlloc -- Выделение: MEM_RESERVE",
                        "VirtualAlloc -- Allocation: MEM_RESERVE");
        }
    }
    
    g_inDetour = false;
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_HeapAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для HeapAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_HeapAlloc(HANDLE hHeap, DWORD dwFlags, SIZE_T dwBytes)
{
    // ДОБАВЛЯЕМ: Защита от рекурсии и ранних вызовов
    if (g_inDetour || !g_memoryMonitorInitialized) {
        return pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    }
    
    g_inDetour = true;
    
    // ЛОГИРУЕМ ВСЕ ОПЕРАЦИИ
    SafeMemoryLog("HeapAlloc >> Запрос: Куча=0x%p, Флаги=0x%X, Размер=%u байт", 
                "HeapAlloc >> Request: Heap=0x%p, Flags=0x%X, Size=%u bytes",
                hHeap, dwFlags, dwBytes);
    
    LPVOID result = pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (result == NULL) {
        DWORD error = GetLastError();
        SafeMemoryLog("HeapAlloc << ОШИБКА: Не удалось выделить память в куче. Код ошибки: %u (%s)", 
                    "HeapAlloc << ERROR: Failed to allocate heap memory. Error code: %u (%s)",
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("HeapAlloc << УСПЕХ: Память в куче выделена по адресу: 0x%p", 
                    "HeapAlloc << SUCCESS: Heap memory allocated at address: 0x%p",
                    result);
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ
        if (dwBytes == 0) {
            SafeMemoryLog("HeapAlloc !! ВНИМАНИЕ: Запрошен размер 0 байт",
                        "HeapAlloc !! WARNING: Requested size 0 bytes");
        }
        if (dwFlags & HEAP_ZERO_MEMORY) {
            SafeMemoryLog("HeapAlloc -- Флаг: HEAP_ZERO_MEMORY (память обнулена)",
                        "HeapAlloc -- Flag: HEAP_ZERO_MEMORY (memory zeroed)");
        }
    }
    
    g_inDetour = false;
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualFree
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualFree.
/////////////////////////////////////////////////////////////////////////////
static BOOL WINAPI Detour_VirtualFree(LPVOID lpAddress, SIZE_T dwSize, DWORD dwFreeType)
{
    // Защита от рекурсии и ранних вызовов
    if (g_inDetour || !g_memoryMonitorInitialized) {
        return pOriginal_VirtualFree(lpAddress, dwSize, dwFreeType);
    }
    
    g_inDetour = true;
    
    // ЛОГИРУЕМ ВСЕ ОПЕРАЦИИ
    SafeMemoryLog("VirtualFree >> Запрос: Адрес=0x%p, Размер=%u байт, Тип=0x%X", 
                "VirtualFree >> Request: Address=0x%p, Size=%u bytes, Type=0x%X",
                lpAddress, dwSize, dwFreeType);
    
    BOOL result = pOriginal_VirtualFree(lpAddress, dwSize, dwFreeType);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (!result) {
        DWORD error = GetLastError();
        SafeMemoryLog("VirtualFree << ОШИБКА: Не удалось освободить память. Код ошибки: %u (%s)", 
                    "VirtualFree << ERROR: Failed to free memory. Error code: %u (%s)",
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("VirtualFree << УСПЕХ: Память освобождена",
                    "VirtualFree << SUCCESS: Memory freed");
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ
        if (dwFreeType & MEM_RELEASE) {
            SafeMemoryLog("VirtualFree -- Тип: MEM_RELEASE (полное освобождение)",
                        "VirtualFree -- Type: MEM_RELEASE (full release)");
        }
        if (dwFreeType & MEM_DECOMMIT) {
            SafeMemoryLog("VirtualFree -- Тип: MEM_DECOMMIT (декоммит)",
                        "VirtualFree -- Type: MEM_DECOMMIT (decommit)");
        }
    }
    
    g_inDetour = false;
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
    SafeMemoryLog("================================================",
                "================================================");
    SafeMemoryLog(" ИНИЦИАЛИЗАЦИЯ МОНИТОРА ПАМЯТИ - НАЧАЛО",
                " MEMORY MONITOR INITIALIZATION - START");
    SafeMemoryLog("================================================",
                "================================================");
    
    // Проверяем, что MinHook готов
    MH_STATUS initStatus = MH_Initialize();
    SafeMemoryLog("1. MinHook инициализация: статус = %d",
                "1. MinHook initialization: status = %d",
                initStatus);
    
    if (initStatus != MH_OK) {
        SafeMemoryLog(" ОШИБКА: MinHook не инициализирован правильно!",
                    " ERROR: MinHook not initialized properly!");
        return;
    }
    
    // Создаём и включаем хуки для всех трёх функций
    MH_STATUS status;
    
    // 1. VirtualAlloc
    status = MH_CreateHook(&VirtualAlloc, &Detour_VirtualAlloc, reinterpret_cast<LPVOID*>(&pOriginal_VirtualAlloc));
    SafeMemoryLog("2. Создание хука VirtualAlloc: статус = %d",
                "2. Creating VirtualAlloc hook: status = %d",
                status);
    
    status = MH_EnableHook(&VirtualAlloc);
    SafeMemoryLog("3. Включение хука VirtualAlloc: статус = %d",
                "3. Enabling VirtualAlloc hook: status = %d",
                status);
    
    // 2. HeapAlloc
    status = MH_CreateHook(&HeapAlloc, &Detour_HeapAlloc, reinterpret_cast<LPVOID*>(&pOriginal_HeapAlloc));
    SafeMemoryLog("4. Создание хука HeapAlloc: статус = %d",
                "4. Creating HeapAlloc hook: status = %d",
                status);
    
    status = MH_EnableHook(&HeapAlloc);
    SafeMemoryLog("5. Включение хука HeapAlloc: статус = %d",
                "5. Enabling HeapAlloc hook: status = %d",
                status);
    
    // 3. VirtualFree
    status = MH_CreateHook(&VirtualFree, &Detour_VirtualFree, reinterpret_cast<LPVOID*>(&pOriginal_VirtualFree));
    SafeMemoryLog("6. Создание хука VirtualFree: статус = %d",
                "6. Creating VirtualFree hook: status = %d",
                status);
    
    status = MH_EnableHook(&VirtualFree);
    SafeMemoryLog("7. Включение хука VirtualFree: статус = %d",
                "7. Enabling VirtualFree hook: status = %d",
                status);
    
    // ФИНАЛЬНЫЙ ФЛАГ И УВЕДОМЛЕНИЕ
    g_memoryMonitorInitialized = true;
    
    SafeMemoryLog("================================================",
                "================================================");
    SafeMemoryLog(" МОНИТОР ПАМЯТИ УСПЕШНО АКТИВИРОВАН!",
                " MEMORY MONITOR SUCCESSFULLY ACTIVATED!");
    SafeMemoryLog(" Все три функции перехвачены:",
                " All three functions intercepted:");
    SafeMemoryLog("   - VirtualAlloc",
                "   - VirtualAlloc");
    SafeMemoryLog("   - HeapAlloc", 
                "   - HeapAlloc");
    SafeMemoryLog("   - VirtualFree",
                "   - VirtualFree");
    SafeMemoryLog(" Готов к мониторингу ВСЕХ операций с памятью",
                " Ready to monitor ALL memory operations");
    SafeMemoryLog("================================================",
                "================================================");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownMemoryMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownMemoryMonitor()
{
    SafeMemoryLog("================================================",
                "================================================");
    SafeMemoryLog("ОТКЛЮЧЕНИЕ МОНИТОРА ПАМЯТИ - НАЧАЛО",
                "MEMORY MONITOR SHUTDOWN - START");
    SafeMemoryLog("================================================",
                "================================================");
    
    g_memoryMonitorInitialized = false;
    
    // Отключаем и удаляем все хуки с детальным логированием
    MH_STATUS status = MH_DisableHook(&VirtualAlloc);
    SafeMemoryLog("1. Отключение VirtualAlloc: статус = %d",
                "1. Disabling VirtualAlloc: status = %d",
                status);
    
    status = MH_RemoveHook(&VirtualAlloc);
    SafeMemoryLog("2. Удаление VirtualAlloc: статус = %d",
                "2. Removing VirtualAlloc: status = %d",
                status);
    
    status = MH_DisableHook(&HeapAlloc);
    SafeMemoryLog("3. Отключение HeapAlloc: статус = %d",
                "3. Disabling HeapAlloc: status = %d",
                status);
    
    status = MH_RemoveHook(&HeapAlloc);
    SafeMemoryLog("4. Удаление HeapAlloc: статус = %d",
                "4. Removing HeapAlloc: status = %d",
                status);
    
    status = MH_DisableHook(&VirtualFree);
    SafeMemoryLog("5. Отключение VirtualFree: статус = %d",
                "5. Disabling VirtualFree: status = %d",
                status);
    
    status = MH_RemoveHook(&VirtualFree);
    SafeMemoryLog("6. Удаление VirtualFree: статус = %d",
                "6. Removing VirtualFree: status = %d",
                status);
    
    SafeMemoryLog("================================================",
                "================================================");
    SafeMemoryLog("МОНИТОР ПАМЯТИ КОРРЕКТНО ОТКЛЮЧЕН",
                "MEMORY MONITOR CORRECTLY SHUT DOWN");
    SafeMemoryLog("================================================",
                "================================================");
}
/////////////////////////////////////////////////////////////////////////////