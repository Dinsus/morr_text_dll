// src/1ConsoleEngine/ConsoleCommand/ConsoleCommands.cpp - Центральный реестр команд
#include "stdafx.h"
#include <windows.h>
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"
//////////////////////////////////////////////////////////////////////
// GameCommands - ЦЕНТРАЛЬНЫЙ РЕЕСТР КОМАНД
//////////////////////////////////////////////////////////////////////
GAMECOMMANDSTRUCT GameCommands[] = {
    {
    "help",
    GameCommandLineHelp,
    " .help Выдает список команд"},
    {
    "version", 
    GameCommandLineVersion,
    " .version Отображает подробную информацию о версии."},
    {
    "dump",
    GameCommandLineDump, 
    " .dump <f|d|u|w|b|s> <adress>"},
    {
    "priority",
    GameCommandLinePriority,
    " .priority <1|2|3> Установить приоритет процесса на <Нормальный|Высокий|Реального времени>"},
    {
    "fps",
    GameCommandLineFPS,
    " .fps max <maxfps> установить максимальный фпс\n"
    },
    {
    NULL,
    }
};
//////////////////////////////////////////////////////////////////////