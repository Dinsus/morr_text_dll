//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/HelpCommand.cpp
// -------------------------------------------------------------------
// Команда помощи - чистый и focused модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
//////////////////////////////////////////////////////////////////////
// GameCommandLineHelp
// -------------------------------------------------------------------
// ЧИСТАЯ КОМАНДА ПОМОЩИ - только её логика
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLineHelp(char** argv, int argc)
{
    if (argc > 1)
        return FALSE;
    // Заголовок
    Con_Printf("доступные команды Angel-консоли (обновлено ksteel в 2025 году). Все команды начинаются с ТОЧКИ:");
    // Вывод всех доступных команд - оригинальный цикл
    for (int i = 0; GameCommands[i].szName != NULL; i++) {
        Con_Printf(" .%s", GameCommands[i].szName);
    }
    return TRUE;
}
//////////////////////////////////////////////////////////////////////