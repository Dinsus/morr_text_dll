/*
 * Copyright (C) 2004-2005 Angel Death
 *
 * Эта программа является свободным программным обеспечением; вы можете распространять ее и/или
 * изменять на условиях Стандартной общественной лицензии GNU, опубликованной Фондом
 * свободного программного обеспечения; либо версии 2 лицензии, либо (по вашему выбору)
 * любой более поздней версии.
 *
 * Эта программа распространяется в надежде, что она будет полезной,
 * но БЕЗ КАКИХ-ЛИБО ГАРАНТИЙ; даже без подразумеваемой гарантии
 * ТОВАРНОЙ ПРИГОДНОСТИ или ПРИГОДНОСТИ ДЛЯ ОПРЕДЕЛЕННЫХ ЦЕЛЕЙ.
 *
 * Более подробную информацию о Стандартной общественной лицензии GNU смотрите
 * во включенном файле (LICENSE.txt).
 *
 * Вы должны были получить копию Стандартной общественной лицензии GNU
 * вместе с этой программой; если нет, напишите в Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
/////////////////////////////////////////////////////////////////////////
// src\morr_text_dll.cpp : Определяет точку входа для DLL-приложения.
//-----------------------------------------------------------------------
// $Id: morr_text_dll.cpp,v 1.2 2005-09-15 17:20:13 AngelD Exp $
/////////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include <windows.h>
#include <stdio.h> // <-- Добавлено для нашего "лога первого вздоха"

HMODULE g_hModule = NULL; // Память для хранения хэндла нашей DLL
BOOL PRIVATE Initialize(void);
BOOL PRIVATE Unload( void );

// --- МОДИФИКАЦИЯ: Сигнатура изменена на билингвальную ---
// Функция для создания "лога первого вздоха" 
static void CreateFirstLightLog(const char* message_ru, const char* message_en)
{
    // Этот лог создаётся самым первым, до всего остального.
    // Он не использует наш AngelLogger, чтобы быть абсолютно независимым.
    // --- ИНЪЕКЦИЯ Используем CONSOLE_TEXT ---
    // (Примечание Аналитика: g_EnableRussianLocalization здесь ВСЕГДА false, лог будет английским)
    const char* message = CONSOLE_TEXT(message_ru, message_en);
    FILE* f = fopen("00_text_dll_first_light.log", "a");
    if (f)
    {
        fprintf(f, "%s\n", message);
        fclose(f);
    }
}
static BOOL APIENTRY DllMain(HANDLE hModule,
        DWORD  ul_reason_for_call,
        LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        // --- ЭТАП -1: ЧТЕНИЕ КОНФИГУРАЦИИ ПРЕЖДЕ ВСЕГО ---
        g_EnableRussianLocalization = GetPrivateProfileInt("General", "EnableRussianLocalization", 0, ".\\Angel.ini");
        // --- ЭТАП 0: "ЛОГ ПЕРВОГО ВЗДОХА" ---
        remove("00_text_dll_first_light.log"); // Очищаем старый лог при запуске
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("DLL_PROCESS_ATTACH: text.dll успешно загружена в процесс Morrowind.exe.", 
                            "DLL_PROCESS_ATTACH: text.dll successfully loaded into Morrowind.exe process.");
        g_hModule = (HMODULE)hModule; // Запоминаем себя
        DisableThreadLibraryCalls(g_hModule); // Оптимизация

        // --- ЭТАП 1: ЗАПУСК ВСЕХ СИСТЕМ ---
        if (!Initialize())
        {
            // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
            CreateFirstLightLog("ОШИБКА: Initialize() вернула FALSE. Принудительное завершение процесса.", 
                                "ERROR: Initialize() returned FALSE. Forcing process termination.");
            TerminateProcess(GetCurrentProcess(), -1);
        }
        break;

    case DLL_PROCESS_DETACH:
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("DLL_PROCESS_DETACH: Morrowind.exe выгружает text.dll. Начинаем процедуру отключения.", 
                            "DLL_PROCESS_DETACH: Morrowind.exe is unloading text.dll. Starting shutdown procedure.");
        Unload();
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("DLL_PROCESS_DETACH: Процедура отключения завершена.", 
                            "DLL_PROCESS_DETACH: Shutdown procedure completed.");
        break;
    }
    return TRUE;
}

// --- ОБЪЯВЛЕНИЯ ВНЕШНИХ ФУНКЦИЙ ---
char CD_Check();
extern "C" void EXPORT dummy() {};
void PrioritySet();
BOOL InitDialogEngine(void);
void UnloadDialogEngine(void);
extern bool g_EnableRussianLocalization; // Флаг для логирования режима локали

// --- ГЛАВНАЯ ФУНКЦИЯ ИНИЦИАЛИЗАЦИИ ---
BOOL PRIVATE Initialize(void)
{
    // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
    CreateFirstLightLog("Initialize: Начало инициализации...", 
                        "Initialize: Starting initialization...");
    remove("NewWarnings.txt"); // Удаляем старый лог ошибок (это можно будет убрать позже)
    if (!DetectVersion())
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: ОШИБКА! DetectVersion() не смогла определить версию morrowind.exe.", 
                            "Initialize: ERROR! DetectVersion() could not determine morrowind.exe version.");
        // --- ИНЪЕКЦИЯ: Билингвальный MessageBox ---
        MessageBox(NULL, 
                    CONSOLE_TEXT("Неизвестная morrowind.exe", "Unknown morrowind.exe"), 
                    CONSOLE_TEXT("Ошибка", "Error"), 
                    MB_OK | MB_ICONERROR);
        return FALSE;
    }
    // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
    CreateFirstLightLog("Initialize: Версия morrowind.exe успешно определена.", 
                        "Initialize: morrowind.exe version successfully determined.");
#ifdef AngelPROTECT
    if (!CD_Check()) return FALSE;
#else
    NoCDPatch();
#endif

    // --- ЗАПУСК СТАРЫХ СИСТЕМ ---
    if (!InitDialogEngine())
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: ОШИБКА! InitDialogEngine() не удалось запустить.", 
                            "Initialize: ERROR! InitDialogEngine() failed to start.");
        return FALSE;
    }
    // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
    CreateFirstLightLog("Initialize: InitDialogEngine() успешно запущен.", 
                        "Initialize: InitDialogEngine() successfully started.");
    
    // --- ЛОГИРОВАНИЕ РЕЖИМА ЛОКАЛИ ---
    if (g_EnableRussianLocalization)
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: Модуль 'EnableRussianLocalization' АКТИВИРОВАН. (Режим 1С)", 
                            "Initialize: Module 'EnableRussianLocalization' ACTIVATED. (1C Mode)");
    }
    else
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: Модуль 'EnableRussianLocalization' ОТКЛЮЧЕН. (Международный режим)", 
                            "Initialize: Module 'EnableRussianLocalization' DEACTIVATED. (International Mode)");
    }
    
    PrioritySet();
    FixLoadBsa();
    InitMWKeyboard();
    InitItemInfo();
    InitArmorFix();
    if (GetPrivateProfileInt("Rules", "FixLevelUpMessages", 0, ".\\Angel.ini") != 0)
        FixLevelUpMessages();

    // --- ЗАПУСК НОВЫХ СИСТЕМ (ПРАВИЛЬНЫЙ ПОРЯДОК) ---
    // 1. Активируем "Патологоанатома", если он включен
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineDiagnostic", 1, ".\\Angel.ini"))
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: Запуск CrashDumpSystem (Патологоанатом)...", 
                            "Initialize: Starting CrashDumpSystem (Pathologist)...");
        InitCrashDumpSystem();
    }

    // 2. Активируем "Монитор Здоровья", если он включен
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineNotCriticalWarnings", 1, ".\\Angel.ini"))
    {
        // --- МОДИФИКАЦИЯ: Вызов билингвальной функции ---
        CreateFirstLightLog("Initialize: Запуск InitNotCriticalWarnings (Монитор Здоровья)...", 
                            "Initialize: Starting InitNotCriticalWarnings (Health Monitor)...");
        InitNotCriticalWarnings();
    }

    // 3. Активируем нашу модульную консоль
    if (GetPrivateProfileInt("General", "EnableConsole", 1, ".\\Angel.ini") != 0)
    {
        CreateFirstLightLog("Initialize: Запуск InitConsole (Модульная Консоль)...", 
                            "Initialize: Starting InitConsole (Modular Console)...");
        InitConsole();
    }

    // 4. Включаем "Глубинный Сканер", если он активирован
    if (GetPrivateProfileInt("DeepScanner", "Enable", 1, ".\\Angel.ini") != 0)
    {
        CreateFirstLightLog("Initialize: Запуск InitCoreScanner (Глубинный Сканер)...", 
                            "Initialize: Starting InitCoreScanner (Deep Scanner)...");
        InitCoreScanner();
    }
    CreateFirstLightLog("Initialize: Все системы успешно инициализированы.", 
                        "Initialize: All systems successfully initialized.");
    return TRUE;
}

static BOOL PRIVATE Unload(void)
{
    // Отключаем модули в обратном порядке
    ShutdownCoreScanner();
    UnloadDialogEngine();
    return TRUE;
}

// --- МОДИФИКАЦИЯ: Сигнатура WarningPrn изменена ---
// Теперь он принимает билингвальные строки формата
void WarningPrn( const char *format_ru, const char *format_en, ... )
{
    // --- ИНЪЕКЦИЯ: Используем CONSOLE_TEXT ---
    const char* format = CONSOLE_TEXT(format_ru, format_en);

	FILE   *f = fopen( "NewWarnings.txt", "at" );
	va_list argptr;
    // Аргументы теперь начинаются ПОСЛЕ format_en
	va_start( argptr, format_en ); 
	vfprintf( f, format, argptr );
	va_end( argptr );
	fprintf( f, "\n" );
	fclose( f );
}

static void PrioritySet(  )
{
	DWORD   prior = NORMAL_PRIORITY_CLASS;
	switch ( GetPrivateProfileInt( "General", "ProcessPriority", 1, ".\\Angel.ini" ) )
	{
	case 1:
		prior = NORMAL_PRIORITY_CLASS;
		break;
	case 2:
		prior = HIGH_PRIORITY_CLASS;
		break;
	case 3:
		prior = REALTIME_PRIORITY_CLASS;
		break;
	default:
		prior = NORMAL_PRIORITY_CLASS;
		break;
	}
	SetPriorityClass( GetCurrentProcess(  ), prior );
}
/////////////////////////////////////////////////////////////////////////