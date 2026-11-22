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
#include "Headers_2HelperFunctions/AngelLogger.h" // Фаза 1.1: FlushAngelLogs при выгрузке
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.h" // Фаза 1.3: CrashNow-харнесс (ANGEL_TEST_BUILD)
#include "Headers_4SaveCleaner/SaveCleaner.h" // HealthEngine4: пост-обработка сейвов

HMODULE g_hModule = NULL; // Память для хранения хэндла нашей DLL
BOOL PRIVATE Initialize(void);
BOOL PRIVATE Unload( void );

// Функция для создания "лога первого вздоха"
static void CreateFirstLightLog(const char* message)
{
    // Этот лог создаётся самым первым, до всего остального.
    // Он не использует наш AngelLogger, чтобы быть абсолютно независимым.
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
        
        // --- ЭТАП 0: "ЛОГ ПЕРВОГО ВЗДОХА" ---
        remove("00_text_dll_first_light.log"); // Очищаем старый лог при запуске
        CreateFirstLightLog("DLL_PROCESS_ATTACH: text.dll успешно загружена в процесс Morrowind.exe.");
        g_hModule = (HMODULE)hModule; // Запоминаем себя
        DisableThreadLibraryCalls(g_hModule); // Оптимизация

        // --- ЭТАП 1: ЗАПУСК ВСЕХ СИСТЕМ ---
        if (!Initialize())
        {
            CreateFirstLightLog("ОШИБКА: Initialize() вернула FALSE. Показываю отложенное сообщение и завершаю процесс.");
            if (!HasFatalError())
                ReportFatalError("text.dll: инициализация завершилась ошибкой без подробностей.\nПроверьте 00_text_dll_first_light.log и Angel.ini.");
            // Окно показывается отдельным потоком: под loader lock нельзя.
            ShowFatalErrorDeferred();
        }
        break;

    case DLL_PROCESS_DETACH:
        CreateFirstLightLog("DLL_PROCESS_DETACH: Morrowind.exe выгружает text.dll. Начинаем процедуру отключения.");
        Unload();
        CreateFirstLightLog("DLL_PROCESS_DETACH: Процедура отключения завершена.");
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
    CreateFirstLightLog("Initialize: Начало инициализации...");
#ifdef ANGEL_TEST_BUILD
    // Тестовый стенд (только для tools-верификатора ординалов):
    // хост-процессом является test.exe, а не Morrowind.exe, поэтому
    // проверки версии exe пропускаются. Режим принудительно M.
    CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - версия exe не проверяется (режим M).");
    mw_version = MW_MORROWIND;
    if (!InitVanillaData())
    {
        CreateFirstLightLog("Initialize: ОШИБКА! InitVanillaData() не удалось загрузить ванильные словари.");
        return FALSE;
    }
    CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - ванильные словари загружены.");
    // Фаза 5.4: стенд не содержит движка. После словарей принудительно ставим
    // неизвестную версию exe, чтобы движковые мониторы (Model/Script/Physics/
    // Texture) вернули rva=0 и НЕ верифицировали память маленького хоста.
    mw_version = MW_UNKNOWN;
    CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - mw_version=MW_UNKNOWN: движковые exe-хуки отключены.");
    if (GetPrivateProfileIntA("Test", "CrashNow", 0, ".\\Angel.ini") != 0)
    {
        // Фаза 1.3: харнесс искусственного краша. Устанавливаем фильтр и падаем,
        // чтобы проверить отчёт log_session_crash_*.txt и аварийный дамп.
        // Крашить ВНУТРИ DllMain нельзя: SEH загрузчика проглотит исключение и
        // LoadLibrary вернёт NULL без вызова нашего фильтра. Поэтому здесь мы
        // только ставим фильтр, а падает хост (he_crash_host) ПОСЛЕ LoadLibrary.
        CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - [Test] CrashNow=1: фильтр установлен, хост упадёт после LoadLibrary.");
        InitCrashDumpSystem();
    }
    if (GetPrivateProfileIntA("Test", "ScannerRun", 0, ".\\Angel.ini") != 0)
    {
        // Фаза 2.2: стенд проверки сканера БЕЗ Morrowind.exe. Хост (he_load_host)
        // грузит DLL, ждёт и выгружает: InitCoreScanner -> модули -> итоги в Shutdown.
        // Боевые exe-хуки не ставятся (ANGEL_TEST_BUILD).
        CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - [Test] ScannerRun=1: запускаю InitCoreScanner.");
        InitCoreScanner();
    }
    if (GetPrivateProfileIntA("Test", "TestNcw", 0, ".\\Angel.ini") != 0)
    {
        // Фаза 5.3: стенд проверки пути записи некритичных предупреждений
        // (AngelLogRaw -> очередь логгера -> файл при выгрузке) и события
        // EventStream (sourceModule=NotCriticalWarnings). Используется с
        // ScannerRun=1: InitCoreScanner уже поднял EventStream.
        CreateFirstLightLog("Initialize: ANGEL_TEST_BUILD - [Test] TestNcw=1: эмулирую некритичные предупреждения.");
        const char* testPath = "test_ncw_53.txt";
        AngelLogRaw(testPath, "[TEST] [Источник: Игровая консоль] Первое тестовое предупреждение 5.3");
        AngelLogRaw(testPath, "[TEST] [Источник: Игровая консоль] Второе тестовое предупреждение 5.3");
        AngelLogRaw(testPath, "[TEST] [Источник: Всплывающее сообщение] Третье тестовое предупреждение 5.3");
        if (g_eventStreamInitialized)
        {
            LogEvent ev;
            ev.timestamp = static_cast<double>(GetTickCount64()) / 1000.0;
            ev.threadId = GetCurrentThreadId();
            ev.line = 0;
            _snprintf_s(ev.sourceModule, sizeof(ev.sourceModule), _TRUNCATE, "%s", "NotCriticalWarnings");
            _snprintf_s(ev.functionName, sizeof(ev.functionName), _TRUNCATE, "%s", "TestNcw");
            _snprintf_s(ev.message, sizeof(ev.message), _TRUNCATE, "%s", "Тестовое событие 5.3");
            AddEventToStream(ev);
        }
        FlushAngelLogs(false);
    }
    return TRUE;
#endif
    remove("NewWarnings.txt"); // Удаляем старый лог ошибок (это можно будет убрать позже)
    if (!DetectVersion())
    {
        CreateFirstLightLog("Initialize: ОШИБКА! DetectVersion() не смогла определить версию morrowind.exe.");
        if (!HasFatalError())
            ReportFatalError("Не удалось определить версию Morrowind.exe.\nЗадайте [General] Version в Angel.ini: M, MT, MB или MTB.");
        return FALSE;
    }
    CreateFirstLightLog("Initialize: Версия morrowind.exe успешно определена.");
#ifdef AngelPROTECT
    if (!CD_Check()) return FALSE;
#else
    NoCDPatch();
#endif

    // --- ЗАПУСК СТАРЫХ СИСТЕМ ---
    if (mw_version == MW_MORROWIND)
    {
        // Режим M (ванильный Morrowind 1.2.0722): exe сам вызывает наши
        // ординалы 1-5, хуки перевода не нужны. Грузим ванильные словари.
        CreateFirstLightLog("Initialize: Режим M (ванильный 1.2.0722) - хуки перевода пропущены.");
        if (!InitVanillaData())
        {
            CreateFirstLightLog("Initialize: ОШИБКА! InitVanillaData() не удалось загрузить ванильные словари.");
            return FALSE;
        }
        CreateFirstLightLog("Initialize: ванильные словари topdata.bin/celldata.bin загружены.");
        // Фаза B (HealthEngine2 B.3): LAlt-переключатель раскладки работает и в
        // режиме M — хуки EnterChar/GetKeyData (адреса 1.2.0722 подтверждены IDA,
        // docs/health-engine2/01-feature-map.md §7; EMS-аналога нет, пропускается).
        // В M InitDialogEngine не вызывается, поэтому флаг локализации (его
        // читает InitMWKeyboard) выставляем сами из angel.ini.
        g_EnableRussianLocalization = GetPrivateProfileInt("General", "EnableRussianLocalization", 0, ".\\angel.ini");
        InitMWKeyboard();

	// Фаза E (HealthEngine2 E.1): unarmored-фикс M (VerifyBytes 0F 84 6B 02 00 00 по 0x54157D)
	InitArmorFix();
	// Фаза E (HealthEngine2 E.1): levelup-фикс M (включается ini [Rules] FixLevelUpMessages=1)
	if (GetPrivateProfileInt("Rules", "FixLevelUpMessages", 0, ".\\Angel.ini") != 0)
		FixLevelUpMessages();
    }
    else
    {
        if (!InitDialogEngine())
        {
            CreateFirstLightLog("Initialize: ОШИБКА! InitDialogEngine() не удалось запустить.");
            return FALSE;
        }
        CreateFirstLightLog("Initialize: InitDialogEngine() успешно запущен.");
        // --- ЛОГИРОВАНИЕ РЕЖИМА ЛОКАЛИ ---
        if (g_EnableRussianLocalization)
        {
            CreateFirstLightLog("Initialize: Модуль 'EnableRussianLocalization' АКТИВИРОВАН. (Режим 1С)");
        }
        else
        {
            CreateFirstLightLog("Initialize: Модуль 'EnableRussianLocalization' ОТКЛЮЧЕН. (Международный режим)");
        }

        FixLoadBsa();
        InitMWKeyboard();
        InitItemInfo();
        InitArmorFix();
        if (GetPrivateProfileInt("Rules", "FixLevelUpMessages", 0, ".\\Angel.ini") != 0)
            FixLevelUpMessages();
    }

    PrioritySet();

    // --- ЗАПУСК НОВЫХ СИСТЕМ (ПРАВИЛЬНЫЙ ПОРЯДОК) ---
    // 1. Активируем "Патологоанатома", если он включен
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineDiagnostic", 1, ".\\Angel.ini"))
    {
        CreateFirstLightLog("Initialize: Запуск CrashDumpSystem (Патологоанатом)...");
        InitCrashDumpSystem();
    }

    // 2. Активируем "Монитор Здоровья", если он включен
    if (GetPrivateProfileInt("Morrowind Engine Diagnostic System", "MorrowindEngineNotCriticalWarnings", 1, ".\\Angel.ini"))
    {
        CreateFirstLightLog("Initialize: Запуск InitNotCriticalWarnings (Монитор Здоровья)...");
        InitNotCriticalWarnings();
    }

    // 3. Консоль ставит хуки на адреса Morrowind.exe. Адреса консоли 1.2.0722
    // найдены в HealthEngine2 A.2 (hook 0x4F3F10, norm 0x4F3F16, err 0x4F402E,
    // printf 0x40F940, gamedatap 0x7B679C) — консоль включаем во ВСЕХ версиях.
    // InitConsole для M сам проверяет байты VerifyBytes и мягко отступает.
    if (GetPrivateProfileInt("General", "EnableConsole", 1, ".\\Angel.ini") != 0)
    {
        CreateFirstLightLog("Initialize: Запуск InitConsole (Модульная Консоль)...");
        InitConsole();
    }

    // 4. Глубинный Сканер (Фаза 1.4): его хуки — Win-API (CreateFileA, HeapAlloc,
    // Direct3DCreate8, DirectSoundCreate8) и файловый анализ, они НЕ зависят от
    // адресов Morrowind.exe, поэтому сканер работает и в режиме M.
    if ((GetPrivateProfileInt("DeepScanner", "Enable", 0, ".\\Angel.ini") != 0) || (GetPrivateProfileInt("DeepScanner", "enableScanner", 0, ".\\Angel.ini") != 0))
    {
        CreateFirstLightLog("Initialize: Запуск InitCoreScanner (Глубинный Сканер)...");
        InitCoreScanner();
    }
    // 5. SaveCleaner (HealthEngine4): пост-обработка сейвов сразу после записи.
    // Гейт [SaveCleaner] Enabled=0 по умолчанию. Работает во ВСЕХ версиях.
    if (GetPrivateProfileInt("SaveCleaner", "Enabled", 0, ".\\Angel.ini") != 0)
    {
        CreateFirstLightLog("Initialize: Запуск InitSaveCleaner (SaveCleaner)...");
        InitSaveCleaner();
    }
    CreateFirstLightLog("Initialize: Все системы успешно инициализированы.");
    return TRUE;
}

static BOOL PRIVATE Unload(void)
{
    if (mw_version == MW_MORROWIND)
    {
        // Режим M: освобождаем ванильные словари. Сканер (Фаза 1.4) теперь может
        // быть включён и в M, поэтому гасим его тоже; ShutdownCoreScanner сам
        // проверяет enableScanner и при выключенном сканере просто выходит.
        FreeVanillaData();
        ShutdownSaveCleaner();
        ShutdownCoreScanner();
        // Выписываем накопленные строки лога перед выходом (Фаза 1.1).
        FlushAngelLogs(false);
        return TRUE;
    }
    // Отключаем модули в обратном порядке
    ShutdownSaveCleaner();
    ShutdownCoreScanner();
    UnloadDialogEngine();
    // Выписываем накопленные строки лога перед выходом (Фаза 1.1).
    FlushAngelLogs(false);
    return TRUE;
}

void WarningPrn( char *error, ... )
{
	if ( !error ) return;
	FILE   *f = fopen( "NewWarnings.txt", "at" );
	if ( !f ) return;
	va_list argptr;
	va_start( argptr, error );
	vfprintf( f, error, argptr );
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
