// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/TemporalAnalyzer.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
// --- Глобальные переменные для фонового потока "Аналитика Ритма" ---
static HANDLE g_hTemporalThread = NULL;
static volatile bool g_bStopTemporal = false;
// --- Фаза 3.2: окна и тренды ---
static const int kWindowSec = 10;              // окно замера, сек
static const int kStormThreshold = 1000;       // шторм: событий за окно
static const int kPulseEverySec = 60;          // "пульс" раз в 60 сек
static const int kHistoryWindows = 6;          // окон истории для тренда
static long g_windowCounts[kHistoryWindows];   // кольцо дельт
static int  g_windowIdx = 0;                   // позиция следующего окна
static long g_lastCount = 0;                   // предыдущее значение GetEventCount()
static DWORD g_lastPulseTick = 0;
static DWORD g_lastWindowTick = 0;
/////////////////////////////////////////////////////////////////////////////
// TemporalAnalyzerThread
/////////////////////////////////////////////////////////////////////////////
static DWORD WINAPI TemporalAnalyzerThread(LPVOID lpParam)
{
    DEEP_SCAN_LOG(TEXT_RUEN("TemporalAnalyzer: Фоновый поток 'Аналитика Ритма' запущен.", "TemporalAnalyzer: 'Rhythm Analyst' background thread started."));
    g_lastCount = GetEventCount();
    g_lastPulseTick = GetTickCount();
    g_lastWindowTick = GetTickCount();
    while (!g_bStopTemporal)
    {
        Sleep(1000);
        DWORD now = GetTickCount();
        // 1. Окно замера.
        if (now - g_lastWindowTick >= (DWORD)(kWindowSec * 1000))
        {
            long total = GetEventCount();
            long delta = total - g_lastCount;
            g_lastCount = total;
            g_windowCounts[g_windowIdx] = delta;
            g_windowIdx = (g_windowIdx + 1) % kHistoryWindows;
            g_lastWindowTick = now;
            // 2. Шторм: резкий всплеск потока событий.
            if (delta >= kStormThreshold)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("ВНИМАНИЕ: ШТОРМ СОБЫТИЙ: %d событий за последние %d секунд!", "WARNING: EVENT STORM: %d events in the last %d seconds!"), delta, kWindowSec);
            }
            // 3. Тренд: сравнение с предыдущими окнами.
            long histSum = 0;
            int histN = 0;
            for (int i = 0; i < kHistoryWindows; i++)
            {
                if (g_windowCounts[i] > 0)
                {
                    histSum += g_windowCounts[i];
                    histN++;
                }
            }
            if (histN >= 2 && delta > 0)
            {
                long avg = histSum / histN;
                if (avg > 0 && delta >= avg * 2)
                {
                    DEEP_SCAN_LOG(TEXT_RUEN("ТРЕНД: частота событий выросла: %d за %d сек (среднее за историю: %d) - рост в %d раза!", "TREND: event rate increased: %d in %d s (history average: %d) - %dx increase!"),
                        delta, kWindowSec, avg, delta / avg);
                }
            }
        }
        // 4. Пульс системы.
        if (now - g_lastPulseTick >= (DWORD)(kPulseEverySec * 1000))
        {
            long total = GetEventCount();
            DEEP_SCAN_LOG(TEXT_RUEN("ПУЛЬС: событий за последнее окно: %d, всего в летописи: %d.", "PULSE: events in the last window: %d, total in the event log: %d."),
                g_windowCounts[(g_windowIdx + kHistoryWindows - 1) % kHistoryWindows], total);
            g_lastPulseTick = now;
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("TemporalAnalyzer: Фоновый поток 'Аналитика Ритма' завершает работу.", "TemporalAnalyzer: 'Rhythm Analyst' background thread is shutting down."));
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
// InitTemporalAnalyzer
/////////////////////////////////////////////////////////////////////////////
void InitTemporalAnalyzer()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация 'Аналитика Ритма' (Temporal Analyzer)...", "Initializing 'Rhythm Analyst' (Temporal Analyzer)..."));
    g_bStopTemporal = false;
    for (int i = 0; i < kHistoryWindows; i++) {
        g_windowCounts[i] = 0;
    }
    g_windowIdx = 0;
    g_hTemporalThread = CreateThread(NULL, 0, TemporalAnalyzerThread, NULL, 0, NULL);
    if (g_hTemporalThread == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать фоновый поток для 'Аналитика Ритма'!", "ERROR: Failed to create background thread for 'Rhythm Analyst'!"));
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("'Аналитик Ритма' активирован и следит за пульсом системы.", "'Rhythm Analyst' activated and monitoring the system pulse."));
    }
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownTemporalAnalyzer
/////////////////////////////////////////////////////////////////////////////
void ShutdownTemporalAnalyzer()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение 'Аналитика Ритма' (Temporal Analyzer)...", "Shutting down 'Rhythm Analyst' (Temporal Analyzer)..."));
    g_bStopTemporal = true;
    if (g_hTemporalThread != NULL)
    {
        WaitForSingleObject(g_hTemporalThread, 3000);
        CloseHandle(g_hTemporalThread);
        g_hTemporalThread = NULL;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("'Аналитик Ритма' отключен.", "'Rhythm Analyst' shut down."));
}
/////////////////////////////////////////////////////////////////////////////