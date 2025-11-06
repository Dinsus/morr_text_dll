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
        fprintf(log, "%s %s\n", CONSOLE_TEXT("Время:", "Time:"), __TIMESTAMP__);
        fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("Адрес:", "Address:"), address);
        fprintf(log, "%s %d %s\n", CONSOLE_TEXT("Размер:", "Size:"), size, CONSOLE_TEXT("байт", "bytes"));
    }
    if (!buffer || size <= 0 || size > 4096) {
        if (log) {
            fprintf(log, "%s\n", CONSOLE_TEXT("Ошибка: неверные параметры", "Error: invalid parameters"));
            fclose(log);
        }
        return FALSE;
    }

    // Проверяем информацию о памяти
    MEMORY_BASIC_INFORMATION memInfo;
    if (!VirtualQuery((void*)address, &memInfo, sizeof(memInfo))) {
        if (log) {
            fprintf(log, "%s %d\n", CONSOLE_TEXT("VirtualQuery failed: ошибка", "VirtualQuery failed: error"), GetLastError());
            fclose(log);
        }
        return FALSE;
    }
    if (log) {
        fprintf(log, "%s\n", CONSOLE_TEXT("  Информация о памяти:", "  Memory information:"));
        fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("  База:", "  Base:"), memInfo.AllocationBase);
        fprintf(log, "%s %d %s\n", CONSOLE_TEXT("  Размер региона:", "  Region size:"), memInfo.RegionSize, CONSOLE_TEXT("байт", "bytes"));
        fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("  Защита:", "  Protection:"), memInfo.Protect);
        fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("  Состояние:", "  State:"), memInfo.State);
        fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("  Тип:", "  Type:"), memInfo.Type);
    }

    // Проверяем права доступа
    if (!(memInfo.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) {
        if (log) {
            fprintf(log, "%s 0x%08X\n", CONSOLE_TEXT("Память защищена от чтения:", "Memory protected from reading:"), memInfo.Protect);
            fclose(log);
        }
        return FALSE;
    }

    // Пробуем прочитать память
    SIZE_T bytesRead;
    if (ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead)) {
        if (log) {
            fprintf(log, "%s %d/%d %s\n", CONSOLE_TEXT("Успешно прочитано:", "Successfully read:"), bytesRead, size, CONSOLE_TEXT("байт", "bytes"));
            fprintf(log, "%s ", CONSOLE_TEXT("Первые 16 байт:", "First 16 bytes:"));
            for (int i = 0; i < min(16, size); i++) {
                fprintf(log, "%02X ", ((BYTE*)buffer)[i]);
            }
            fprintf(log, "\n");
            fclose(log);
        }
        return (bytesRead == size);
    }

    // Если чтение не удалось
    DWORD lastError = GetLastError();
    if (log) {
        fprintf(log, "%s %d\n", CONSOLE_TEXT("ReadProcessMemory failed: ошибка", "ReadProcessMemory failed: error"), lastError);
        fprintf(log, "%s\n", CONSOLE_TEXT("Пробуем снять защиту...", "Attempting to remove protection..."));
    }

    // Пробуем снять защиту
    DWORD oldProtect;
    if (VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        BOOL result = ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead);
        VirtualProtect((void*)address, size, oldProtect, &oldProtect);
        if (log) {
            if (result) {
                fprintf(log, "%s %d/%d %s\n", CONSOLE_TEXT("Успешно после снятия защиты:", "Success after protection removal:"), bytesRead, size, CONSOLE_TEXT("байт", "bytes"));
            } else {
                fprintf(log, "%s %d\n", CONSOLE_TEXT("Не удалось даже после снятия защиты: ошибка", "Failed even after protection removal: error"), GetLastError());
            }
            fclose(log);
        }
        return result && (bytesRead == size);
    }
    if (log) {
        fprintf(log, "%s %d\n", CONSOLE_TEXT("VirtualProtect тоже failed: ошибка", "VirtualProtect also failed: error"), GetLastError());
        fclose(log);
    }
    return FALSE;
}
/////////////////////////////////////////////////////////////////////////////