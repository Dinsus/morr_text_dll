// src/1ConsoleCore/ConsoleEngine.cpp
//////////////////////////////////////////////////////////////////////
// ConsoleEngine.cpp
// -------------------------------------------------------------------
// $Id: ConsoleEngine.cpp,v 1.1 2025-10-13 20:55: ksteel 
// ЯДРО КОНСОЛИ - только парсинг и диспетчеризация команд
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include <windows.h>
#include "Headers_1ConsoleEngine/ConsoleEngine.h"
#include "Headers_1ConsoleEngine/ConsoleCommands.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// ВНЕШНИЕ ПЕРЕМЕННЫЕ И ФУНКЦИИ
extern DWORD* gamedatap;  // Из оригинального Console.cpp

// ВНЕШНИЙ РЕЕСТР КОМАНД (определен в ConsoleCommands.cpp)
extern GAMECOMMANDSTRUCT GameCommands[];
//////////////////////////////////////////////////////////////////////
// Con_Printf
// -------------------------------------------------------------------
// БЕЗОПАСНАЯ ПЕЧАТЬ В КОНСОЛИ
//////////////////////////////////////////////////////////////////////
void Con_Printf(char* format, ...)
{
    char tmp[2048];  // Увеличили буфер в 2 раза
    va_list argptr;
    va_start(argptr, format);
    _vsnprintf(tmp, sizeof(tmp), format, argptr);  // Безопасный размер
    tmp[sizeof(tmp) - 1] = '\0';  // Гарантия завершения строки
    va_end(argptr);
    game_con_printf(*gamedatap, tmp);  // вызов
}
//////////////////////////////////////////////////////////////////////
// FindGameCommand
// -------------------------------------------------------------------
// ПОИСК КОМАНДЫ ПО ИМЕНИ
//////////////////////////////////////////////////////////////////////
GAMECOMMANDSTRUCT* PRIVATE FindGameCommand(char* name)
{
    GAMECOMMANDSTRUCT* gcs = GameCommands;
    while (gcs->szName) {
        if (!stricmp(gcs->szName, name))
            return gcs;
        gcs++;
    }
    return NULL;
}
//////////////////////////////////////////////////////////////////////
// GameCommandLine
// -------------------------------------------------------------------
// ПАРСЕР КОМАНДНОЙ СТРОКИ - сердце консоли
//////////////////////////////////////////////////////////////////////
BOOL PRIVATE GameCommandLine(char* raw)
{
    char* p;
    char normal_buf[1024];  // Быстрый стековый буфер
    char* buf = normal_buf;  // Указатель на активный буфер
    char* argv[64];          // Уменьшили для безопасности
    int argc = 0;
    GAMECOMMANDSTRUCT* gcs;
    if (!raw) 
        return FALSE;

    // УМНОЕ ВЫДЕЛЕНИЕ БУФЕРА
    size_t raw_len = strlen(raw);
    if (raw_len >= sizeof(normal_buf) - 1) {
        // Для длинных скриптов - динамический буфер
        buf = (char*)malloc(4096);
        if (!buf) {
            buf = normal_buf;  // Fallback на случай ошибки
        }
    }

    // БЕЗОПАСНОЕ КОПИРОВАНИЕ
    size_t buf_size = (buf == normal_buf) ? sizeof(normal_buf) : 4096;
    strncpy(buf, raw, buf_size - 1);
    buf[buf_size - 1] = '\0';  // Гарантируем завершение строки
    // Инициализация указателей
    argv[0] = p = buf;
    // Пропускаем начальные пробелы
    while ((unsigned char)*p <= ' ' && *p != 0)
        p++;
    // Проверяем префикс команды
    // если не '.' то не наша команда
    if (*p != '.') {
        if (buf != normal_buf) free(buf);  // Очистка
        return FALSE;
    }
    p++;
    // Пропускаем пробелы после префикса
    while ((unsigned char)*p <= ' ' && *p != 0)
        p++;
    // Достигли конца командной строки?
    if (*p == 0) {
        if (buf != normal_buf) free(buf);  // Очистка
        return FALSE;
    }
    argc = 0;
    
	// Фаза E (HealthEngine2 E.2): ограничение argc < 63 — длинная строка
	// с '.' и множеством слов раньше переполняла argv[64] на стеке (баг фичи 7).
    argv[argc++] = p;
    // Разбор командной строки на токены
    while (*p != 0) {
        if ((unsigned char)*p <= ' ') {
            *(p++) = 0;  // Разделитель токенов
            while ((unsigned char)*p <= ' ' && *p != 0)
                p++;
            if (*p != 0)
                if (argc < 63)
                    argv[argc++] = p;
        } else {
            p++;
        }
    }
    // Поиск и выполнение команды
    gcs = FindGameCommand(argv[0]);
    if (gcs) {
        if (!gcs->pFunc(argv, argc))
        {
            if (gcs->szUsage != NULL && gcs->szUsage[0] != '\0')
                Con_Printf(CONSOLE_TEXT("Применение:%s", "Usage:%s"), gcs->szUsage);
        }
    } else {
        Con_Printf(CONSOLE_TEXT("Неизвестная команда:%s", "Unknown command:%s"), argv[0]);
    }

    // ОЧИСТКА ПАМЯТИ
    if (buf != normal_buf)
        free(buf);
    return TRUE;
}
//////////////////////////////////////////////////////////////////////