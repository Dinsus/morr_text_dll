// include/Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h
#pragma once
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// --- ЦЕНТРАЛЬНЫЙ МАКРОС ЛОГИРОВАНИЯ ДЛЯ СКАНЕРА ---
// Мы создаём специальный макрос для нашего Сканера.
// Он использует наш уже существующий Angel Logger, но даёт нам возможность
// в будущем настроить логирование Сканера отдельно от остальной DLL.
/////////////////////////////////////////////////////////////////////////////
#define DEEP_SCAN_LOG(...) LogAngel(__func__, __FILE__, __LINE__, __VA_ARGS__)
void PRIVATE LogAngel(const char* functionName, const char* sourceFile, int line, const char* format, ...);

// --- КОНСТАНТЫ И ФЛАГИ ---
// Здесь мы будем хранить флаги для включения/выключения модулей Сканера,
// которые он будет читать из angel.ini
struct ScannerConfig {
    bool enableScanner;          // Главный выключатель всего DeepScanner
    bool fileSystemMonitor;
    bool graphicsMonitor;
    bool memoryMonitor;
    bool modelMonitor;
    bool scriptMonitor;
    bool physicsMonitor;
    bool audioMonitor;
    bool textureMonitor;
    bool objectCollisionMonitor;    // Монитор коллизий предметов (координаты, сетка, ошибки)
    bool cellLoadMonitor;           // Монитор загрузки клеток (имя, тип, время, размер, невыгруженные)
    bool saveLoadMonitor;           // Монитор сохранений/загрузок (имя, тип, время, размер, отметки Load)
    bool mgeFootprintMonitor;       // v1.1e: пассивный след MGE (без хуков; ключ MgeFootprintMonitor)
    bool modConflictAnalyzer;
    bool correlationEngine;
    
    // ... здесь будут флаги для будущих модулей
};

extern ScannerConfig g_scannerConfig; // Объявляем глобальную структуру конфигурации

// Флаг «MinHook инициализирован Ядром Сканера» (синглтон, Фаза 1.2).
// Модули только ПРОВЕРЯЮТ его и не вызывают MH_Initialize повторно.
extern volatile bool g_minHookInitialized;
/////////////////////////////////////////////////////////////////////////////