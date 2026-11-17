// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CorrelationEngine.h"
#include <vector>
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.h"     // Подключаем "Детектива"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.h"   // Подключаем "Аналитика Ритма"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"        // ПОДКЛЮЧАЕМ заголовок с объявлением g_eventStream
/////////////////////////////////////////////////////////////////////////////
// InitCorrelationEngine
// --------------------------------------------------------------------------
// Активирует "Пророка".
/////////////////////////////////////////////////////////////////////////////
void InitCorrelationEngine()
{
    DEEP_SCAN_LOG("Инициализация Интеллектуального Ядра (Система Корреляций)...");
    DEEP_SCAN_LOG("  -> ВНИМАНИЕ: Этот модуль находится в разработке.");
    // --- ПЛАН РЕАЛИЗАЦИИ ---
    // 1. СБОР ДАННЫХ:
    //    - Модифицировать Ядро Логгера (AngelLogger) так, чтобы он не только писал в файл,
    //      но и передавал каждое событие в `FeedEventToCorrelationEngine`.
    // 2. ПОИСК ПРОСТЫХ ПАТТЕРНОВ:
    //    - Реализовать фоновый поток, который каждые несколько секунд анализирует `g_eventStream`.
    //    - Искать простые, но частые последовательности. Например:
    //      "ЕСЛИ [FileSystemMonitor] сообщает 'Файл X.nif не найден',
    //       ТО проверить, не сообщит ли [ScriptMonitor] в следующие 5 секунд 'Ошибка в скрипте Y'".
    // Запускаем "Детектива", чтобы он искал паттерны
    InitPatternMatcher();
    // 3. ВРЕМЕННОЙ АНАЛИЗ:
    //    - Анализировать не только последовательность, но и время между событиями.
    //      Аномально большое количество ошибок за короткий промежуток времени может предвещать вылет.
    // Запускаем "Аналитика Ритма", чтобы он следил за пульсом
    InitTemporalAnalyzer();
    // 4. (ПЕРСПЕКТИВА) МАШИННОЕ ОБУЧЕНИЕ:
    //    - В будущем, можно будет реализовать алгоритмы, которые будут находить
    //      неочевидные корреляции, которые человек заметить не в состоянии.
    DEEP_SCAN_LOG("Интеллектуальное Ядро: инициализация завершена (заглушка).");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownCorrelationEngine
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownCorrelationEngine()
{
    DEEP_SCAN_LOG("Отключение Интеллектуального Ядра...");
    // Фаза 1.5: ринг-буфером управляет сам EventStream (ShutdownEventStream
    // выписывает остаток в eventstream_*.log), здесь трогать его не нужно.
    DEEP_SCAN_LOG("Интеллектуальное Ядро отключено.");
}
/////////////////////////////////////////////////////////////////////////////