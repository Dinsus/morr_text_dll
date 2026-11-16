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
        fprintf(log, " Время: %s\n", __TIMESTAMP__);
        fprintf(log, " Адрес: 0x%08X\n", address);
        fprintf(log, " Размер: %d байт\n", size);
    }
    if (!buffer || size <= 0 || size > 4096) {
        if (log) {
            fprintf(log, " Ошибка: неверные параметры\n");
            fclose(log);
        }
        return FALSE;
    }

    // Проверяем информацию о памяти
    MEMORY_BASIC_INFORMATION memInfo;
    if (!VirtualQuery((void*)address, &memInfo, sizeof(memInfo))) {
        if (log) {
            fprintf(log, " VirtualQuery failed: ошибка %d\n", GetLastError());
            fclose(log);
        }
        return FALSE;
    }
    if (log) {
        fprintf(log, "   Информация о памяти:\n");
        fprintf(log, "   База: 0x%08X\n", memInfo.AllocationBase);
        fprintf(log, "   Размер региона: %d байт\n", memInfo.RegionSize);
        fprintf(log, "   Защита: 0x%08X\n", memInfo.Protect);
        fprintf(log, "   Состояние: 0x%08X\n", memInfo.State);
        fprintf(log, "   Тип: 0x%08X\n", memInfo.Type);
    }

    // Проверяем права доступа
    if (!(memInfo.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) {
        if (log) {
            fprintf(log, " Память защищена от чтения: 0x%08X\n", memInfo.Protect);
            fclose(log);
        }
        return FALSE;
    }

    // Пробуем прочитать память
    SIZE_T bytesRead;
    if (ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead)) {
        if (log) {
            fprintf(log, " Успешно прочитано: %d/%d байт\n", bytesRead, size);
            fprintf(log, " Первые 16 байт: ");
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
        fprintf(log, " ReadProcessMemory failed: ошибка %d\n", lastError);
        fprintf(log, " Пробуем снять защиту...\n");
    }

    // Пробуем снять защиту
    DWORD oldProtect;
    if (VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        BOOL result = ReadProcessMemory(GetCurrentProcess(), (void*)address, buffer, size, &bytesRead);
        VirtualProtect((void*)address, size, oldProtect, &oldProtect);
        if (log) {
            if (result) {
                fprintf(log, " Успешно после снятия защиты: %d/%d байт\n", bytesRead, size);
            } else {
                fprintf(log, " Не удалось даже после снятия защиты: ошибка %d\n", GetLastError());
            }
            fclose(log);
        }
        return result && (bytesRead == size);
    }
    if (log) {
        fprintf(log, " VirtualProtect тоже failed: ошибка %d\n", GetLastError());
        fclose(log);
    }
    return FALSE;
}
/////////////////////////////////////////////////////////////////////////////