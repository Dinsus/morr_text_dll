//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/DumpCommand.cpp
// -------------------------------------------------------------------
// Умная команда дампа памяти с подсказками
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf и CONSOLE_TEXT
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <windows.h>  // Для IsBadReadPtr
#include <stdlib.h>
//////////////////////////////////////////////////////////////////////
// ShowDumpHelp
// -------------------------------------------------------------------
// Показывает подсказку по типам дампа
//////////////////////////////////////////////////////////////////////
static void ShowDumpHelp() {
    // Применяем макрос CONSOLE_TEXT
    Con_Printf(CONSOLE_TEXT(
        "=== Команда .dump - дамп памяти ===",
        "=== .dump command - memory dump ==="
    ));
    Con_Printf(CONSOLE_TEXT(
        "Использование: .dump <тип> <адрес>",
        "Usage: .dump <type> <address>"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Типы данных:",
        "Data types:"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  f - float (число с плавающей точкой)",
        "  f - float"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  d - double (двойная точность)",
        "  d - double"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  u - DWORD (32-битное целое)",
        "  u - DWORD (32-bit integer)"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  w - WORD (16-битное целое)",
        "  w - WORD (16-bit integer)"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  b - BYTE (8-битное целое)",
        "  b - BYTE (8-bit integer)"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  s - string (строка)",
        "  s - string"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Пример: .dump s 0x400000",
        "Example: .dump s 0x400000"
    ));
}
//////////////////////////////////////////////////////////////////////
// GameCommandLineDump
// -------------------------------------------------------------------
// УМНАЯ КОМАНДА ДАМПА - с подсказками и безопасным чтением
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLineDump(char** argv, int argc)
{
    // Показ помощи если нет параметров или help
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "help"))) {
        ShowDumpHelp();
        return TRUE;
    }
    // Проверка минимального количества параметров
    if (argc != 3) {
        Con_Printf(CONSOLE_TEXT("Ошибка: Неверное количество параметров", "Error: Invalid parameter count"));
        ShowDumpHelp();
        return FALSE;
    }
    // Парсинг адреса
    char* endptr;
    DWORD address = strtol(argv[2], &endptr, 16);

    // Проверка корректности адреса
    if (endptr - argv[2] == 0 || address < 0x400000) {
        Con_Printf(CONSOLE_TEXT("Ошибка: Неверный адрес: %s", "Error: Invalid address: %s"), argv[2]);
        return FALSE;
    }

    // G.10.10: проверяем читаемость нужного объёма до разыменования
    switch (argv[1][0]) {
    case 'f':
    case 'u':
        if (IsBadReadPtr((void*)address, 4) != 0) {
            Con_Printf(CONSOLE_TEXT("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", "%8.8X: [UNREADABLE MEMORY]"), address);
            return TRUE;
        }
        break;
    case 'd':
        if (IsBadReadPtr((void*)address, 8) != 0) {
            Con_Printf(CONSOLE_TEXT("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", "%8.8X: [UNREADABLE MEMORY]"), address);
            return TRUE;
        }
        break;
    case 'w':
        if (IsBadReadPtr((void*)address, 2) != 0) {
            Con_Printf(CONSOLE_TEXT("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", "%8.8X: [UNREADABLE MEMORY]"), address);
            return TRUE;
        }
        break;
    case 'b':
        if (IsBadReadPtr((void*)address, 1) != 0) {
            Con_Printf(CONSOLE_TEXT("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", "%8.8X: [UNREADABLE MEMORY]"), address);
            return TRUE;
        }
        break;
    case 's':
        if (IsBadStringPtrA((LPCSTR)address, 1024) != 0) {
            Con_Printf(CONSOLE_TEXT("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", "%8.8X: [UNREADABLE MEMORY]"), address);
            return TRUE;
        }
        break;
    default:
        break;
    }

    // Обработка разных типов данных
    switch (argv[1][0]) {
    case 'f':
        Con_Printf("%8.8X: %f", address, *(float*)address);
        break;
    case 'd':
        Con_Printf("%8.8X: %f", address, *(double*)address);
        break;
    case 'u':
        Con_Printf("%8.8X: %8.8X", address, *(DWORD*)address);
        break;
    case 'w':
        Con_Printf("%8.8X: %8.8X", address, *(WORD*)address);
        break;
    case 'b':
        Con_Printf("%8.8X: %2.2X", address, *(BYTE*)address);
        break;
    case 's':
        // БЕЗОПАСНОЕ ЧТЕНИЕ СТРОКИ (проверка IsBadStringPtrA выше)
        Con_Printf("%8.8X: %s", address, (char*)address);
        break;
    default:
        Con_Printf(CONSOLE_TEXT("Ошибка: Неизвестный тип данных '%c'", "Error: Unknown data type '%c'"), argv[1][0]);
        ShowDumpHelp();
        return FALSE;
    }
    return TRUE;
}
//////////////////////////////////////////////////////////////////////