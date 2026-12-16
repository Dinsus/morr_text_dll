// src/3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <math.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.h"
#include "MinHook.h"

// Фаза 4.5: хук функции ячейки коллизионной сетки (GetCollideList-путь).
// Возврат 0 = позиция ВНЕ сетки 48x48 (объект провалился сквозь мир).
// Прототип: int __thiscall(unsigned int* this, float* pos, _DWORD* cellX, _DWORD* cellY).
//
// G.2 (HealthEngine3.md §5.8) — расширение:
//   1. ИМЯ КЛЕТКИ: клетка мира считается как floor(pos/8192) — 8192 юнита на клетку
//      (та же формула, что в движке: ((int)pos >> 11) - 4*якорь + 16, сетка 48x48 ячеек).
//      Плюс якорь сетки this[11568]/this[11569] (байт-оффсеты 0xB4C0/0xB4C4) и флаг
//      интерьера this[43] (в interior-ветке смены сетки sub_488950).
//   2. ОБЪЕКТ (кто провалился): по адресу возврата _ReturnAddress() и карте сайтов вызова —
//      у каждой версии 5-6 call-сайтов сетки с ролями (движение/коллизия/поиск пути).
//   3. ЧАСТОТА: счётчики на сайт + на клетку мира, ТОП-10 клеток на shutdown.
//
// Карта сайтов построена в IDA: this у всех сайтов = глобальный мир (M 0x7B67A0,
// MT 0x7BCE20, MT14 0x7BE120, MB 0x7C67E0); роли сопоставлены по байтовым сигнатурам функций-коллеров.

// Сигнатура 24 байта — ОБЩАЯ для всех четырёх версий:
//   55 8b ec 51 8b 55 08 8b 02 53 56 57 89 45 08 d9 45 08 db 5d fc 8b 81 c0
static const unsigned char kGridCellSig[24] = {
    0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x55, 0x08, 0x8B, 0x02, 0x53,
    0x56, 0x57, 0x89, 0x45, 0x08, 0xD9, 0x45, 0x08, 0xDB, 0x5D,
    0xFC, 0x8B, 0x81, 0xC0
};

// this=ECX, a2..a4 на стеке (thiscall > fastcall-эмуляция).
typedef int(__fastcall* GRID_CELL_T)(void* self, void* edxUnused, float* pos, void* pCellX, void* pCellY);
static GRID_CELL_T pOriginal_GridCell = NULL;

static volatile bool g_physicsMonitorInitialized = false;
static volatile bool g_inGridDetour = false;
static volatile LONG g_gridChecks = 0;     // всего проверок ячейки
static volatile LONG g_gridOutside = 0;    // позиций вне сетки (return 0)
static volatile LONG g_gridOutsideLogged = 0;
static const LONG kGridLogLimit = 100;         // лимит логов успешных проверок
static const LONG kGridOutsideLogLimit = 50;   // лимит логов выпадений

// ---------------------------------------------------------------------------
// Карта сайтов вызова сетки: RVA call-инструкции -> роль (кто проверяет сетку).
// ---------------------------------------------------------------------------
struct CallSiteInfo
{
    DWORD rva;          // RVA call-инструкции (адрес возврата = rva + 5)
    const char* role;   // человекочитаемая роль (cp1251)
    const char* roleEn; // та же роль по-английски (выбирается в рантайме через TEXT_RUEN)
    const char* sub;    // имя функции-коллера в движке
};

// Морровинд 1.2.0722 — 6 сайтов (сетка 0x482FA0).
static const CallSiteInfo kSitesM[] = {
    { 0x44E770, "мир: проверка игрока",        "world: player check",       "sub_44E690" },
    { 0x51896E, "движение объекта (ячейка)",   "object movement (cell)",    "sub_518890" },
    { 0x52FDA7, "коллизия точки",              "point collision",           "sub_52FD60" },
    { 0x546BB0, "поиск пути",                  "pathfinding",               "sub_546AF0" },
    { 0x552576, "обновление объекта",          "object update",             "sub_552530" },
    { 0x55AC4C, "обновление позиции",          "position update",           "sub_55ABA0" },
};

