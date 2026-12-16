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
#include <algorithm>

// +++ ДОБАВЛЯЕМ: Флаги и состояние модуля +++
static volatile bool g_analyzerInitialized = false;
static volatile bool g_analysisInProgress = false;
static volatile bool g_analysisCompleted = false;
static HANDLE g_analysisThread = NULL;
static DWORD g_analysisThreadId = 0;
static volatile LONG g_analysisStop = 0;   // G.10.14: кооперативная остановка потока

// --- ГЛАВНАЯ КАРТОТЕКА ОСТАЁТСЯ ЗДЕСЬ ---
// "ID Объекта" -> { "Мод1.esp", "Мод2.esp" }
std::map<std::string, std::vector<std::string>> g_conflictMap;

// --- Фаза 3.3: порядок загрузки модов (публикуется для CorrelationEngine) ---
static std::vector<std::string> g_activeMods;
static CRITICAL_SECTION g_modsLock;
static volatile bool g_modsLockInited = false;

/////////////////////////////////////////////////////////////////////////////
// AnalysisThread
// --------------------------------------------------------------------------
// ФОНОВЫЙ ПОТОК для анализа - выполняется ПОСЛЕ загрузки игры
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI AnalysisThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(TEXT_RUEN("?? Фоновый анализ конфликтов модов - ЗАПУЩЕН", "?? Background mod conflict analysis - STARTED"));
    g_analysisInProgress = true;
    
    // +++ ДОБАВЛЯЕМ: Задержка для полной инициализации игры +++
    // G.10.14: ждём 5 секунд шагами, чтобы остановиться при выключении.
    for (int waitTick = 0; waitTick < 50; ++waitTick)
    {
        if (g_analysisStop) {
            g_analysisInProgress = false;
            return 0;
        }
        Sleep(100);
    }

    try {
        // --- Шаг 1: Приказ "Чтецу" ---
        DEEP_SCAN_LOG(TEXT_RUEN("1. Чтение Morrowind.ini...", "1. Reading Morrowind.ini..."));
        std::vector<std::string> modLoadOrder = ReadMorrowindIni();
        
        if (modLoadOrder.empty()) {
            DEEP_SCAN_LOG(TEXT_RUEN("? Список модов пуст. Анализ конфликтов невозможен.", "? Mod list is empty. Conflict analysis impossible."));
            // Фаза 3.4: отчёт всё равно генерируем (сводка из летописи).
            GenerateConflictReport(g_conflictMap);
            g_analysisInProgress = false;
            return 0;
        }
        
        DEEP_SCAN_LOG(TEXT_RUEN("? Загружен порядок модов: %u модов", "? Mod load order loaded: %u mods"), modLoadOrder.size());

        // --- Фаза 3.3: публикуем порядок загрузки для CorrelationEngine ---
        if (g_modsLockInited) {
            EnterCriticalSection(&g_modsLock);
            g_activeMods = modLoadOrder;
            LeaveCriticalSection(&g_modsLock);
        }
        
        // --- Шаг 2: Приказ "Парсеру" для каждого мода ---
        DEEP_SCAN_LOG(TEXT_RUEN("2. Анализ .esp файлов...", "2. Analyzing .esp files..."));
        
        // +++ ИСПРАВЛЯЕМ: Используем глобальную карту напрямую +++
        g_conflictMap.clear(); // Очищаем предыдущие результаты
        
        size_t processedMods = 0;
        size_t totalRecords = 0;
        
        for (const auto& modName : modLoadOrder) 
        {
            if (g_analysisStop) {
                DEEP_SCAN_LOG(TEXT_RUEN("? Анализ конфликтов прерван при выключении (обработано %u модов).", "? Mod conflict analysis interrupted at shutdown (%u mods processed)."), processedMods);
                g_analysisInProgress = false;
                return 0;
            }
            DEEP_SCAN_LOG(TEXT_RUEN("   Анализ мода: %s", "   Analyzing mod: %s"), modName.c_str());
            
            std::vector<std::string> objectIds = ParseEspFile(modName);
            DEEP_SCAN_LOG(TEXT_RUEN("   Найдено записей: %u", "   Records found: %u"), objectIds.size());
            
            for (const auto& objectId : objectIds)
            {
                // +++ ИСПРАВЛЯЕМ: Сохраняем в ГЛОБАЛЬНУЮ карту +++
                // Фаза 3.5: дедуп по моду - один объект в одном моде
                // может встретиться несколько раз (уровневые NPC,
                // внешние+внутренние CELL с одним именем) - это НЕ конфликт.
                std::vector<std::string>& mods = g_conflictMap[objectId];
                if (std::find(mods.begin(), mods.end(), modName) == mods.end()) {
                    mods.push_back(modName);
                    totalRecords++;
                }
            }
            
            processedMods++;
            
            // +++ ДОБАВЛЯЕМ: Периодическая пауза чтобы не нагружать систему +++
            if (processedMods % 10 == 0) {
                Sleep(100); // 100мс пауза каждые 10 модов
                DEEP_SCAN_LOG(TEXT_RUEN("   Прогресс: %u/%u модов обработано", "   Progress: %u/%u mods processed"), processedMods, modLoadOrder.size());
            }
        }
        
        DEEP_SCAN_LOG(TEXT_RUEN("? Анализ файлов завершен: %u модов, %u записей", "? File analysis complete: %u mods, %u records"), processedMods, totalRecords);
        
        // --- Шаг 3: Приказ "Аналитику" ---
        DEEP_SCAN_LOG(TEXT_RUEN("3. Генерация отчета о конфликтах...", "3. Generating conflict report..."));
        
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
        
        DEEP_SCAN_LOG(TEXT_RUEN("? Анализ конфликтов модов УСПЕШНО ЗАВЕРШЕН", "? Mod conflict analysis COMPLETED SUCCESSFULLY"));
        DEEP_SCAN_LOG(TEXT_RUEN("?? Статистика: %u конфликтующих объектов из %u всего", "?? Statistics: %u conflicting objects out of %u total"), conflictCount, g_conflictMap.size());
        
    } catch (const std::exception& e) {
        DEEP_SCAN_LOG(TEXT_RUEN("? ОШИБКА в потоке анализа: %s", "? ERROR in analysis thread: %s"), e.what());
    } catch (...) {
        DEEP_SCAN_LOG(TEXT_RUEN("? НЕИЗВЕСТНАЯ ОШИБКА в потоке анализа!", "? UNKNOWN ERROR in analysis thread!"));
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
    DEEP_SCAN_LOG("================================================");
    DEEP_SCAN_LOG(TEXT_RUEN("?? ИНИЦИАЛИЗАЦИЯ АНАЛИЗАТОРА КОНФЛИКТОВ МОДОВ", "?? MOD CONFLICT ANALYZER INITIALIZATION"));
    DEEP_SCAN_LOG("================================================");
    
    // +++ ПРОВЕРКА: не инициализирован ли уже? +++
    if (g_analyzerInitialized) {
        DEEP_SCAN_LOG(TEXT_RUEN("?? Анализатор уже инициализирован!", "?? Analyzer is already initialized!"));
        return;
    }
    
    g_analyzerInitialized = true;

    // --- Фаза 3.3: инициализация секции порядка загрузки модов ---
    if (!g_modsLockInited) {
        InitializeCriticalSection(&g_modsLock);
        g_modsLockInited = true;
    }
    
    // +++ ЗАПУСКАЕМ ФОНОВЫЙ ПОТОК вместо немедленного анализа +++
    InterlockedExchange(&g_analysisStop, 0);
    g_analysisThread = CreateThread(
        NULL,                   // Безопасность по умолчанию
        0,                      // Размер стека по умолчанию  
        AnalysisThread,         // Функция потока
        NULL,                   // Параметры не нужны
        0,                      // Флаги создания
        &g_analysisThreadId     // ID потока
    );
    
    if (g_analysisThread == NULL) {
        DEEP_SCAN_LOG(TEXT_RUEN("? ОШИБКА: Не удалось создать поток анализа!", "? ERROR: Failed to create analysis thread!"));
        g_analyzerInitialized = false;
    g_analysisInProgress = false;
    g_analysisCompleted = false;

    // +++ ФАЗА 3.3: очистка порядка загрузки +++
    if (g_modsLockInited) {
        EnterCriticalSection(&g_modsLock);
        g_activeMods.clear();
        LeaveCriticalSection(&g_modsLock);
        DeleteCriticalSection(&g_modsLock);
        g_modsLockInited = false;
    }
        return;
    }
    
    DEEP_SCAN_LOG(TEXT_RUEN("? Фоновый поток анализа запущен (ID: %u)", "? Background analysis thread started (ID: %u)"), g_analysisThreadId);
    DEEP_SCAN_LOG(TEXT_RUEN("?? Анализ начнется через 5 секунд после загрузки игры", "?? Analysis will start 5 seconds after the game loads"));
    DEEP_SCAN_LOG("================================================");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownModConflictAnalyzer
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownModConflictAnalyzer()
{
    DEEP_SCAN_LOG("================================================");
    DEEP_SCAN_LOG(TEXT_RUEN("?? ОТКЛЮЧЕНИЕ АНАЛИЗАТОРА КОНФЛИКТОВ МОДОВ", "?? SHUTTING DOWN MOD CONFLICT ANALYZER"));
    DEEP_SCAN_LOG("================================================");
    
    // +++ БЕЗОПАСНОЕ ЗАВЕРШЕНИЕ ПОТОКА +++
    if (g_analysisThread != NULL) {
        // G.10.14: сначала просим поток остановиться, затем ждём.
        InterlockedExchange(&g_analysisStop, 1);
        DEEP_SCAN_LOG(TEXT_RUEN("Ожидание завершения фонового анализа...", "Waiting for background analysis to finish..."));
        DWORD waitResult = WaitForSingleObject(g_analysisThread, 3000);
        CloseHandle(g_analysisThread);
        g_analysisThread = NULL;
        if (waitResult == WAIT_TIMEOUT) {
            // TerminateThread запрещён: поток мог держать g_modsLock или
            // аллоцировать память, после убийства EnterCriticalSection/clear
            // дают дедлок и порчу кучи. Оставляем поток доживать сам.
            DEEP_SCAN_LOG(TEXT_RUEN("?? Поток анализа не завершился за 3 с — оставлен до конца процесса (без принудительного завершения).", "?? Analysis thread did not finish in 3 s — left running until process exit (no forced termination)."));
            g_analyzerInitialized = false;
            return;
        }
    }
    
    g_analyzerInitialized = false;
    g_analysisInProgress = false;
    g_analysisCompleted = false;

    // +++ ФАЗА 3.3: очистка порядка загрузки +++
    if (g_modsLockInited) {
        EnterCriticalSection(&g_modsLock);
        g_activeMods.clear();
        LeaveCriticalSection(&g_modsLock);
        DeleteCriticalSection(&g_modsLock);
        g_modsLockInited = false;
    }
    
    // Очищаем карту конфликтов
    g_conflictMap.clear();
    
    DEEP_SCAN_LOG(TEXT_RUEN("? Анализатор конфликтов модов отключен", "? Mod conflict analyzer shut down"));
    DEEP_SCAN_LOG("================================================");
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

/////////////////////////////////////////////////////////////////////////////
// Фаза 3.3: доступ к порядку загрузки модов
/////////////////////////////////////////////////////////////////////////////
int GetActiveModCount()
{
    if (!g_modsLockInited) {
        return 0;
    }
    EnterCriticalSection(&g_modsLock);
    int n = (int)g_activeMods.size();
    LeaveCriticalSection(&g_modsLock);
    return n;
}

bool GetActiveModName(int index, char* out, size_t outSize)
{
    if (out == NULL || outSize == 0 || !g_modsLockInited || index < 0) {
        return false;
    }
    EnterCriticalSection(&g_modsLock);
    bool ok = false;
    if (index < (int)g_activeMods.size()) {
        const std::string& name = g_activeMods[(size_t)index];
        size_t len = name.size();
        if (len >= outSize) {
            len = outSize - 1;
        }
        memcpy(out, name.c_str(), len);
        out[len] = 0;
        ok = true;
    }
    LeaveCriticalSection(&g_modsLock);
    return ok;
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