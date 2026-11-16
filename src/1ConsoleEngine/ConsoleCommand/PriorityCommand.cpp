//////////////////////////////////////////////////////////////////////
// src/1ConsoleEngine/ConsoleCommand/PriorityCommand.cpp
// -------------------------------------------------------------------
// Команда управления приоритетом процесса - чистый модуль
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_1ConsoleEngine/ConsoleEngine.h"  // Для Con_Printf и CONSOLE_TEXT
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <windows.h>  // Для SetPriorityClass
#include <stdlib.h> 
//////////////////////////////////////////////////////////////////////
// ShowPriorityHelp
// -------------------------------------------------------------------
// Показывает помощь по команде приоритета
//////////////////////////////////////////////////////////////////////
static void ShowPriorityHelp() {
    // Применяем макрос CONSOLE_TEXT ко всем строкам справки
    Con_Printf(CONSOLE_TEXT(
        "=== Команда .priority - управление приоритетом процесса ===",
        "=== .priority command - process priority control ==="
    ));
    Con_Printf(CONSOLE_TEXT(
        "Использование: .priority <уровень>",
        "Usage: .priority <level>"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Уровни приоритета:",
        "Priority levels:"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  1 - Обычный",
        "  1 - Normal"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  2 - Высокий",
        "  2 - High"
    ));
    Con_Printf(CONSOLE_TEXT(
        "  3 - Реального времени",
        "  3 - Realtime"
    ));
    Con_Printf(CONSOLE_TEXT(
        "Пример: .priority 2 - установить высокий приоритет",
        "Example: .priority 2 - set high priority"
    ));
}
//////////////////////////////////////////////////////////////////////
// GetCurrentPriority
// -------------------------------------------------------------------
// Определяет текущий приоритет процесса
//////////////////////////////////////////////////////////////////////
static const char* GetCurrentPriority() {
    DWORD priority = GetPriorityClass(GetCurrentProcess());
    switch (priority) {
        // Применяем макрос CONSOLE_TEXT к возвращаемым значениям
        case NORMAL_PRIORITY_CLASS: return CONSOLE_TEXT("Обычный (1)", "Normal (1)");
        case HIGH_PRIORITY_CLASS: return CONSOLE_TEXT("Высокий (2)", "High (2)");
        case REALTIME_PRIORITY_CLASS: return CONSOLE_TEXT("Реального времени (3)", "Realtime (3)");
        default: return CONSOLE_TEXT("Неизвестный", "Unknown");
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
        Con_Printf(CONSOLE_TEXT("Текущий приоритет процесса: %s", "Current process priority: %s"), GetCurrentPriority());
        ShowPriorityHelp();
        return TRUE;
    }
    if (argc != 2)
        return FALSE;
    const char* oldPriority = GetCurrentPriority();
    switch (atoi(argv[1])) {
    case 1:
        if (SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS)) {
            Con_Printf(CONSOLE_TEXT(" Приоритет изменён: %s на Обычный (1)", " Priority changed: %s to Normal (1)"), oldPriority);
        } else {
            Con_Printf(CONSOLE_TEXT(" Ошибка: Не удалось установить приоритет", " Error: Failed to set priority"));
        }
        break;
    case 2:
        if (SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS)) {
            Con_Printf(CONSOLE_TEXT(" Приоритет изменён: %s на Высокий (2)", " Priority changed: %s to High (2)"), oldPriority);
        } else {
            Con_Printf(CONSOLE_TEXT(" Ошибка: Не удалось установить приоритет", " Error: Failed to set priority"));
        }
        break;
    case 3:
        if (SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS)) {
            Con_Printf(CONSOLE_TEXT(" Приоритет изменен: %s на Реального времени (3)", " Priority changed: %s to Realtime (3)"), oldPriority);
        } else {
            Con_Printf(CONSOLE_TEXT(" Ошибка: Не удалось установить приоритет", " Error: Failed to set priority"));
        }
        break;
    default:
        Con_Printf(CONSOLE_TEXT(" Неверный уровень приоритета: %s", " Invalid priority level: %s"), argv[1]);
        ShowPriorityHelp();
        return FALSE;
    }
    return TRUE;
}
//////////////////////////////////////////////////////////////////////