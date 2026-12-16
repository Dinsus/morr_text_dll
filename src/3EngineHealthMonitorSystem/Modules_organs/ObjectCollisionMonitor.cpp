// src/3EngineHealthMonitorSystem/Modules_organs/ObjectCollisionMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <math.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ObjectCollisionMonitor.h"
#include "MinHook.h"

// G.2.5 (по просьбе пользователя, вне плана §5.8): Монитор КОЛЛИЗИЙ ПРЕДМЕТОВ.
// Отдельный файл: предметов в мире много, лог по ним большой.
//
// Что мониторим (всё про предметы — координаты, сетка, обработка сетки, ошибки):
//
//   ХУК A: «объект сменил ячейку коллизионной сетки» (sub_55ECB0).
//     void __thiscall(_DWORD* this) — this = физический объект (предмет/NPC).
//     - координаты: this[5] (байт 20) -> блок данных, X=+56, Y=+60, Z=+64 (float);
//     - сетка: локальная ячейка считается как у движка: ((int)(x/2048) - 4*якорьX + 16),
//       якорь = мир[11568]/мир[11569] (байт 0xB4C0/0xB4C4 глобального физического мира);
//     - ошибки: ячейка вне [0,48) = объект провалился/фантом; позиция NaN/Inf;
//     - частота: счётчик смен ячеек + ТОП-10 клеток мира на shutdown.
//
//   ХУК B: «сферический запрос коллизии» (sub_53BAA0) — «занята ли точка?».
//     char __cdecl(int a1, float x, float y, __int16 a4, char a5, int a6, float a7, float r8).
//     ГОРЯЧИЙ путь (каждое движение каждого объекта) — только счётчики:
//     запросов всего / с попаданием / с битыми координатами; лог первых 20.
//
// Адреса найдены в IDA и сопоставлены по байтовым сигнатурам между версиями.

// ---------------------------------------------------------------------------
// Сигнатуры (общие для всех версий) и RVA по версиям.
// ---------------------------------------------------------------------------

// Хук A: sub_55ECB0 (MB) / sub_552410 (M) / sub_55AA00 (MT14) / sub_558010 (MT) — 14 байт.
static const unsigned char kObjCellSwitchSig[14] = {
    0x51, 0x53, 0x8B, 0xD9, 0x8B, 0x4B, 0x60, 0x85,
    0xC9, 0x55, 0x0F, 0x84, 0xAB, 0x00
};

// Хук B: sub_53BAA0 (MB) / sub_52FD60 (M) / sub_5382D0 (MT14) / sub_535850 (MT) — 16 байт.
static const unsigned char kSphereQuerySig[16] = {
    0x83, 0xEC, 0x18, 0xD9, 0x44, 0x24, 0x38, 0x53,
    0xD8, 0x4C, 0x24, 0x3C, 0x55, 0x57, 0x8B, 0x7C
};

static DWORD ObjCellSwitchRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x152410;  // VA 0x552410
    case MW_TRIBUNAL:  return 0x158010;  // VA 0x558010
    case MW_TRIBUNAL14: return 0x15AA00;  // 1.4.1313 (VA 0x55AA00)
    case MW_BLOODMOON: return 0x15ECB0;  // VA 0x55ECB0
    default: return 0;
    }
}

static DWORD SphereQueryRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x12FD60;  // VA 0x52FD60
    case MW_TRIBUNAL:  return 0x135850;  // VA 0x535850
    case MW_TRIBUNAL14: return 0x1382D0;  // 1.4.1313 (VA 0x5382D0)
    case MW_BLOODMOON: return 0x13BAA0;  // VA 0x53BAA0
    default: return 0;
    }
}

// Глобальный физический мир (для якоря сетки), RVA.
static DWORD PhysicsWorldRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x3B67A0;  // VA 0x7B67A0
    case MW_TRIBUNAL:  return 0x3BCE20;  // VA 0x7BCE20
    case MW_TRIBUNAL14: return 0x3BE120;  // 1.4.1313 (VA 0x7BE120)
    case MW_BLOODMOON: return 0x3C67E0;  // VA 0x7C67E0
    default: return 0;
    }
}

// ---------------------------------------------------------------------------
// Типы детуров и состояние.
// ---------------------------------------------------------------------------
typedef void(__fastcall* OBJ_CELL_SWITCH_T)(void* self, void* edxUnused);
typedef char(__cdecl* SPHERE_QUERY_T)(int a1, float x, float y, __int16 a4, char a5, int a6, float a7, float r8);