// Трибунал 1.3.1029 — 6 сайтов (сетка 0x483FE0).
static const CallSiteInfo kSitesMT[] = {
    { 0x44E9F0, "мир: проверка игрока",        "world: player check",       "sub_44E910" },
    { 0x51E2ED, "движение объекта (ячейка)",   "object movement (cell)",    "sub_51E210" },
    { 0x535897, "коллизия точки",              "point collision",           "sub_535850" },
    { 0x54C750, "поиск пути",                  "pathfinding",               "sub_54C690" },
    { 0x558176, "обновление объекта",          "object update",             "sub_558130" },
    { 0x56093C, "обновление позиции",          "position update",           "sub_560890" },
};

// Трибунал 1.4.1313 — 6 сайтов (сетка 0x486340).
// 1.4.1313: 6 call-сайтов GridCell (docs/phase-mt/tribunal-1.4.1313-layout.md).
static const CallSiteInfo kSitesMT14[] = {
    { 0x450BD0, "мир: проверка игрока",        "world: player check",       "sub_450AF0" },
    { 0x5209FD, "движение объекта (ячейка)",   "object movement (cell)",    "sub_520920" },
    { 0x538317, "коллизия точки",              "point collision",           "sub_5382D0" },
    { 0x54F1B0, "поиск пути",                  "pathfinding",               "sub_54F0F0" },
    { 0x55AB66, "обновление объекта",          "object update",             "sub_55AB20" },
    { 0x56335C, "обновление позиции",          "position update",           "sub_5632B0" },
};

// Бладмун 1.6.1820 — 5 сайтов (сетка 0x488830; «проверка игрока» отсутствует).
static const CallSiteInfo kSitesMB[] = {
    { 0x523E7D, "движение объекта (ячейка)",   "object movement (cell)",    "sub_523DA0" },
    { 0x53BAE7, "коллизия точки",              "point collision",           "sub_53BAA0" },
    { 0x553240, "поиск пути",                  "pathfinding",               "sub_553180" },
    { 0x55EE16, "обновление объекта",          "object update",             "sub_55EDD0" },
    { 0x567A8C, "обновление позиции",          "position update",           "sub_5679E0" },
};

static const CallSiteInfo* g_callSites = NULL;
static size_t g_callSiteCount = 0;
static volatile LONG g_siteOutside[8] = { 0,0,0,0,0,0,0,0 };  // выпадений на сайт

// ---------------------------------------------------------------------------
// Счётчики по клеткам мира (частота проваливаний).
// ---------------------------------------------------------------------------
#define K_CELL_TOP_MAX 64
struct CellOutRec
{
    int cx;
    int cy;
    volatile LONG count;
};
static CellOutRec g_cellOuts[K_CELL_TOP_MAX];
static volatile LONG g_cellOutCount = 0;

static void NoteCellOut(int cx, int cy)
{
    LONG n = g_cellOutCount;
    if (n > K_CELL_TOP_MAX) n = K_CELL_TOP_MAX;
    for (LONG i = 0; i < n; ++i)
    {
        if (g_cellOuts[i].cx == cx && g_cellOuts[i].cy == cy)
        {
            InterlockedIncrement(&g_cellOuts[i].count);
            return;
        }
    }
    LONG idx = InterlockedIncrement(&g_cellOutCount) - 1;
    if (idx < K_CELL_TOP_MAX)
    {
        g_cellOuts[idx].cx = cx;
        g_cellOuts[idx].cy = cy;
        g_cellOuts[idx].count = 1;
    }
}

static int FindCallSite(DWORD siteRva)
{
    for (size_t i = 0; i < g_callSiteCount; ++i)
    {
        if (g_callSites[i].rva == siteRva) return (int)i;
    }
    return -1;
}

