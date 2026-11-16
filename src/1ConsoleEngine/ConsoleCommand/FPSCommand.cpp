//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/FPSCommand.cpp
// -------------------------------------------------------------------
// Команда управления FPS - чистый модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf и CONSOLE_TEXT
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
    // Применяем макрос CONSOLE_TEXT
    Con_Printf(CONSOLE_TEXT(
        "=== Команда .fps - управление кадровой частотой ===",
        "=== .fps command - frame rate control ==="
    ));
    Con_Printf(CONSOLE_TEXT(
        "Использование:",
        "Usage:"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  .fps                    - текущие значения FPS",
        "  .fps                    - show current FPS values"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  .fps max <значение>     - установить максимальный FPS",
        "  .fps max <value>      - set maximum FPS"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Пример: .fps max 60       - установить лимит 60 FPS",
        "Example: .fps max 60       - set FPS limit to 60"
    ));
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
        Con_Printf(CONSOLE_TEXT("Текущий максимальный FPS: %.1f", "Current Max FPS: %.1f"), currentMaxFPS);
        Con_Printf(CONSOLE_TEXT("Текущий FPS: %.1f", "Current FPS: %.1f"), currentFPS);
        ShowFPSHelp();
        return TRUE;
    }
    if (!stricmp(argv[1], "max")) {
        if (argc == 3) {
            // Установка максимального FPS
            float newFPS = (float)atof(argv[2]);
            *(float*)(gamedata + 0x10) = newFPS;
            Con_Printf(CONSOLE_TEXT("Максимальный FPS установлен: %.1f", "Maximum FPS set to: %.1f"), newFPS);
        } else {
            // Показ текущих значений FPS
            Con_Printf(CONSOLE_TEXT("Текущий максимальный FPS: %.1f", "Current Max FPS: %.1f"), currentMaxFPS);
            Con_Printf(CONSOLE_TEXT("Текущий FPS: %.1f", "Current FPS: %.1f"), currentFPS);
            Con_Printf(CONSOLE_TEXT("Использование: .fps max <значение>", "Usage: .fps max <value>"));
        }
        return TRUE;
    }
    // Неизвестная подкоманда
    Con_Printf(CONSOLE_TEXT("Неизвестная подкоманда: %s", "Unknown subcommand: %s"), argv[1]);
    ShowFPSHelp();
    return FALSE;
}
//////////////////////////////////////////////////////////////////////