//src/1ConsoleEngine/ConsoleCommand.cpp
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"   // Для Con_Printf и CONSOLE_TEXT
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include "Version.h"  // ГЛОБАЛЬНАЯ ВЕРСИЯ
//////////////////////////////////////////////////////////////////////
// GameCommandLineVersion
// -------------------------------------------------------------------
// Команда проверки версии ВСЕЙ DLL
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLineVersion(char** argv, int argc)
{   
    // Используем CONSOLE_TEXT для заголовка
    Con_Printf(CONSOLE_TEXT(
        "=== Angel's Text.dll (обновлен ksteel в 2025 году) v%d.%.2d.%d (версия 3.02.1)===",
        "=== Angel's Text.dll (updated by ksteel in 2025) v%d.%.2d.%d (version 3.02.1)==="
    ), HIWORD(TEXT_DLL_VERSION), HIBYTE(LOWORD(TEXT_DLL_VERSION)), LOBYTE(LOWORD(TEXT_DLL_VERSION)));
    // Build универсален
    Con_Printf(CONSOLE_TEXT(
            "Архитектура: Модульная очищенная система text.dll",
            "Architecture: Modular cleaned text.dll system"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Проведен рефакторинг: много спутанных строк заменены на несколько чистых самодастаточных модулей, оригинальные патчи вынесены в отдельную папку",
        "Refactored: Many tangled lines replaced with several clean, self-sufficient modules, original patches moved to a separate folder"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Добавлены подробные описания ко всем консольным командам и примеры как их применять",
        "Added detailed descriptions to all console commands and examples of how to use them"
    ));
    return TRUE;
}
//////////////////////////////////////////////////////////////////////