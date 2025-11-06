// src/1ConsoleEngine/ConsoleCommand/ConsoleCommands.cpp - Центральный реестр команд
#include "stdafx.h"
#include <windows.h>
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"   // Для Con_Printf и CONSOLE_TEXT
//////////////////////////////////////////////////////////////////////
// GameCommands - ЦЕНТРАЛЬНЫЙ РЕЕСТР КОМАНД
//////////////////////////////////////////////////////////////////////
GAMECOMMANDSTRUCT GameCommands[] = {
    {
    "help",
    GameCommandLineHelp,
    NULL // "Ампутация не нужного текста"
    },
    {
    "version", 
    GameCommandLineVersion,
    NULL // "Ампутация не нужного текста"
    },
    {
    "dump",
    GameCommandLineDump, 
    NULL // "Ампутация не нужного текста"
    },
    {
    "priority",
    GameCommandLinePriority,
    NULL // "Ампутация не нужного текста"
    },
    {
    "fps",
    GameCommandLineFPS,
    NULL // "Ампутация не нужного текста"
    },
    {
    NULL,
    }
};
//////////////////////////////////////////////////////////////////////