//src/1ConsoleEngine/ConsoleCommand.cpp
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include "Version.h"  // ГЛОБАЛЬНАЯ ВЕРСИЯ
//////////////////////////////////////////////////////////////////////
// GameCommandLineVersion
// -------------------------------------------------------------------
// Команда проверки версии ВСЕЙ DLL
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLineVersion(char** argv, int argc)
{
    Con_Printf("=== Angel's Text.dll (обновлен ksteel в 2025 году) v%d.%.2d ===", 
            HIWORD(TEXT_DLL_VERSION), LOWORD(TEXT_DLL_VERSION));
    Con_Printf("Build: %s @ %s", __DATE__, __TIME__);
    Con_Printf("Архитектура: Модульная очищенная система text.dll");
    Con_Printf("Проведен рефакторинг: много спутанных строк заменены на несколько чистых самодастаточных модулей, оригинальные патчи вынесены в отдельную папку");
    Con_Printf("Добавлены подробные описания ко всем консольным командам и примеры как их применять");
    return TRUE;
}
//////////////////////////////////////////////////////////////////////