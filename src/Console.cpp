//////////////////////////////////////////////////////////////////////
// src/Console.cpp
// -------------------------------------------------------------------
// $Id: Console.cpp,v 1.2 2025-10-13 21:40:00 ksteel
// ТЕПЕРЬ - КООРДИНАТОР МОДУЛЬНОЙ СИСТЕМЫ КОНСОЛИ!
// БЫЛО: 420 строк  СТАЛО: 68 строк
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include <windows.h>
#include "Headers_1ConsoleEngine/ConsoleEngine.h"       // Ядро обработки команд
#include "Headers_1ConsoleEngine/ConsoleCommands.h"     // Все команды
#include "Headers_2HelperFunctions/MemorySafeOps.h"     // Заголовок всех хелперов

// ВНЕШНИЕ ПЕРЕМЕННЫЕ ИЗ ОРИГИНАЛЬНОГО ПРОЕКТА
extern DWORD* gamedatap;                    // Указатель на данные игры
extern DWORD hook_addr_console;             // Адрес хука консоли
extern DWORD con_hook_normal_exit;          // Адрес нормального выхода
extern DWORD con_hook_error_exit;           // Адрес выхода при ошибке
//////////////////////////////////////////////////////////////////////
// ParseConsoleSTUB
// -------------------------------------------------------------------
// НИЗКОУРОВНЕВЫЙ ПЕРЕХВАТЧИК
//////////////////////////////////////////////////////////////////////
void __declspec(naked) ParseConsoleSTUB()
{
    __asm {
    begin:
        nop                     // Место для оригинального кода
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        jz done_error

        pushad
        mov      eax, [ebp+5ch]
        push eax
        call GameCommandLine    
        add esp,4
        test eax,eax
        popad
        jnz done_error

    done_ok:
        jmp  [con_hook_normal_exit]
    done_error:
        jmp  [con_hook_error_exit]
    }
}
//////////////////////////////////////////////////////////////////////
// InitConsole()
// -------------------------------------------------------------------
// ИНИЦИАЛИЗАЦИЯ - теперь всего 3 строки!
//////////////////////////////////////////////////////////////////////
void InitConsole()
{
    // ВСЯ МАГИЯ В ОДНОЙ СТРОКЕ! - Зависимости сохранены
    ReplaceCode(INST_JMP, hook_addr_console, (DWORD)&ParseConsoleSTUB, 6);
}
//////////////////////////////////////////////////////////////////////