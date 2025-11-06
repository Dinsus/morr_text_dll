// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/PatternMatcher.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
#include <vector>
// --- Глобальные переменные для фонового потока "Детектива" ---
static HANDLE g_hPatternMatcherThread = NULL;
static bool g_bStopPatternMatcher = false;
/////////////////////////////////////////////////////////////////////////////
// PatternMatcherThread
// --------------------------------------------------------------------------
// "Детектив" за работой. Эта функция выполняется в отдельном потоке.
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI PatternMatcherThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(
        "PatternMatcher: Фоновый поток 'Детектива' запущен.",
        "PatternMatcher: Background 'Detective' thread started."
    );
    while (!g_bStopPatternMatcher)
    {
        // --- ПЛАН РЕАЛИЗАЦИИ АНАЛИЗА ---
        // 1. ПОЛУЧЕНИЕ ДАННЫХ:
        //    - Безопасно скопировать "ленту событий" из EventStream для анализа.
        //
        // 2. ПОИСК ПАТТЕРНА №1: "Отсутствующий ресурс -> Ошибка скрипта"
        //    - Найти в ленте событие от "FileSystemMonitor" с ошибкой "Файл не найден".
        //    - Проверить, не появилось ли в следующие несколько секунд событие
        //      от "ScriptMonitor" с ошибкой выполнения.
        //    - Если да - записать в лог "ПРЕДПОЛОЖЕНИЕ: Ошибка скрипта вызвана отсутствующим файлом X."
        //
        // 3. ПОИСК ПАТТЕРНА №2: "Ошибка текстуры -> Ошибка рендера"
        //    - Найти событие от "TextureMonitor" о неверном формате DDS.
        //    - Проверить, не появилось ли следом событие от "GraphicsMonitor"
        //      об ошибке Direct3D.
        //    - Если да - записать в лог "ПРЕДПОЛОЖЕНИЕ: Ошибка графики вызвана повреждённой текстурой Y."
        // Пауза, чтобы не нагружать процессор. Детектив "думает" раз в 5 секунд.
        Sleep(5000); 
    }
    DEEP_SCAN_LOG(
        "PatternMatcher: Фоновый поток 'Детектива' завершает работу.",
        "PatternMatcher: Background 'Detective' thread shutting down."
    );
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// InitPatternMatcher
// --------------------------------------------------------------------------
// Активирует "Детектива".
/////////////////////////////////////////////////////////////////////////////
void InitPatternMatcher()
{
    DEEP_SCAN_LOG(
        "Инициализация 'Детектива' (Pattern Matcher)...",
        "Initializing 'Detective' (Pattern Matcher)..."
    );
    g_bStopPatternMatcher = false;
    // Создаём и запускаем фоновый поток для нашего "Детектива"
    g_hPatternMatcherThread = CreateThread(NULL, 0, PatternMatcherThread, NULL, 0, NULL);
    if (g_hPatternMatcherThread == NULL)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось создать фоновый поток для 'Детектива'!",
            "ERROR: Failed to create background thread for 'Detective'!"
        );
    }
    else
    {
        DEEP_SCAN_LOG(
            "'Детектив' активирован и приступил к анализу.",
            "'Detective' activated and started analysis."
        );
    }
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownPatternMatcher
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownPatternMatcher()
{
    DEEP_SCAN_LOG(
        "Отключение 'Детектива'...",
        "Shutting down 'Detective'..."
    );
    if (g_hPatternMatcherThread != NULL)
    {
        // Даём сигнал потоку на завершение
        g_bStopPatternMatcher = true;
        // Ждём, пока поток корректно завершит свою работу (до 10 секунд)
        WaitForSingleObject(g_hPatternMatcherThread, 10000);
        CloseHandle(g_hPatternMatcherThread);
        g_hPatternMatcherThread = NULL;
    }
    DEEP_SCAN_LOG(
        "'Детектив' отключен.",
        "'Detective' shut down."
    );
}
/////////////////////////////////////////////////////////////////////////////