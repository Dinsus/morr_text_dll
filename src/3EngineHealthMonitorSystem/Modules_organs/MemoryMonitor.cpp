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
                lpAddress, dwSize, flAllocationType, flProtect);
    
    LPVOID result = pOriginal_VirtualAlloc(lpAddress, dwSize, flAllocationType, flProtect);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (result == NULL) {
        DWORD error = GetLastError();
        SafeMemoryLog("VirtualAlloc << ОШИБКА: Не удалось выделить память. Код ошибки: %u (%s)", 
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("VirtualAlloc << УСПЕХ: Память выделена по адресу: 0x%p", result);
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ для анализа
        if (dwSize == 0) {
            SafeMemoryLog("VirtualAlloc !! ВНИМАНИЕ: Запрошен размер 0 байт");
        }
        if (flAllocationType & MEM_COMMIT) {
            SafeMemoryLog("VirtualAlloc -- Выделение: MEM_COMMIT");
        }
        if (flAllocationType & MEM_RESERVE) {
            SafeMemoryLog("VirtualAlloc -- Выделение: MEM_RESERVE");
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
                hHeap, dwFlags, dwBytes);
    
    LPVOID result = pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (result == NULL) {
        DWORD error = GetLastError();
        SafeMemoryLog("HeapAlloc << ОШИБКА: Не удалось выделить память в куче. Код ошибки: %u (%s)", 
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("HeapAlloc << УСПЕХ: Память в куче выделена по адресу: 0x%p", result);
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ
        if (dwBytes == 0) {
            SafeMemoryLog("HeapAlloc !! ВНИМАНИЕ: Запрошен размер 0 байт");
        }
        if (dwFlags & HEAP_ZERO_MEMORY) {
            SafeMemoryLog("HeapAlloc -- Флаг: HEAP_ZERO_MEMORY (память обнулена)");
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
                lpAddress, dwSize, dwFreeType);
    
    BOOL result = pOriginal_VirtualFree(lpAddress, dwSize, dwFreeType);
    
    // ЛОГИРУЕМ РЕЗУЛЬТАТ ДЛЯ ВСЕХ ОПЕРАЦИЙ
    if (!result) {
        DWORD error = GetLastError();
        SafeMemoryLog("VirtualFree << ОШИБКА: Не удалось освободить память. Код ошибки: %u (%s)", 
                    error, GetLastErrorString());
    } else {
        SafeMemoryLog("VirtualFree << УСПЕХ: Память освобождена");
        
        // ДОПОЛНИТЕЛЬНАЯ ИНФОРМАЦИЯ
        if (dwFreeType & MEM_RELEASE) {
            SafeMemoryLog("VirtualFree -- Тип: MEM_RELEASE (полное освобождение)");
        }
        if (dwFreeType & MEM_DECOMMIT) {
            SafeMemoryLog("VirtualFree -- Тип: MEM_DECOMMIT (декоммит)");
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
    
    SafeMemoryLog("================================================");
    SafeMemoryLog("МОНИТОР ПАМЯТИ КОРРЕКТНО ОТКЛЮЧЕН");
    SafeMemoryLog("================================================");
}
/////////////////////////////////////////////////////////////////////////////