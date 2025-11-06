// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ModConflictAnalyzer.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/IniReader.h"      // Подключаем нашего "Чтеца"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.h"      // Подключаем нашего "Парсера"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/ConflictReporter.h"   // Подключаем "Аналитика"
#include <vector>
#include <string>
#include <map>

// +++ ДОБАВЛЯЕМ: Флаги и состояние модуля +++
static volatile bool g_analyzerInitialized = false;
static volatile bool g_analysisInProgress = false;
static volatile bool g_analysisCompleted = false;
static HANDLE g_analysisThread = NULL;
static DWORD g_analysisThreadId = 0;

// --- ГЛАВНАЯ КАРТОТЕКА ОСТАЁТСЯ ЗДЕСЬ ---
// "ID Объекта" -> { "Мод1.esp", "Мод2.esp" }
std::map<std::string, std::vector<std::string>> g_conflictMap;

/////////////////////////////////////////////////////////////////////////////
// AnalysisThread
// --------------------------------------------------------------------------
// ФОНОВЫЙ ПОТОК для анализа - выполняется ПОСЛЕ загрузки игры
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI AnalysisThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(
        "Фоновый анализ конфликтов модов - ЗАПУЩЕН",
        "Background mod conflict analysis - STARTED"
    );
    g_analysisInProgress = true;
    
    // +++ ДОБАВЛЯЕМ: Задержка для полной инициализации игры +++
    Sleep(5000); // 5 секунд - даем игре полностью загрузиться
    
    try {
        // --- Шаг 1: Приказ "Чтецу" ---
        DEEP_SCAN_LOG(
            "1. Чтение Morrowind.ini...",
            "1. Reading Morrowind.ini..."
        );
        std::vector<std::string> modLoadOrder = ReadMorrowindIni();
        
        if (modLoadOrder.empty()) {
            DEEP_SCAN_LOG(
                "Список модов пуст. Анализ невозможен.",
                "Mod list is empty. Analysis impossible."
            );
            g_analysisInProgress = false;
            return 0;
        }
        
        DEEP_SCAN_LOG(
            "Загружен порядок модов: %u модов",
            "Loaded mod order: %u mods",
            modLoadOrder.size()
        );
        
        // --- Шаг 2: Приказ "Парсеру" для каждого мода ---
        DEEP_SCAN_LOG(
            "2. Анализ .esp файлов...",
            "2. Analyzing .esp files..."
        );
        
        // +++ ИСПРАВЛЯЕМ: Используем глобальную карту напрямую +++
        g_conflictMap.clear(); // Очищаем предыдущие результаты
        
        size_t processedMods = 0;
        size_t totalRecords = 0;
        
        for (const auto& modName : modLoadOrder) 
        {
            DEEP_SCAN_LOG(
                "   Анализ мода: %s",
                "   Analyzing mod: %s",
                modName.c_str()
            );
            
            std::vector<std::string> objectIds = ParseEspFile(modName);
            DEEP_SCAN_LOG(
                "   Найдено записей: %u",
                "   Records found: %u",
                objectIds.size()
            );
            
            for (const auto& objectId : objectIds)
            {
                // +++ ИСПРАВЛЯЕМ: Сохраняем в ГЛОБАЛЬНУЮ карту +++
                g_conflictMap[objectId].push_back(modName);
                totalRecords++;
            }
            
            processedMods++;
            
            // +++ ДОБАВЛЯЕМ: Периодическая пауза чтобы не нагружать систему +++
            if (processedMods % 10 == 0) {
                Sleep(100); // 100мс пауза каждые 10 модов
                DEEP_SCAN_LOG(
                    "   Прогресс: %u/%u модов обработано",
                    "   Progress: %u/%u mods processed",
                    processedMods, modLoadOrder.size()
                );
            }
        }
        
        DEEP_SCAN_LOG(
            "Анализ файлов завершен: %u модов, %u записей",
            "File analysis completed: %u mods, %u records",
            processedMods, totalRecords
        );
        
        // --- Шаг 3: Приказ "Аналитику" ---
        DEEP_SCAN_LOG(
            "3. Генерация отчета о конфликтах...",
            "3. Generating conflict report..."
        );
        
        // +++ ИСПРАВЛЯЕМ: Передаем ГЛОБАЛЬНУЮ карту в отчет +++
        GenerateConflictReport(g_conflictMap);
        
        g_analysisCompleted = true;
        
        // +++ ДОБАВЛЯЕМ: Финальная статистика +++
        size_t conflictCount = 0;
        for (const auto& entry : g_conflictMap) {
            if (entry.second.size() > 1) {
                conflictCount++;
            }
        }
        
        DEEP_SCAN_LOG(
            "Анализ конфликтов модов УСПЕШНО ЗАВЕРШЕН",
            "Mod conflict analysis SUCCESSFULLY COMPLETED"
        );
        DEEP_SCAN_LOG(
            "Статистика: %u конфликтующих объектов из %u всего",
            "Statistics: %u conflicting objects out of %u total",
            conflictCount, g_conflictMap.size()
        );
        
    } catch (const std::exception& e) {
        DEEP_SCAN_LOG(
            "ОШИБКА в потоке анализа: %s",
            "ERROR in analysis thread: %s",
            e.what()
        );
    } catch (...) {
        DEEP_SCAN_LOG(
            "НЕИЗВЕСТНАЯ ОШИБКА в потоке анализа!",
            "UNKNOWN ERROR in analysis thread!"
        );
    }
    
    g_analysisInProgress = false;
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// InitModConflictAnalyzer
// --------------------------------------------------------------------------
// "ДИРИЖЁР": координирует работу всех специалистов.
/////////////////////////////////////////////////////////////////////////////
void InitModConflictAnalyzer()
{
    DEEP_SCAN_LOG("================================================", "================================================");
    DEEP_SCAN_LOG(
        "ИНИЦИАЛИЗАЦИЯ АНАЛИЗАТОРА КОНФЛИКТОВ МОДОВ",
        "INITIALIZING MOD CONFLICT ANALYZER"
    );
    DEEP_SCAN_LOG("================================================", "================================================");
    
    // +++ ПРОВЕРКА: не инициализирован ли уже? +++
    if (g_analyzerInitialized) {
        DEEP_SCAN_LOG(
            "Анализатор уже инициализирован!",
            "Analyzer already initialized!"
        );
        return;
    }
    
    g_analyzerInitialized = true;
    
    // +++ ЗАПУСКАЕМ ФОНОВЫЙ ПОТОК вместо немедленного анализа +++
    g_analysisThread = CreateThread(
        NULL,                   // Безопасность по умолчанию
        0,                      // Размер стека по умолчанию  
        AnalysisThread,         // Функция потока
        NULL,                   // Параметры не нужны
        0,                      // Флаги создания
        &g_analysisThreadId     // ID потока
    );
    
    if (g_analysisThread == NULL) {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось создать поток анализа!",
            "ERROR: Failed to create analysis thread!"
        );
        g_analyzerInitialized = false;
        return;
    }
    
    DEEP_SCAN_LOG(
        "Фоновый поток анализа запущен (ID: %u)",
        "Background analysis thread started (ID: %u)",
        g_analysisThreadId
    );
    DEEP_SCAN_LOG(
        "Анализ начнется через 5 секунд после загрузки игры",
        "Analysis will start 5 seconds after game load"
    );
    DEEP_SCAN_LOG("================================================", "================================================");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownModConflictAnalyzer
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownModConflictAnalyzer()
{
    DEEP_SCAN_LOG("================================================", "================================================"); 
    DEEP_SCAN_LOG(
        "ОТКЛЮЧЕНИЕ АНАЛИЗАТОРА КОНФЛИКТОВ МОДОВ",
        "SHUTTING DOWN MOD CONFLICT ANALYZER"
    );
    DEEP_SCAN_LOG("================================================", "================================================");
    
    // +++ БЕЗОПАСНОЕ ЗАВЕРШЕНИЕ ПОТОКА +++
    if (g_analysisThread != NULL) {
        if (g_analysisInProgress) {
            DEEP_SCAN_LOG(
                "Ожидание завершения фонового анализа...",
                "Waiting for background analysis to complete..."
            );
            
            // Ждем максимум 3 секунды
            if (WaitForSingleObject(g_analysisThread, 3000) == WAIT_TIMEOUT) {
                DEEP_SCAN_LOG(
                    "Таймаут ожидания, принудительное завершение...",
                    "Timeout waiting, forcing termination..."
                );
                TerminateThread(g_analysisThread, 0);
            }
        }
        
        CloseHandle(g_analysisThread);
        g_analysisThread = NULL;
    }
    
    g_analyzerInitialized = false;
    g_analysisInProgress = false;
    g_analysisCompleted = false;
    
    // Очищаем карту конфликтов
    g_conflictMap.clear();
    
    DEEP_SCAN_LOG(
        "Анализатор конфликтов модов отключен",
        "Mod conflict analyzer disabled"
    );
    DEEP_SCAN_LOG("================================================", "================================================");
}

/////////////////////////////////////////////////////////////////////////////
// ДОПОЛНИТЕЛЬНЫЕ ФУНКЦИИ ДОСТУПА К РЕЗУЛЬТАТАМ
// --------------------------------------------------------------------------
// (Если другие модули захотят получить доступ к анализу)
/////////////////////////////////////////////////////////////////////////////

// +++ ДОБАВЛЯЕМ: Функция проверки статуса анализа +++
bool IsModConflictAnalysisCompleted()
{
    return g_analysisCompleted;
}

// +++ ДОБАВЛЯЕМ: Функция получения результатов +++
const std::map<std::string, std::vector<std::string>>& GetModConflictResults()
{
    return g_conflictMap;
}

// +++ ДОБАВЛЯЕМ: Функция проверки конфликтов для конкретного объекта +++
std::vector<std::string> GetModConflictsForObject(const std::string& objectId)
{
    auto it = g_conflictMap.find(objectId);
    if (it != g_conflictMap.end()) {
        return it->second;
    }
    return std::vector<std::string>();
}
/////////////////////////////////////////////////////////////////////////////