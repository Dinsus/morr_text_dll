//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/DumpCommand.cpp
// -------------------------------------------------------------------
// Умная команда дампа памяти с подсказками
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <windows.h>  // Для IsBadReadPtr
#include <stdlib.h>
//////////////////////////////////////////////////////////////////////
// ShowDumpHelp
// -------------------------------------------------------------------
// Показывает подсказку по типам дампа
//////////////////////////////////////////////////////////////////////
static void ShowDumpHelp() {
    Con_Printf("=== Команда .dump - дамп памяти ===");
    Con_Printf("Использование: .dump <тип> <адрес>");
    Con_Printf("Типы данных:");
    Con_Printf("  f - float (число с плавающей точкой)");
    Con_Printf("  d - double (двойная точность)");
    Con_Printf("  u - DWORD (32-битное целое)");
    Con_Printf("  w - WORD (16-битное целое)");
    Con_Printf("  b - BYTE (8-битное целое)");
    Con_Printf("  s - string (строка)");
    Con_Printf("Пример: .dump s 0x400000");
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
        Con_Printf("Ошибка: Неверное количество параметров");
        ShowDumpHelp();
        return FALSE;
    }
    // Парсинг адреса
    char* endptr;
    DWORD address = strtol(argv[2], &endptr, 16);

    // Проверка корректности адреса
    if (endptr - argv[2] == 0 || address < 0x400000) {
        Con_Printf("Ошибка: Неверный адрес: %s", argv[2]);
        return TRUE;
    }

    // Обработка разных типов данных
    switch (argv[1][0]) {
    case 'f':
        Con_Printf("%8.8X: %f", address, *(float*)address);
        break;
    case 'd':
        Con_Printf("%8.8X: %8.8X", address, *(double*)address);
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
        // БЕЗОПАСНОЕ ЧТЕНИЕ СТРОКИ
        if (IsBadReadPtr((void*)address, 1) == 0) {
            Con_Printf("%8.8X: %s", address, (char*)address);
        } else {
            Con_Printf("%8.8X: [НЕДОСТУПНАЯ ПАМЯТЬ]", address);
        }
        break;
    default:
        Con_Printf("Ошибка: Неизвестный тип данных '%c'", argv[1][0]);
        ShowDumpHelp();
        return FALSE;
    }
    return TRUE;
}
//////////////////////////////////////////////////////////////////////