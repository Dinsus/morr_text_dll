// src/3EngineHealthMonitorSystem/Core/CoreScanner.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScanner.h"
#include "MinHook.h"            // Подключаем наш новый хирургический набор
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"        // "будим от сна" наш хранитель Сканера
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.h"  // "будим от сна" наш монитор файловой системы Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"      // "будим от сна" наш монитор памяти Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.h"    // "будим от сна" наш монитор графики Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h"       // "будим от сна" наш монитор моделей Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.h"      // "будим от сна" наш монитор скриптовой системы Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.h"     // "будим от сна" наш монитор физики Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.h"       // "будим от сна" наш монитор аудио Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h"     // "будим от сна" наш монитор текстур Морровинда
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ObjectCollisionMonitor.h" // "будим от сна" наш монитор коллизий предметов
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.h"        // "будим от сна" наш монитор загрузки клеток
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.h"   // MGE footprint (G.4 step 4)
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.h"        // монитор сохранений/загрузок (G.3)
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.h" // "будим от сна" нашего Патологоанатома
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h"// "будим от сна" наш архивариус по конфликтам
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.h"  // "будим от сна" наш "Пророк"
// --- Объявления функций инициализации для будущих модулей ---
void InitFileSystemMonitor();
void ShutdownFileSystemMonitor();
void InitMemoryMonitor();
void ShutdownMemoryMonitor();
void InitGraphicsMonitor();
void ShutdownGraphicsMonitor();
void InitModelMonitor();
void ShutdownModelMonitor();
void InitScriptMonitor();
void ShutdownScriptMonitor();
void InitPhysicsMonitor(); 
void ShutdownPhysicsMonitor();
void InitAudioMonitor();
void ShutdownAudioMonitor();
void InitTextureMonitor();
void ShutdownTextureMonitor();
void InitObjectCollisionMonitor();
void ShutdownObjectCollisionMonitor();
void InitCellLoadMonitor();
void ShutdownCellLoadMonitor();
void InitSaveLoadMonitor();
void ShutdownSaveLoadMonitor();
void InitMgeFootprintMonitor();
void ShutdownMgeFootprintMonitor();
void InitModConflictAnalyzer();
void ShutdownModConflictAnalyzer();
void InitEventStream();
void ShutdownEventStream();
void InitCorrelationEngine();
void ShutdownCorrelationEngine();
// Определяем нашу глобальную структуру конфигурации
ScannerConfig g_scannerConfig;
volatile bool g_minHookInitialized = false; // MinHook инициализируется только здесь (синглтон, Фаза 1.2)
/////////////////////////////////////////////////////////////////////////////
// InitCoreScanner
// --------------------------------------------------------------------------
// ГЛАВНЫЙ МОЗГ: читает конфиг, инициализирует MinHook и запускает модули.
/////////////////////////////////////////////////////////////////////////////
void InitCoreScanner()
{
    // Патологоанатом на дежурство ПЕРВЫМ: ловит необработанные исключения и
    // пишет дамп+отчёт ещё до чтения конфига (фаза HealthEngine3: вылеты
    // загрузки из главного меню 13:28/13:36 остались без дампов, т.к. фильтр
    // не был установлен — InitCrashDumpSystem никто не вызывал).
    InitCrashDumpSystem();

    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Ядра Сканера...", "Initializing Scanner Core..."));
    
    // --- Шаг 1: Читаем конфигурацию из angel.ini ---
    // Фаза 6.2: главный флаг читается под ДВУМЯ именами — новый "Enable" и старый "enableScanner" (совместимость с прежними angel.ini).
    g_scannerConfig.enableScanner = (GetPrivateProfileInt("DeepScanner", "Enable", 0, ".\\Angel.ini") != 0)
                                 || (GetPrivateProfileInt("DeepScanner", "enableScanner", 0, ".\\Angel.ini") != 0);
    
    // Если главный выключатель выключен - немедленно выходим
    if (!g_scannerConfig.enableScanner)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Главный выключатель DeepScanner отключен в angel.ini. Инициализация прервана.", "DeepScanner master switch is disabled in angel.ini. Initialization aborted."));
        return;
    }
    
    // Только если enableScanner=1, читаем остальные настройки
    g_scannerConfig.fileSystemMonitor   = GetPrivateProfileInt("DeepScanner", "FileSystemMonitor", 0, ".\\Angel.ini") != 0;
    g_scannerConfig.graphicsMonitor     = GetPrivateProfileInt("DeepScanner", "GraphicsMonitor",   0, ".\\Angel.ini") != 0;
    g_scannerConfig.memoryMonitor       = GetPrivateProfileInt("DeepScanner", "MemoryMonitor",     0, ".\\Angel.ini") != 0;
    g_scannerConfig.modelMonitor        = GetPrivateProfileInt("DeepScanner", "ModelMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.scriptMonitor       = GetPrivateProfileInt("DeepScanner", "ScriptMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.physicsMonitor      = GetPrivateProfileInt("DeepScanner", "PhysicsMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.audioMonitor        = GetPrivateProfileInt("DeepScanner", "AudioMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.textureMonitor      = GetPrivateProfileInt("DeepScanner", "TextureMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.objectCollisionMonitor = GetPrivateProfileInt("DeepScanner", "ObjectCollisionMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.cellLoadMonitor       = GetPrivateProfileInt("DeepScanner", "CellLoadMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.saveLoadMonitor       = GetPrivateProfileInt("DeepScanner", "SaveLoadMonitor",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.mgeFootprintMonitor   = GetPrivateProfileInt("DeepScanner", "MgeFootprintMonitor", 0, ".\\Angel.ini") != 0; // v1.1e: пассивный след MGE
    g_scannerConfig.modConflictAnalyzer = GetPrivateProfileInt("DeepScanner", "ModConflictAnalyzer",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.correlationEngine   = GetPrivateProfileInt("DeepScanner", "CorrelationEngine",  0, ".\\Angel.ini") != 0;

    // Фаза 6.2: EnableAll=1 включает ВСЕ модули разом (индивидуальные ключи игнорируются).
    if (GetPrivateProfileInt("DeepScanner", "EnableAll", 0, ".\\Angel.ini") != 0)
    {
        g_scannerConfig.fileSystemMonitor = g_scannerConfig.graphicsMonitor = g_scannerConfig.memoryMonitor = g_scannerConfig.modelMonitor =
        g_scannerConfig.scriptMonitor = g_scannerConfig.physicsMonitor = g_scannerConfig.audioMonitor = g_scannerConfig.textureMonitor =
        g_scannerConfig.objectCollisionMonitor = g_scannerConfig.cellLoadMonitor = g_scannerConfig.saveLoadMonitor = g_scannerConfig.modConflictAnalyzer = g_scannerConfig.correlationEngine = true;
        g_scannerConfig.mgeFootprintMonitor = true; // v1.1e: EnableAll включает и пассивный след MGE
    }
    
    // v1.1e: "Хранитель Летописи" просыпается ТОЛЬКО когда есть хотя бы один
    // активный модуль. При всех выключенных ключах папка text_DLL\eventstream
    // и eventstream_direct.log создаваться не должны.
    bool anyModuleActive =
        g_scannerConfig.fileSystemMonitor || g_scannerConfig.graphicsMonitor ||
        g_scannerConfig.memoryMonitor || g_scannerConfig.modelMonitor ||
        g_scannerConfig.scriptMonitor || g_scannerConfig.physicsMonitor ||
        g_scannerConfig.audioMonitor || g_scannerConfig.textureMonitor ||
        g_scannerConfig.objectCollisionMonitor || g_scannerConfig.cellLoadMonitor ||
        g_scannerConfig.saveLoadMonitor || g_scannerConfig.mgeFootprintMonitor ||
        g_scannerConfig.modConflictAnalyzer || g_scannerConfig.correlationEngine;
    
    DEEP_SCAN_LOG(TEXT_RUEN("Конфигурация загружена: enableScanner=%d, FileSystemMonitor=%d, GraphicsMonitor=%d, MemoryMonitor=%d, ModelMonitor=%d, ScriptMonitor=%d, PhysicsMonitor=%d, AudioMonitor=%d, TextureMonitor=%d, ObjectCollisionMonitor=%d, CellLoadMonitor=%d, SaveLoadMonitor=%d, MgeFootprintMonitor=%d, ModConflictAnalyzer=%d, CorrelationEngine=%d",
        "Configuration loaded: enableScanner=%d, FileSystemMonitor=%d, GraphicsMonitor=%d, MemoryMonitor=%d, ModelMonitor=%d, ScriptMonitor=%d, PhysicsMonitor=%d, AudioMonitor=%d, TextureMonitor=%d, ObjectCollisionMonitor=%d, CellLoadMonitor=%d, SaveLoadMonitor=%d, MgeFootprintMonitor=%d, ModConflictAnalyzer=%d, CorrelationEngine=%d"),
        g_scannerConfig.enableScanner, g_scannerConfig.fileSystemMonitor, g_scannerConfig.graphicsMonitor, g_scannerConfig.memoryMonitor, g_scannerConfig.modelMonitor, g_scannerConfig.scriptMonitor, g_scannerConfig.physicsMonitor, g_scannerConfig.audioMonitor, g_scannerConfig.textureMonitor, g_scannerConfig.objectCollisionMonitor, g_scannerConfig.cellLoadMonitor, g_scannerConfig.saveLoadMonitor, g_scannerConfig.mgeFootprintMonitor, g_scannerConfig.modConflictAnalyzer, g_scannerConfig.correlationEngine);
    // --- Шаг 2: Инициализируем "Хранителя" EventStream (только при активном модуле, v1.1e) ---
    if (anyModuleActive)
    {
        InitEventStream();
    }
    // --- Шаг 3: Инициализируем наш хирургический набор MinHook ---
    if (MH_Initialize() != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("КРИТИЧЕСКАЯ ОШИБКА: Не удалось инициализировать MinHook!", "CRITICAL ERROR: Failed to initialize MinHook!"));
        ShutdownEventStream(); // Важно: очищаем EventStream если MinHook не инициализировался
        return; // Прерываем всю дальнейшую инициализацию
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Библиотека MinHook успешно инициализирована.", "MinHook library initialized successfully."));
    g_minHookInitialized = true; // Единственная точка инициализации MinHook (Фаза 1.2)
    // --- Шаг 4: Запускаем дочерние модули в соответствии с конфигурацией ---
    if (g_scannerConfig.fileSystemMonitor)
    {
        InitFileSystemMonitor();
    }
    if (g_scannerConfig.graphicsMonitor) 
    { 
        InitGraphicsMonitor(); 
    }
    if (g_scannerConfig.memoryMonitor) 
    { 
        InitMemoryMonitor(); 
    }
    if (g_scannerConfig.modelMonitor) 
    { 
        InitModelMonitor();
    }
    if (g_scannerConfig.scriptMonitor) 
    { 
        InitScriptMonitor();
    }
    if (g_scannerConfig.physicsMonitor) 
    { 
        InitPhysicsMonitor();
    }
    if (g_scannerConfig.audioMonitor) 
    { 
        InitAudioMonitor();
    }
    if (g_scannerConfig.textureMonitor) 
    { 
        InitTextureMonitor();
    }
    if (g_scannerConfig.objectCollisionMonitor) 
    { 
        InitObjectCollisionMonitor();
    }
    if (g_scannerConfig.cellLoadMonitor) 
    { 
        InitCellLoadMonitor();
    }
    // G.7: вызывается ВСЕГДА — InitSaveLoadMonitor сам решает по трём независимым
    // ключам (SaveLoadMonitor / HeapHygiene / SaveInspector). Раньше при
    // SaveLoadMonitor=0 умирали и HeapHygiene, и SaveInspector.
    InitSaveLoadMonitor();
    if (g_scannerConfig.mgeFootprintMonitor)  // v1.1e: только по ключу, default 0
    {
        InitMgeFootprintMonitor();  // passive MGE footprint (no hooks)
    }
    if (g_scannerConfig.modConflictAnalyzer) 
    { 
        InitModConflictAnalyzer();
    }
    if (g_scannerConfig.correlationEngine)
    {
        InitCorrelationEngine();
    }
    // --- ЛОВУШКА ТИХОГО ВЫХОДА (HealthEngine3 G.3) ---
    // Ставится САМОЙ ПОСЛЕДНЕЙ, после MinHook и всех мониторов: ранний
    // MH_Initialize из CrashDumpSystem давал повторный init в CoreScanner с
    // ошибкой, а MH_Uninitialize в Shutdown убивал trampoline-буферы уже
    // стоящих хуков — краш на старте (дамп 14:10:42).
    InstallSilentExitTrap();
    DEEP_SCAN_LOG(TEXT_RUEN("Ядро Сканера успешно инициализировано.", "Scanner Core initialized successfully."));
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownCoreScanner
// --------------------------------------------------------------------------
// Корректно останавливает все модули и MinHook.
/////////////////////////////////////////////////////////////////////////////
void ShutdownCoreScanner()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Начало процедуры отключения Ядра Сканера...", "Starting Scanner Core shutdown..."));
    
    // Проверяем, был ли сканер вообще включен
    if (!g_scannerConfig.enableScanner)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("DeepScanner был отключен, очистка не требуется.", "DeepScanner was disabled, no cleanup required."));
        return;
    }
    // --- Шаг 1: Отключаем дочерние модули ---
    if (g_scannerConfig.fileSystemMonitor)
    {
        ShutdownFileSystemMonitor();
    }
    if (g_scannerConfig.graphicsMonitor) 
    { 
        ShutdownGraphicsMonitor(); 
    }
    if (g_scannerConfig.memoryMonitor) 
    { 
        ShutdownMemoryMonitor(); 
    }
    if (g_scannerConfig.modelMonitor)
    {
        ShutdownModelMonitor();
    }
    if (g_scannerConfig.scriptMonitor)
    {
        ShutdownScriptMonitor();
    }
    if (g_scannerConfig.physicsMonitor)
    {
        ShutdownPhysicsMonitor();
    }
    if (g_scannerConfig.audioMonitor)
    {
        ShutdownAudioMonitor();
    }
    if (g_scannerConfig.textureMonitor)
    {
        ShutdownTextureMonitor();
    }
    if (g_scannerConfig.objectCollisionMonitor)
    {
        ShutdownObjectCollisionMonitor();
    }
    if (g_scannerConfig.cellLoadMonitor)
    {
        ShutdownCellLoadMonitor();
    }
    // G.7: зеркально инициализации — вызывается всегда, внутри свой гард.
    ShutdownSaveLoadMonitor();
    if (g_scannerConfig.mgeFootprintMonitor)  // v1.1e: зеркально ключу инициализации
    {
        ShutdownMgeFootprintMonitor();
    }
    if (g_scannerConfig.modConflictAnalyzer)
    {
        ShutdownModConflictAnalyzer();
    }
    if (g_scannerConfig.correlationEngine)
    {
        ShutdownCorrelationEngine();
    }
    // --- Шаг 2: Деинициализируем MinHook ---
    // Это снимет все наши хуки и вернёт движок в исходное состояние.
    if (MH_Uninitialize() != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось корректно деинициализировать MinHook!", "ERROR: Failed to deinitialize MinHook properly!"));
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Библиотека MinHook успешно деинициализирована.", "MinHook library deinitialized successfully."));
    }
    g_minHookInitialized = false;
    ShutdownEventStream();
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Ядра Сканера завершено.", "Scanner Core shutdown complete."));
}
/////////////////////////////////////////////////////////////////////////////