static OBJ_CELL_SWITCH_T pOriginal_ObjCellSwitch = NULL;
static SPHERE_QUERY_T     pOriginal_SphereQuery = NULL;

static volatile bool g_objColInitialized = false;
static volatile bool g_inCellSwitchDetour = false;
static volatile bool g_inSphereDetour = false;

static volatile LONG g_cellSwitches = 0;     // всего смен ячейки объекта
static volatile LONG g_objOutsideGrid = 0;   // объектов вне сетки (ячейка вне 0..47)
static volatile LONG g_objBadPos = 0;        // объектов с NaN/Inf позицией
static volatile LONG g_sphereQueries = 0;    // всего сферических запросов
static volatile LONG g_sphereHits = 0;       // запросов с попаданием
static volatile LONG g_badQueries = 0;       // запросов с битыми координатами

static const LONG kCellSwitchLogLimit = 100;
static const LONG kOutsideLogLimit = 50;
static const LONG kSphereLogLimit = 20;

// ---------------------------------------------------------------------------
// ТОП клеток мира по числу смен ячеек (частота обработки сетки).
// ---------------------------------------------------------------------------
#define K_CELL_TOP_MAX 64
struct CellSwitchRec
{
    int cx;
    int cy;
    volatile LONG count;
};
static CellSwitchRec g_cellSwitchTop[K_CELL_TOP_MAX];
static volatile LONG g_cellSwitchTopCount = 0;

static void NoteCellSwitch(int cx, int cy)
{
    LONG n = g_cellSwitchTopCount;
    if (n > K_CELL_TOP_MAX) n = K_CELL_TOP_MAX;
    for (LONG i = 0; i < n; ++i)
    {
        if (g_cellSwitchTop[i].cx == cx && g_cellSwitchTop[i].cy == cy)
        {
            InterlockedIncrement(&g_cellSwitchTop[i].count);
            return;
        }
    }
    LONG idx = InterlockedIncrement(&g_cellSwitchTopCount) - 1;
    if (idx < K_CELL_TOP_MAX)
    {
        g_cellSwitchTop[idx].cx = cx;
        g_cellSwitchTop[idx].cy = cy;
        g_cellSwitchTop[idx].count = 1;
    }
}

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static bool IsBadFloat(float v)
{
    return (v != v) || (v > 1.0e30f) || (v < -1.0e30f);
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ObjCellSwitch (хук A)
/////////////////////////////////////////////////////////////////////////////
static void __fastcall Detour_ObjCellSwitch(void* self, void* edxUnused)
{
    if (g_inCellSwitchDetour)
    {
        if (pOriginal_ObjCellSwitch) pOriginal_ObjCellSwitch(self, NULL);
        return;
    }
    g_inCellSwitchDetour = true;

    if (pOriginal_ObjCellSwitch)
    {
        pOriginal_ObjCellSwitch(self, NULL);
    }

    // Только живые объекты (движок сам проверяет this[24] != 0).
    __try
    {
        unsigned int* obj = (unsigned int*)self;
        if (obj != NULL && obj[24] != 0)
        {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            unsigned int* posBlock = (unsigned int*)obj[5];  // байт 20
            if (posBlock != NULL)
            {
                x = *(float*)((unsigned char*)posBlock + 56);
                y = *(float*)((unsigned char*)posBlock + 60);
                z = *(float*)((unsigned char*)posBlock + 64);
            }

            LONG switchNo = InterlockedIncrement(&g_cellSwitches);

            if (IsBadFloat(x) || IsBadFloat(y) || IsBadFloat(z))
            {
                LONG bad = InterlockedIncrement(&g_objBadPos);
                if (bad <= kOutsideLogLimit)
                {
                    DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: предмет с битой позицией (NaN/Inf): поз=(%.1f, %.1f, %.1f), событие %d",
                        "  -> ERROR: item with broken position (NaN/Inf): pos=(%.1f, %.1f, %.1f), event %d"),
                        x, y, z, (int)switchNo);
                }
            }
            else
            {
                // Клетка мира (8192 юнита) и локальная ячейка сетки (как у движка).
                int cx = (int)floorf(x / 8192.0f);
                int cy = (int)floorf(y / 8192.0f);
                int gx = -999, gy = -999;
                unsigned char* base = (unsigned char*)GetModuleHandleA(NULL);
                DWORD worldRva = PhysicsWorldRva();
                if (base != NULL && worldRva != 0)
                {
                    unsigned int* world = *(unsigned int**)(base + worldRva);
                    if (world != NULL)
                    {
                        int ax = (int)world[11568];  // байт 0xB4C0
                        int ay = (int)world[11569];  // байт 0xB4C4
                        gx = (int)floorf(x / 2048.0f) - 4 * ax + 16;
                        gy = (int)floorf(y / 2048.0f) - 4 * ay + 16;
                    }
                }

                if (gx < 0 || gx >= 48 || gy < 0 || gy >= 48)
                {
                    LONG out = InterlockedIncrement(&g_objOutsideGrid);
                    if (out <= kOutsideLogLimit)
                    {
                        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: предмет ВНЕ коллизионной сетки! поз=(%.1f, %.1f, %.1f), клетка (%d, %d), ячейка сетки (%d, %d), событие %d",
                            "  -> ERROR: item OUTSIDE the collision grid! pos=(%.1f, %.1f, %.1f), cell (%d, %d), grid cell (%d, %d), event %d"),
                            x, y, z, cx, cy, gx, gy, (int)switchNo);
                    }
                }
                else
                {
                    NoteCellSwitch(cx, cy);
                    if (switchNo <= kCellSwitchLogLimit)
                    {
                        DEEP_SCAN_LOG(TEXT_RUEN("Предмет сменил ячейку сетки: поз=(%.1f, %.1f, %.1f), клетка (%d, %d), ячейка (%d, %d) [событие %d]",
                            "Item changed grid cell: pos=(%.1f, %.1f, %.1f), cell (%d, %d), grid cell (%d, %d) [event %d]"),
                            x, y, z, cx, cy, gx, gy, (int)switchNo);
                    }
                }
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }

    g_inCellSwitchDetour = false;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_SphereQuery (хук B)
