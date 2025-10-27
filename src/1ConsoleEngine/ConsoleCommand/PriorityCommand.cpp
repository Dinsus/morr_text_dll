//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/PriorityCommand.cpp
// -------------------------------------------------------------------
// Команда управления приоритетом процесса - чистый модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <windows.h>  // Для SetPriorityClass
#include <stdlib.h> 
//////////////////////////////////////////////////////////////////////
// ShowPriorityHelp
// -------------------------------------------------------------------
// Показывает помощь по команде приоритета
//////////////////////////////////////////////////////////////////////
static void ShowPriorityHelp() {
    Con_Printf("=== Команда .priority - управление приоритетом процесса ===");
    Con_Printf("Использование: .priority <уровень>");
    Con_Printf("Уровни приоритета:");
    Con_Printf("  1 - Normal    (Обычный)");
    Con_Printf("  2 - High      (Высокий)");
    Con_Printf("  3 - Realtime  (Реального времени)");
    Con_Printf("Пример: .priority 2 - установить высокий приоритет");
}
//////////////////////////////////////////////////////////////////////
// GetCurrentPriority
// -------------------------------------------------------------------
// Определяет текущий приоритет процесса
//////////////////////////////////////////////////////////////////////
static const char* GetCurrentPriority() {
    DWORD priority = GetPriorityClass(GetCurrentProcess());
    switch (priority) {
        case NORMAL_PRIORITY_CLASS: return "Normal (1)";
        case HIGH_PRIORITY_CLASS: return "High (2)";
        case REALTIME_PRIORITY_CLASS: return "Realtime (3)";
        default: return "Unknown";
    }
}
//////////////////////////////////////////////////////////////////////
// GameCommandLinePriority
// -------------------------------------------------------------------
// УЛУЧШЕННАЯ КОМАНДА ПРИОРИТЕТА - с помощью и текущим статусом
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLinePriority(char** argv, int argc)
{
    // Показ помощи если нет параметров
    if (argc == 1) {
        Con_Printf("Текущий приоритет процесса: %s", GetCurrentPriority());
        ShowPriorityHelp();
        return TRUE;
    }
    if (argc != 2)
        return FALSE;
    const char* oldPriority = GetCurrentPriority();
    switch (atoi(argv[1])) {
    case 1:
        if (SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS)) {
            Con_Printf(" Приоритет изменёЁёЁёЁн: %s на Normal (1)", oldPriority);
        } else {
            Con_Printf(" Ошибка: Не удалось установить приоритет");
        }
        break;
    case 2:
        if (SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS)) {
            Con_Printf(" Приоритет изменен: %s на High (2)", oldPriority);
        } else {
            Con_Printf(" Ошибка: Не удалось установить приоритет");
        }
        break;
    case 3:
        if (SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS)) {
            Con_Printf(" Приоритет изменен: %s на Realtime (3)", oldPriority);
        } else {
            Con_Printf(" Ошибка: Не удалось установить приоритет");
        }
        break;
    default:
        Con_Printf(" Неверный уровень приоритета: %s", argv[1]);
        ShowPriorityHelp();
        return FALSE;
    }
    return TRUE;
}
//////////////////////////////////////////////////////////////////////