// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/MemoryLeakAnalyzer.cpp
#include "stdafx.h"
#include <windows.h>
#include <string.h>
#include <psapi.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/MemoryLeakAnalyzer.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h"

// --- "Ищейка": корреляция всплесков памяти с событиями движка. ---
// Раз в kWindowSec секунд снимаем WorkingSet и считаем дельту; параллельно
// считаем клетки/текстуры по АТОМАРНЫМ СЧЁТЧИКАМ мониторов (журнал детально
// пишет лишь первые 100 событий — см. kCellChangeLogLimit/kTextureLogLimit),
// а save/load — по рингу EventStream. Если WorkingSet подскочил выше порога —
// печатаем сводку с виновником.

static HANDLE g_hLeakThread = NULL;
static volatile bool g_bStopLeak = false;

static const int kWindowSec = 10;        // окно замера, сек
static const long long kSpikeKb = 8192;  // порог всплеска: +8 МБ за окно
static const int kMaxSnap = 1024;        // событий за один SnapshotEventsSince

static DWORD g_lastWsKb = 0;
static DWORD g_lastTick = 0;
static long g_leakCursor = -1;

static LogEvent g_snap[kMaxSnap];        // буфер снятия событий (в .bss)

static char g_lastSL[EVENT_TEXT_MAX];

// Последние значения атомарных счётчиков мониторов (для дельты за окно).
static long g_lastCellChanges = 0;
static long g_lastCell3d = 0;
static long g_lastTexReq = 0;
static long g_lastTexRel = 0;
static long g_lastAllTransitions = 0;

static DWORD WINAPI MemoryLeakAnalyzerThread(LPVOID /*param*/)
{
    DEEP_SCAN_LOG(TEXT_RUEN("MemoryLeakAnalyzer: 'Ищейка' запущена (окно %d с, порог %lld КБ).", "MemoryLeakAnalyzer: 'Hound' started (window %d s, threshold %lld KB)."), kWindowSec, kSpikeKb);
    PROCESS_MEMORY_COUNTERS mc;
    mc.cb = sizeof(mc);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &mc, sizeof(mc));
    g_lastWsKb = (DWORD)(mc.WorkingSetSize / 1024);
    g_leakCursor = GetEventCount();
    g_lastTick = GetTickCount();
    g_lastSL[0] = 0;
    g_lastCellChanges = CellLoadMonitor_GetChangeCount();
    g_lastCell3d = CellLoadMonitor_Get3dLoadCount();
    g_lastTexReq = TextureMonitor_GetLoadRequests();
    g_lastTexRel = TextureMonitor_GetReleased();
    g_lastAllTransitions = CellLoadMonitor_GetAllTransitionCount();

    while (!g_bStopLeak)
    {
        Sleep(1000);
        DWORD now = GetTickCount();
        if (now - g_lastTick < (DWORD)(kWindowSec * 1000)) {
            continue;
        }

        // 1. Снимок памяти.
        PROCESS_MEMORY_COUNTERS m2;
        m2.cb = sizeof(m2);
        K32GetProcessMemoryInfo(GetCurrentProcess(), &m2, sizeof(m2));
        DWORD wsKb = (DWORD)(m2.WorkingSetSize / 1024);
        long long delta = (long long)wsKb - (long long)g_lastWsKb;

        // 2. Клетки/текстуры — дельта атомарных счётчиков (без лимита логирования).
        long curCellChanges = CellLoadMonitor_GetChangeCount();
        long curCell3d = CellLoadMonitor_Get3dLoadCount();
        long curTexReq = TextureMonitor_GetLoadRequests();
        long curTexRel = TextureMonitor_GetReleased();
        long curAllTransitions = CellLoadMonitor_GetAllTransitionCount();
        int nCells = (int)(curCellChanges - g_lastCellChanges);
        int nCell3d = (int)(curCell3d - g_lastCell3d);
        int nTex = (int)(curTexReq - g_lastTexReq);
        int nTexRel = (int)(curTexRel - g_lastTexRel);
        int nTransitions = (int)(curAllTransitions - g_lastAllTransitions);
        g_lastCellChanges = curCellChanges;
        g_lastCell3d = curCell3d;
        g_lastTexReq = curTexReq;
        g_lastTexRel = curTexRel;
        g_lastAllTransitions = curAllTransitions;

        // 3. Save/load — по рингу EventStream (их там достаточно).
        int nLoad = 0, nSave = 0;
        long cursor = g_leakCursor;
        for (;;)
        {
            int n = SnapshotEventsSince(cursor, g_snap, kMaxSnap);
            if (n <= 0) break;
            for (int i = 0; i < n; i++)
            {
                const LogEvent& e = g_snap[i];
                if (strstr(e.sourceModule, "SaveLoadMonitor") != NULL) {
                    if (strstr(e.message, "[corr] LOAD") != NULL) nLoad++;
                    else if (strstr(e.message, "[corr] SAVE") != NULL) nSave++;
                    _snprintf_s(g_lastSL, EVENT_TEXT_MAX, _TRUNCATE, "%s", e.message);
                }
            }
            cursor += n;
            if (n < kMaxSnap) break;
        }
        g_leakCursor = cursor;

        // 4. Вердикт: всплеск?
        if (delta >= kSpikeKb)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ВСПЛЕСК ПАМЯТИ: WorkingSet %+lld КБ за %d с | клеток %d (3D %d), универсальных %d, текстур %d (выгружено %d), LOAD %d, SAVE %d", "MEMORY SPIKE: WorkingSet %+lld KB in %d s | cells %d (3D %d), universal %d, textures %d (released %d), LOAD %d, SAVE %d"),
                delta, kWindowSec, nCells, nCell3d, nTransitions, nTex, nTexRel, nLoad, nSave);
            if (g_lastSL[0])   DEEP_SCAN_LOG(TEXT_RUEN("   -> последнее save/load: %.180s", "   -> last save/load: %.180s"), g_lastSL);
        }

        g_lastWsKb = wsKb;
        g_lastTick = now;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("MemoryLeakAnalyzer: 'Ищейка' завершает работу.", "MemoryLeakAnalyzer: 'Hound' is shutting down."));
    return 0;
}

void InitMemoryLeakAnalyzer()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация 'Ищейки' (Memory Leak Analyzer)...", "Initializing 'Hound' (Memory Leak Analyzer)..."));
    g_bStopLeak = false;
    g_hLeakThread = CreateThread(NULL, 0, MemoryLeakAnalyzerThread, NULL, 0, NULL);
    if (g_hLeakThread == NULL) {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: не удалось создать поток 'Ищейки'!", "ERROR: failed to create 'Hound' thread!"));
    }
    else {
        DEEP_SCAN_LOG(TEXT_RUEN("'Ищейка' активирована: следит за всплесками WorkingSet.", "'Hound' activated: watching for WorkingSet spikes."));
    }
}

void ShutdownMemoryLeakAnalyzer()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение 'Ищейки' (Memory Leak Analyzer)...", "Shutting down 'Hound' (Memory Leak Analyzer)..."));
    g_bStopLeak = true;
    if (g_hLeakThread != NULL) {
        WaitForSingleObject(g_hLeakThread, 3000);
        CloseHandle(g_hLeakThread);
        g_hLeakThread = NULL;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("'Ищейка' отключена.", "'Hound' shut down."));
}