/////////////////////////////////////////////////////////////////////////////
static char __cdecl Detour_SphereQuery(int a1, float x, float y, __int16 a4, char a5, int a6, float a7, float r8)
{
    if (g_inSphereDetour)
    {
        if (pOriginal_SphereQuery) return pOriginal_SphereQuery(a1, x, y, a4, a5, a6, a7, r8);
        return 0;
    }
    g_inSphereDetour = true;

    char result = 0;
    if (pOriginal_SphereQuery)
    {
        result = pOriginal_SphereQuery(a1, x, y, a4, a5, a6, a7, r8);
    }

    LONG qNo = InterlockedIncrement(&g_sphereQueries);
    if (result != 0)
    {
        InterlockedIncrement(&g_sphereHits);
    }
    if (IsBadFloat(x) || IsBadFloat(y) || IsBadFloat(r8))
    {
        InterlockedIncrement(&g_badQueries);
    }
    if (qNo <= kSphereLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Запрос коллизии точки (%.1f, %.1f), радиус %.1f -> %s [запрос %d]", "Point collision query (%.1f, %.1f), radius %.1f -> %s [query %d]"),
            x, y, r8, result ? TEXT_RUEN("ЕСТЬ ПРЕДМЕТ", "ITEM PRESENT") : TEXT_RUEN("пусто", "empty"), (int)qNo);
    }

    g_inSphereDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitObjectCollisionMonitor
