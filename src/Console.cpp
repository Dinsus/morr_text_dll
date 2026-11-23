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
    // Фаза D (HealthEngine2 D.1): в M (1.2.0722) ValidateLayout не вызывается,
    // поэтому адрес консоли проверяем сами: jz 0F 84 18 01 00 00 по 0x4F3F10.
    if (mw_version == MW_MORROWIND)
    {
        const BYTE consoleSig[6] = { 0x0F, 0x84, 0x18, 0x01, 0x00, 0x00 };
        if (hook_addr_console == 0 || !VerifyBytes(hook_addr_console, consoleSig, 6))
        {
            WarningPrn(TEXT_RUEN("Консоль: байты 1.2.0722 по 0x4F3F10 не совпали, хук НЕ установлен.", "Console: bytes 1.2.0722 at 0x4F3F10 do not match, hook NOT installed."));
            return;
        }
    }
    // ВСЯ МАГИЯ В ОДНОЙ СТРОКЕ! - Зависимости сохранены
    ReplaceCode(INST_JMP, hook_addr_console, (DWORD)&ParseConsoleSTUB, 6);
}
//////////////////////////////////////////////////////////////////////