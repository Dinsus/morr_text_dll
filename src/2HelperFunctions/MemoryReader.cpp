// src/2HelperFunctions/MemoryReader.cpp - Безопасное чтение памяти
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// SafeReadMemory
// --------------------------------------------------------------------------
// Безопасно читает память процесса с детальным логированием
/////////////////////////////////////////////////////////////////////////////
BOOL PRIVATE SafeReadMemory(DWORD address, void* buffer, int size)
{
    FILE* log = fopen("memory_debug.txt", "a");
    if (log) {
        fprintf(log, "=== SafeReadMemory DEBUG ===\n");
        fprintf(log, TEXT_RUEN(" Время: %s\n", " Time: %s\n"), __TIMESTAMP__);
        fprintf(log, TEXT_RUEN(" Адрес: 0x%08X\n", " Address: 0x%08X\n"), address);
        fprintf(log, TEXT_RUEN(" Размер: %d байт\n", " Size: %d bytes\n"), size);
    }
    if (!buffer || size <= 0 || size > 4096) {
        if (log) {
            fprintf(log, TEXT_RUEN(" Ошибка: неверные параметры\n", " Error: invalid parameters\n"));
            fclose(log);
        }
        return FALSE;
    }

    // Проверяем информацию о памяти
    MEMORY_BASIC_INFORMATION memInfo;
    if (!VirtualQuery((void*)address, &memInfo, sizeof(memInfo))) {
        if (log) {
            fprintf(log, TEXT_RUEN(" VirtualQuery failed: ошибка %d\n", " VirtualQuery failed: error %d\n"), GetLastError());
            fclose(log);
        }
        return FALSE;
    }
    if (log) {
        fprintf(log, TEXT_RUEN("   Информация о памяти:\n", "   Memory information:\n"));
        fprintf(log, TEXT_RUEN("   База: 0x%08X\n", "   Base: 0x%08X\n"), memInfo.AllocationBase);
        fprintf(log, TEXT_RUEN("   Размер региона: %zu байт\n", "   Region size: %zu bytes\n"), memInfo.RegionSize);
        fprintf(log, TEXT_RUEN("   Защита: 0x%08X\n", "   Protection: 0x%08X\n"), memInfo.Protect);
        fprintf(log, TEXT_RUEN("   Состояние: 0x%08X\n", "   State: 0x%08X\n"), memInfo.State);
        fprintf(log, TEXT_RUEN("   Тип: 0x%08X\n", "   Type: 0x%08X\n"), memInfo.Type);
    }

    // Проверяем права доступа
    if (!(memInfo.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY))) {
        if (log) {
            fprintf(log, TEXT_RUEN(" Память защищена от чтения: 0x%08X\n", " Memory protected from reading: 0x%08X\n"), memInfo.Protect);
            fclose(log);
        }
        return FALSE;
    }

    // Пробуем прочитать память
    SIZE_T bytesRead;
    if (ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead)) {
        if (log) {
            fprintf(log, TEXT_RUEN(" Успешно прочитано: %zu/%zu байт\n", " Successfully read: %zu/%zu bytes\n"), bytesRead, size);
            fprintf(log, TEXT_RUEN(" Первые 16 байт: ", " First 16 bytes: "));
            for (int i = 0; i < min(16, size); i++) {
                fprintf(log, "%02X ", ((BYTE*)buffer)[i]);
            }
            fprintf(log, "\n");
            fclose(log);
        }
        return (bytesRead == (SIZE_T)size);
    }

    // Если чтение не удалось
    DWORD lastError = GetLastError();
    if (log) {
        fprintf(log, TEXT_RUEN(" ReadProcessMemory failed: ошибка %d\n", " ReadProcessMemory failed: error %d\n"), lastError);
        fprintf(log, TEXT_RUEN(" Пробуем снять защиту...\n", " Trying to unprotect...\n"));
    }

    // Пробуем снять защиту
    DWORD oldProtect;
    if (VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        BOOL result = ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead);
        DWORD restoreOldProtect = 0;
        VirtualProtect((void*)address, size, oldProtect, &restoreOldProtect);
        if (log) {
            if (result) {
                fprintf(log, TEXT_RUEN(" Успешно после снятия защиты: %zu/%zu байт\n", " Success after unprotecting: %zu/%zu bytes\n"), bytesRead, size);
            } else {
                fprintf(log, TEXT_RUEN(" Не удалось даже после снятия защиты: ошибка %d\n", " Failed even after unprotecting: error %d\n"), GetLastError());
            }
            fclose(log);
        }
        return result && (bytesRead == (SIZE_T)size);
    }
    if (log) {
        fprintf(log, TEXT_RUEN(" VirtualProtect тоже failed: ошибка %d\n", " VirtualProtect also failed: error %d\n"), GetLastError());
        fclose(log);
    }
    return FALSE;
}
/////////////////////////////////////////////////////////////////////////////