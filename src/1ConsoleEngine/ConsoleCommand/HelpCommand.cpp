//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/HelpCommand.cpp
// -------------------------------------------------------------------
// Команда помощи - чистый и focused модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf и CONSOLE_TEXT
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
// Используем наш новый билингвальный макрос
    Con_Printf(CONSOLE_TEXT(
        "Доступные команды Angel-консоли (обновлено ksteel в 2025 году). Все команды начинаются с ТОЧКИ:",
        "Available Angel-console commands (updated by ksteel in 2025). All commands start with a DOT:"
    ));
    Con_Printf(CONSOLE_TEXT(
        "(Вы можете ввести команду без значения, что вызовет подробную справку по данной команде).",
        "(You can enter a command without a value, which will bring up detailed help for that command)."
    ));
    
    // "АМПУТАЦИЯ" "мёртвого цикла", оставлю как воспоминание о желании Angel Death
    // о его не реализованном цикле
    // for (int i = 0; GameCommands[i].szName != NULL; i++) {
    //     Con_Printf(" .%s", GameCommands[i].szName);
    // }
    // Вручную прописанный, билингвальный список команд.
    // Теперь этот файл отвечает за ВЕСЬ текст справки.
    
    // ОСНОВНЫЕ КОМАНДЫ
    Con_Printf(CONSOLE_TEXT("=== ОСНОВНЫЕ КОМАНДЫ ===", "=== BASIC COMMANDS ==="));
    Con_Printf(CONSOLE_TEXT(" .help     - Показывает этот список", 
                            " .help     - Shows this list"));
    Con_Printf(CONSOLE_TEXT(" .version  - Информация о версии DLL", 
                            " .version  - DLL version information"));

    Con_Printf(""); // Пустая строка

    // СИСТЕМНЫЕ НАСТРОЙКИ  
    Con_Printf(CONSOLE_TEXT("=== СИСТЕМНЫЕ НАСТРОЙКИ ===", "=== SYSTEM SETTINGS ==="));
    Con_Printf(CONSOLE_TEXT(" .priority - Приоритет процесса (1-N,2-H,3-R)", 
                            " .priority - Process priority (1-N,2-H,3-R)"));
    Con_Printf(CONSOLE_TEXT(" .fps      - Установить макс. FPS", 
                            " .fps      - Set maximum FPS"));

    Con_Printf(""); // Пустая строка

    // ДИАГНОСТИКА
    Con_Printf(CONSOLE_TEXT("=== ДИАГНОСТИКА ===", "=== DIAGNOSTICS ==="));
    Con_Printf(CONSOLE_TEXT(" .dump     - Дамп памяти (t: f,d,u,w,b,s)", 
                            " .dump     - Memory dump (t: f,d,u,w,b,s)"));
    return TRUE;
}
//////////////////////////////////////////////////////////////////////