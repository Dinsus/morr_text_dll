// include/stdafx.h : Файл включения для стандартных системных файлов включения 
// или специфичных для проекта файлов включения, которые используются часто, но изменяются редко.
#pragma once

//========================================================================================
// --- 1. СИСТЕМНЫЕ И БАЗОВЫЕ ЗАГОЛОВКИ ---
//========================================================================================

#define WIN32_LEAN_AND_MEAN		// Исключаем редко используемые компоненты из заголовков Windows
#define DIRECTINPUT_VERSION 0x0800	// Определяем версию DirectInput

// Заголовочные файлы Windows:
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdio.h>

//========================================================================================
// --- 2. ФУНДАМЕНТАЛЬНЫЕ ЗАГОЛОВКИ ПРОЕКТА (Ядро text.dll) ---
//========================================================================================
#include "define.h"         // Наши макросы EXPORT/PRIVATE
#include "mw_layout.h"      // "Анатомический атлас" Morrowind.exe
#include "resource.h"       // ресурсы для компиляции
#include "Version.h"        // Версия text.dll

//========================================================================================
// --- 3. ИНТЕРФЕЙСЫ ОСНОВНЫХ МОДУЛЕЙ ---
//========================================================================================

// --- 3.1. Система Диалогов (Dialog System) ---
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"
#include "Headers_0DialogSystem/VanillaDataLoader.h"
#include "Headers_0DialogSystem/VanillaExports.h"

// --- 3.2. Модульная Консоль (Console Engine) ---
#include "Headers_1ConsoleEngine/ConsoleEngine.h"
#include "Headers_1ConsoleEngine/ConsoleCommands.h"

// --- 3.3. Универсальная диагностика движка и работа с памятью (Helper Functions) ---
#include "Headers_2HelperFunctions/AngelLocalization.h"   // Билингвальный стандарт RU/EN (UNIVERSAL_BilingualPlan.md)
#include "Headers_2HelperFunctions/AngelLogger.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include "Headers_2HelperFunctions/CodeVerifier.h"
#include "Headers_2HelperFunctions/FatalErrorReporter.h"
#include "Headers_2HelperFunctions/MorrowindEngineDiagnostic.h"
#include "Headers_2HelperFunctions/MorrowindEngineNotCriticalWarnings.h"

// --- 3.4. Система Диагностики и Мониторинга (Engine Health Monitor System) ---
// --- 3.4.1 Ядро ---
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScanner.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
// --- 3.4.2 Модули диагностики ---
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/IniReader.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/StackTracer.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.h"
// --- 3.4.3 Модули органов ----
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h"

// --- Функции-инициализаторы оригинальных патчей ---
void NoCDPatch();
void FixLoadBsa();
BOOL InitDialogEngine( void );
void InitMWKeyboard();
void InitItemInfo();
void InitConsole();
void InitArmorFix();
void FixLevelUpMessages(void);

// --- Вспомогательные глобальные функции и переменные ---
void WarningPrn(char*error,...);
void Con_Printf( char *format, ... );
extern BOOL inmenu;

// --- Функции-инициализаторы новых систем ---
void InitCrashDumpSystem();     // <-- Диагностика движка после вылета
void InitNotCriticalWarnings(); // <-- Мониторинг здоровья движка (не критические ошибки)
void InitCoreScanner();         // <-- Включение систем ангела-хранителя движка
void ShutdownCoreScanner();     // <-- Отключение систем ангела-хранителя движка


// TODO: укажите дополнительные заголовки здесь, которые требуются вашей программе
/////////////////////////////////////////////////////////////////////////////////////////