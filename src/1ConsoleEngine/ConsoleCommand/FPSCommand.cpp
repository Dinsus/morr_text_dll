//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/FPSCommand.cpp
// -------------------------------------------------------------------
// Команда управления FPS - чистый модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <stdlib.h>

// Внешние игровые данные (определены в основном коде)
extern DWORD* gamedatap;
//////////////////////////////////////////////////////////////////////
// ShowFPSHelp
// -------------------------------------------------------------------
// Показывает помощь по команде FPS
//////////////////////////////////////////////////////////////////////
static void ShowFPSHelp() {
    Con_Printf("=== Команда .fps - управление кадровой частотой ===");
    Con_Printf("Использование:");
    Con_Printf("  .fps                    - текущие значения FPS");
    Con_Printf("  .fps max <значение>     - установить максимальный FPS");
    Con_Printf("Пример: .fps max 60       - установить лимит 60 FPS");
}
//////////////////////////////////////////////////////////////////////
// GameCommandLineFPS
// -------------------------------------------------------------------
// УЛУЧШЕННАЯ КОМАНДА FPS - с помощью и текущими значениями
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLineFPS(char** argv, int argc)
{
    DWORD& gamedata = *gamedatap;
    float currentMaxFPS = *(float*)(gamedata + 0x10);
    float currentFPS = *(float*)(gamedata + 0x14);

    // Показ помощи если нет параметров
    if (argc == 1) {
        Con_Printf("Текущий максимальный FPS: %.1f", currentMaxFPS);
        Con_Printf("Текущий FPS: %.1f", currentFPS);
        ShowFPSHelp();
        return TRUE;
    }
    if (!stricmp(argv[1], "max")) {
        if (argc == 3) {
            // Установка максимального FPS
            float newFPS = (float)atof(argv[2]);
            *(float*)(gamedata + 0x10) = newFPS;
            Con_Printf("Максимальный FPS установлен: %.1f", newFPS);
        } else {
            // Показ текущих значений FPS
            Con_Printf("Текущий максимальный FPS: %.1f", currentMaxFPS);
            Con_Printf("Текущий FPS: %.1f", currentFPS);
            Con_Printf("Использование: .fps max <значение>");
        }
        return TRUE;
    }
    // Неизвестная подкоманда
    Con_Printf("Неизвестная подкоманда: %s", argv[1]);
    ShowFPSHelp();
    return FALSE;
}
//////////////////////////////////////////////////////////////////////