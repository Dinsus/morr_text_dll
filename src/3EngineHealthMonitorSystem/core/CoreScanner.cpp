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
void InitModConflictAnalyzer();
void ShutdownModConflictAnalyzer();
void InitEventStream();
void ShutdownEventStream();
void InitCorrelationEngine();
void ShutdownCorrelationEngine();
// Определяем нашу глобальную структуру конфигурации
ScannerConfig g_scannerConfig;
/////////////////////////////////////////////////////////////////////////////
// InitCoreScanner
// --------------------------------------------------------------------------
// ГЛАВНЫЙ МОЗГ: читает конфиг, инициализирует MinHook и запускает модули.
/////////////////////////////////////////////////////////////////////////////
void InitCoreScanner()
{
    DEEP_SCAN_LOG(
        "Инициализация Ядра Сканера...",
        "Initializing Scanner Core..."
    );
    
    // --- Шаг 1: Читаем конфигурацию из angel.ini ---
    // СНАЧАЛА читаем главный флаг enableScanner
    g_scannerConfig.enableScanner = GetPrivateProfileInt("DeepScanner", "enableScanner", 0, ".\\Angel.ini") != 0;
    
    // Если главный выключатель выключен - немедленно выходим
    if (!g_scannerConfig.enableScanner)
    {
        DEEP_SCAN_LOG(
            "Главный выключатель DeepScanner отключен в angel.ini. Инициализация прервана.",
            "DeepScanner master switch disabled in angel.ini. Initialization aborted."
        );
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
    g_scannerConfig.modConflictAnalyzer = GetPrivateProfileInt("DeepScanner", "ModConflictAnalyzer",  0, ".\\Angel.ini") != 0;
    g_scannerConfig.correlationEngine   = GetPrivateProfileInt("DeepScanner", "CorrelationEngine",  0, ".\\Angel.ini") != 0;
    
    DEEP_SCAN_LOG(
        "Конфигурация загружена: enableScanner=%d, FileSystemMonitor=%d, GraphicsMonitor=%d, MemoryMonitor=%d, ModelMonitor=%d, ScriptMonitor=%d, PhysicsMonitor=%d, AudioMonitor=%d, TextureMonitor=%d, ModConflictAnalyzer=%d, CorrelationEngine=%d",
        "Configuration loaded: enableScanner=%d, FileSystemMonitor=%d, GraphicsMonitor=%d, MemoryMonitor=%d, ModelMonitor=%d, ScriptMonitor=%d, PhysicsMonitor=%d, AudioMonitor=%d, TextureMonitor=%d, ModConflictAnalyzer=%d, CorrelationEngine=%d",
        g_scannerConfig.enableScanner, g_scannerConfig.fileSystemMonitor, g_scannerConfig.graphicsMonitor, g_scannerConfig.memoryMonitor, g_scannerConfig.modelMonitor, g_scannerConfig.scriptMonitor, g_scannerConfig.physicsMonitor, g_scannerConfig.audioMonitor, g_scannerConfig.textureMonitor, g_scannerConfig.modConflictAnalyzer, g_scannerConfig.correlationEngine
    );
        // --- Шаг 2: Инициализируем "Хранителя" EventStream ---
    InitEventStream(); // Теперь это вызывается только если Enable=1
    // --- Шаг 3: Инициализируем наш хирургический набор MinHook ---
    if (MH_Initialize() != MH_OK)
    {
        DEEP_SCAN_LOG(
            "КРИТИЧЕСКАЯ ОШИБКА: Не удалось инициализировать MinHook!",
            "CRITICAL ERROR: Failed to initialize MinHook!"
        );
        ShutdownEventStream(); // Важно: очищаем EventStream если MinHook не инициализировался
        return; // Прерываем всю дальнейшую инициализацию
    }
    DEEP_SCAN_LOG(
        "Библиотека MinHook успешно инициализирована.",
        "MinHook library successfully initialized."
    );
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
    if (g_scannerConfig.modConflictAnalyzer) 
    { 
        InitModConflictAnalyzer();
    }
    if (g_scannerConfig.correlationEngine)
    {
        InitCorrelationEngine();
    }
    DEEP_SCAN_LOG(
        "Ядро Сканера успешно инициализировано.",
        "Scanner Core successfully initialized."
    );
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownCoreScanner
// --------------------------------------------------------------------------
// Корректно останавливает все модули и MinHook.
/////////////////////////////////////////////////////////////////////////////
void ShutdownCoreScanner()
{
    DEEP_SCAN_LOG(
        "Начало процедуры отключения Ядра Сканера...",
        "Starting Scanner Core shutdown procedure..."
    );
    
    // Проверяем, был ли сканер вообще включен
    if (!g_scannerConfig.enableScanner)
    {
        DEEP_SCAN_LOG(
            "DeepScanner был отключен, очистка не требуется.",
            "DeepScanner was disabled, cleanup not required."
        );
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
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось корректно деинициализировать MinHook!",
            "ERROR: Failed to properly deinitialize MinHook!"
        );
    }
    else
    {
        DEEP_SCAN_LOG(
            "Библиотека MinHook успешно деинициализирована.",
            "MinHook library successfully deinitialized."
        );
    }
    ShutdownEventStream();
    DEEP_SCAN_LOG(
        "Отключение Ядра Сканера завершено.",
        "Scanner Core shutdown completed."
    );
}
/////////////////////////////////////////////////////////////////////////////