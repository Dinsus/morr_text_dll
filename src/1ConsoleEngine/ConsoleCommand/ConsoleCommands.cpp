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
    ".help" // "Ампутация не нужного текста"
    },
    {
    "version", 
    GameCommandLineVersion,
    ".version" // "Ампутация не нужного текста"
    },
    {
    "dump",
    GameCommandLineDump, 
    ".dump <type> <address>" // "Ампутация не нужного текста"
    },
    {
    "priority",
    GameCommandLinePriority,
    ".priority <1|2|3>" // "Ампутация не нужного текста"
    },
    {
    "fps",
    GameCommandLineFPS,
    ".fps [max <value>]" // "Ампутация не нужного текста"
    },
    {
    NULL,
    }
};
//////////////////////////////////////////////////////////////////////