/////////////////////////////////////////////////////////////////////////////
void InitObjectCollisionMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Коллизий Предметов...", "Initializing Item Collision Monitor..."));
    if (g_objColInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    HMODULE base = GetModuleHandleA(NULL);

    // Хук A: смена ячейки объекта.
    DWORD rvaA = ObjCellSwitchRva();
    if (rvaA == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d).", "  -> ERROR: unknown engine version (mw_version=%d)."), (int)mw_version);
        return;
    }
    unsigned char* fnA = (unsigned char*)base + rvaA;
    if (!VerifyEngineBytes(fnA, kObjCellSwitchSig, sizeof(kObjCellSwitchSig)))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (хук A, RVA 0x%X): сигнатура не совпала! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (hook A, RVA 0x%X): signature did not match! Hook NOT installed."), rvaA);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация хука A пройдена (RVA 0x%X).", "  -> Hook A verification passed (RVA 0x%X)."), rvaA);

    // Хук B: сферический запрос.
    DWORD rvaB = SphereQueryRva();
    unsigned char* fnB = (unsigned char*)base + rvaB;
    if (!VerifyEngineBytes(fnB, kSphereQuerySig, sizeof(kSphereQuerySig)))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (хук B, RVA 0x%X): сигнатура не совпала! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (hook B, RVA 0x%X): signature did not match! Hook NOT installed."), rvaB);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация хука B пройдена (RVA 0x%X).", "  -> Hook B verification passed (RVA 0x%X)."), rvaB);

    MH_STATUS sA = MH_CreateHook((LPVOID)fnA, (LPVOID)&Detour_ObjCellSwitch, (LPVOID*)&pOriginal_ObjCellSwitch);
    MH_STATUS sB = MH_CreateHook((LPVOID)fnB, (LPVOID)&Detour_SphereQuery, (LPVOID*)&pOriginal_SphereQuery);
    if (sA != MH_OK || sB != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook = %d / %d", "  -> ERROR: MH_CreateHook = %d / %d"), (int)sA, (int)sB);
        return;
    }
    sA = MH_EnableHook((LPVOID)fnA);
    sB = MH_EnableHook((LPVOID)fnB);
    if (sA != MH_OK || sB != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook = %d / %d", "  -> ERROR: MH_EnableHook = %d / %d"), (int)sA, (int)sB);
        return;
    }

    InterlockedExchange(&g_cellSwitches, 0);
    InterlockedExchange(&g_objOutsideGrid, 0);
    InterlockedExchange(&g_objBadPos, 0);
    InterlockedExchange(&g_sphereQueries, 0);
    InterlockedExchange(&g_sphereHits, 0);
    InterlockedExchange(&g_badQueries, 0);
    InterlockedExchange(&g_cellSwitchTopCount, 0);
    g_objColInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Оба хука установлены. Монитор Коллизий Предметов активен.", "  -> Both hooks installed. Item Collision Monitor active."));
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownObjectCollisionMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownObjectCollisionMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Коллизий Предметов...", "Shutting down Item Collision Monitor..."));
    if (g_objColInitialized)
    {
        HMODULE base = GetModuleHandleA(NULL);
        DWORD rvaA = ObjCellSwitchRva();
        DWORD rvaB = SphereQueryRva();
        if (rvaA != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaA);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        if (rvaB != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaB);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_ObjCellSwitch = NULL;
        pOriginal_SphereQuery = NULL;
        g_objColInitialized = false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ КОЛЛИЗИЙ ПРЕДМЕТОВ: смен ячейки = %d, вне сетки = %d, битых позиций = %d | запросов коллизии = %d (попаданий %d, битых %d)",
        "ITEM COLLISION SUMMARY: grid cell changes = %d, outside grid = %d, broken positions = %d | collision queries = %d (hits %d, broken %d)"),
        (int)g_cellSwitches, (int)g_objOutsideGrid, (int)g_objBadPos,
        (int)g_sphereQueries, (int)g_sphereHits, (int)g_badQueries);

    LONG n = g_cellSwitchTopCount;
    if (n > K_CELL_TOP_MAX) n = K_CELL_TOP_MAX;
    int order[K_CELL_TOP_MAX];
    for (LONG i = 0; i < n; ++i) order[i] = (int)i;
    for (LONG i = 0; i < n; ++i)
    {
        for (LONG j = i + 1; j < n; ++j)
        {
            if (g_cellSwitchTop[order[j]].count > g_cellSwitchTop[order[i]].count)
            {
                int t = order[i]; order[i] = order[j]; order[j] = t;
            }
        }
    }
    LONG topN = (n > 10) ? 10 : n;
    DEEP_SCAN_LOG(TEXT_RUEN("  Клетки с обработкой сетки (ТОП-%d из %d):", "  Cells with grid processing (TOP-%d of %d):"), (int)topN, (int)n);
    for (LONG i = 0; i < topN; ++i)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("    Клетка (%d, %d): %d смен ячейки", "    Cell (%d, %d): %d grid cell changes"),
            g_cellSwitchTop[order[i]].cx, g_cellSwitchTop[order[i]].cy, (int)g_cellSwitchTop[order[i]].count);
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Коллизий Предметов отключен.", "Item Collision Monitor shut down."));
}
///////////////////////////////////////////////////////////////////////////