#pragma intrinsic(_ReturnAddress)

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static DWORD GridCellRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x082FA0;  // VA 0x482FA0
    case MW_TRIBUNAL:  return 0x083FE0;  // VA 0x483FE0
    case MW_TRIBUNAL14: return 0x086340;  // 1.4.1313 (VA 0x486340)
    case MW_BLOODMOON: return 0x088830;  // VA 0x488830
    default: return 0;
    }
}

static void SetupCallSites(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND:
        g_callSites = kSitesM;
        g_callSiteCount = sizeof(kSitesM) / sizeof(kSitesM[0]);
        break;
    case MW_TRIBUNAL:
        g_callSites = kSitesMT;
        g_callSiteCount = sizeof(kSitesMT) / sizeof(kSitesMT[0]);
        break;
    case MW_TRIBUNAL14:
        g_callSites = kSitesMT14;
        g_callSiteCount = sizeof(kSitesMT14) / sizeof(kSitesMT14[0]);
        break;
    case MW_BLOODMOON:
        g_callSites = kSitesMB;
        g_callSiteCount = sizeof(kSitesMB) / sizeof(kSitesMB[0]);
        break;
    default:
        g_callSites = NULL;
        g_callSiteCount = 0;
        break;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_GridCell
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_GridCell(void* self, void* edxUnused, float* pos, void* pCellX, void* pCellY)
{
    if (g_inGridDetour)
    {
        if (pOriginal_GridCell) return pOriginal_GridCell(self, NULL, pos, pCellX, pCellY);
        return 0;
    }
    g_inGridDetour = true;

    LONG callNo = InterlockedIncrement(&g_gridChecks);
    int result = 0;
    if (pOriginal_GridCell)
    {
        result = pOriginal_GridCell(self, NULL, pos, pCellX, pCellY);
    }

    if (result == 0)
    {
        LONG outside = InterlockedIncrement(&g_gridOutside);

        // Кто вызвал сетку: адрес возврата -> call-сайт -> роль.
        DWORD siteRva = 0;
        const char* role = TEXT_RUEN("неизвестный сайт", "unknown site");
        const char* sub = "?";
        DWORD ret = (DWORD)_ReturnAddress();
        HMODULE base = GetModuleHandleA(NULL);
        if (base != NULL && ret >= (DWORD)base)
        {
            DWORD retRva = ret - (DWORD)base;
            siteRva = (retRva >= 5) ? retRva - 5 : retRva;
        }
        int siteIdx = FindCallSite(siteRva);
        if (siteIdx >= 0)
        {
            role = TEXT_RUEN(g_callSites[siteIdx].role, g_callSites[siteIdx].roleEn);
            sub = g_callSites[siteIdx].sub;
            InterlockedIncrement(&g_siteOutside[siteIdx]);
        }

        // Позиция + клетка мира + якорь сетки + флаг интерьера.
        float x = 0.0f, y = 0.0f, z = 0.0f;
        int cx = 0, cy = 0;
        int anchorX = -1, anchorY = -1;
        int interior = 0;
        __try
        {
            if (pos != NULL)
            {
                x = pos[0]; y = pos[1]; z = pos[2];
                cx = (int)floorf(x / 8192.0f);
                cy = (int)floorf(y / 8192.0f);
            }
            unsigned int* world = (unsigned int*)self;
            if (world != NULL)
            {
                anchorX = (int)world[11568];  // байт-оффсет 0xB4C0
                anchorY = (int)world[11569];  // байт-оффсет 0xB4C4
                interior = (world[43] != 0) ? 1 : 0;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }

        NoteCellOut(cx, cy);

        if (outside <= kGridOutsideLogLimit)
        {
            InterlockedIncrement(&g_gridOutsideLogged);
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ВНИМАНИЕ: позиция (%.1f, %.1f, %.1f) ВНЕ сетки! Клетка: %s (%d, %d), якорь сетки (%d, %d), источник: %s (%s, RVA 0x%X), проверка %d",
                "  -> WARNING: position (%.1f, %.1f, %.1f) OUTSIDE the grid! Cell: %s (%d, %d), grid anchor (%d, %d), source: %s (%s, RVA 0x%X), check %d"),
                x, y, z,
                interior ? TEXT_RUEN("Интерьер", "Interior") : TEXT_RUEN("Экстерьер", "Exterior"), cx, cy,
                anchorX, anchorY,
                role, sub, siteRva, (int)callNo);
        }
    }
    else if (callNo <= kGridLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Проверка коллизионной сетки: OK (проверка %d).", "Collision grid check: OK (check %d)."), (int)callNo);
    }

    g_inGridDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitPhysicsMonitor
/////////////////////////////////////////////////////////////////////////////
void InitPhysicsMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Физики...", "Initializing Physics Monitor..."));
    if (g_physicsMonitorInitialized || pOriginal_GridCell != NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    DWORD rva = GridCellRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), hook not installed."), (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, kGridCellSig, sizeof(kGridCellSig)))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR: address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (RVA 0x%X).", "  -> Byte verification passed (RVA 0x%X)."), rva);

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_GridCell, (LPVOID*)&pOriginal_GridCell);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook = %d", "  -> ERROR: MH_CreateHook = %d"), (int)status);
        return;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook = %d", "  -> ERROR: MH_EnableHook = %d"), (int)status);
        return;
    }

    SetupCallSites();
    InterlockedExchange(&g_gridChecks, 0);
    InterlockedExchange(&g_gridOutside, 0);
    InterlockedExchange(&g_gridOutsideLogged, 0);
    InterlockedExchange(&g_cellOutCount, 0);
    for (size_t i = 0; i < 8; ++i) InterlockedExchange(&g_siteOutside[i], 0);
    g_physicsMonitorInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук коллизионной сетки установлен. Монитор Физики активен (карта сайтов: %d).", "  -> Collision grid hook installed. Physics Monitor active (site map: %d)."), (int)g_callSiteCount);
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownPhysicsMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownPhysicsMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Физики...", "Shutting down Physics Monitor..."));
    if (g_physicsMonitorInitialized && pOriginal_GridCell != NULL)
    {
        DWORD rva = GridCellRva();
        if (rva != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_GridCell = NULL;
        g_physicsMonitorInitialized = false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ ФИЗИЧЕСКОЙ СЕССИИ: проверок сетки = %d, позиций вне сетки = %d.",
        "PHYSICS SESSION SUMMARY: grid checks = %d, positions outside the grid = %d."),
        (int)g_gridChecks, (int)g_gridOutside);
    for (size_t i = 0; i < g_callSiteCount; ++i)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  Сайт 0x%X (%s, %s): выпадений = %d", "  Site 0x%X (%s, %s): falls = %d"),
            g_callSites[i].rva, TEXT_RUEN(g_callSites[i].role, g_callSites[i].roleEn), g_callSites[i].sub, (int)g_siteOutside[i]);
    }
    // ТОП клеток по числу выпадений (пузырёк по копии индексов).
    LONG n = g_cellOutCount;
    if (n > K_CELL_TOP_MAX) n = K_CELL_TOP_MAX;
    int order[K_CELL_TOP_MAX];
    for (LONG i = 0; i < n; ++i) order[i] = (int)i;
    for (LONG i = 0; i < n; ++i)
    {
        for (LONG j = i + 1; j < n; ++j)
        {
            if (g_cellOuts[order[j]].count > g_cellOuts[order[i]].count)
            {
                int t = order[i]; order[i] = order[j]; order[j] = t;
            }
        }
    }
    LONG topN = (n > 10) ? 10 : n;
    DEEP_SCAN_LOG(TEXT_RUEN("  Клетки с проваливаниями (ТОП-%d из %d):", "  Cells with falls (TOP-%d of %d):"), (int)topN, (int)n);
    for (LONG i = 0; i < topN; ++i)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("    Клетка (%d, %d): %d выпадений", "    Cell (%d, %d): %d falls"),
            g_cellOuts[order[i]].cx, g_cellOuts[order[i]].cy, (int)g_cellOuts[order[i]].count);
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Физики отключен.", "Physics Monitor shut down."));
}
///////////////////////////////////////////////////////////////////////////
