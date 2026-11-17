// src/3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/PhysicsMonitor.h"
#include "MinHook.h"

// Фаза 4.5: хук функции ячейки коллизионной сетки (GetCollideList-путь).
// Карта адресов — docs/health-engine/04-engine-map.md.
// Возврат 0 = позиция ВНЕ сетки 48?48 (объект провалился сквозь мир).
// Прототип: int __thiscall(unsigned int* this, float* pos, _DWORD* cellX, _DWORD* cellY).

// Сигнатура 24 байта — ОБЩАЯ для всех трёх версий:
//   55 8b ec 51 8b 55 08 8b 02 53 56 57 89 45 08 d9 45 08 db 5d fc 8b 81 c0
static const unsigned char kGridCellSig[24] = {
    0x55, 0x8B, 0xEC, 0x51, 0x8B, 0x55, 0x08, 0x8B, 0x02, 0x53,
    0x56, 0x57, 0x89, 0x45, 0x08, 0xD9, 0x45, 0x08, 0xDB, 0x5D,
    0xFC, 0x8B, 0x81, 0xC0
};

// this=ECX, a2..a4 на стеке (thiscall > fastcall-эмуляция).
typedef int(__fastcall* GRID_CELL_T)(void* self, void* edxUnused, float* pos, void* cellX, void* cellY);
static GRID_CELL_T pOriginal_GridCell = NULL;

static volatile bool g_physicsMonitorInitialized = false;
static volatile bool g_inGridDetour = false;
static volatile LONG g_gridChecks = 0;     // всего проверок ячейки
static volatile LONG g_gridOutside = 0;    // позиций вне сетки (return 0)
static volatile LONG g_gridOutsideLogged = 0;
static const LONG kGridLogLimit = 100;         // лимит логов успешных проверок
static const LONG kGridOutsideLogLimit = 50;   // лимит логов выпадений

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
    case MW_BLOODMOON: return 0x088830;  // VA 0x488830
    default: return 0;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_GridCell
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_GridCell(void* self, void* edxUnused, float* pos, void* cellX, void* cellY)
{
    if (g_inGridDetour)
    {
        if (pOriginal_GridCell) return pOriginal_GridCell(self, NULL, pos, cellX, cellY);
        return 0;
    }
    g_inGridDetour = true;

    LONG callNo = InterlockedIncrement(&g_gridChecks);
    int result = 0;
    if (pOriginal_GridCell)
    {
        result = pOriginal_GridCell(self, NULL, pos, cellX, cellY);
    }

    if (result == 0)
    {
        LONG outside = InterlockedIncrement(&g_gridOutside);
        if (outside <= kGridOutsideLogLimit)
        {
            InterlockedIncrement(&g_gridOutsideLogged);
            float x = 0.0f, y = 0.0f, z = 0.0f;
            __try
            {
                if (pos != NULL) { x = pos[0]; y = pos[1]; z = pos[2]; }
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
            }
            DEEP_SCAN_LOG("  -> ВНИМАНИЕ: позиция (%.1f, %.1f, %.1f) ВНЕ коллизионной сетки — возможно проваливание сквозь мир! (проверка %d)",
                x, y, z, (int)callNo);
        }
    }
    else if (callNo <= kGridLogLimit)
    {
        DEEP_SCAN_LOG("Проверка коллизионной сетки: OK (проверка %d).", (int)callNo);
    }

    g_inGridDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitPhysicsMonitor
/////////////////////////////////////////////////////////////////////////////
void InitPhysicsMonitor()
{
    DEEP_SCAN_LOG("Инициализация Монитора Физики...");
    if (g_physicsMonitorInitialized || pOriginal_GridCell != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    DWORD rva = GridCellRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук не установлен.", (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, kGridCellSig, sizeof(kGridCellSig)))
    {
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG("  -> Верификация байтов пройдена (RVA 0x%X).", rva);

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_GridCell, (LPVOID*)&pOriginal_GridCell);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_CreateHook = %d", (int)status);
        return;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_EnableHook = %d", (int)status);
        return;
    }

    InterlockedExchange(&g_gridChecks, 0);
    InterlockedExchange(&g_gridOutside, 0);
    InterlockedExchange(&g_gridOutsideLogged, 0);
    g_physicsMonitorInitialized = true;
    DEEP_SCAN_LOG("  -> Хук коллизионной сетки установлен. Монитор Физики активен.");
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownPhysicsMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownPhysicsMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Физики...");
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
    DEEP_SCAN_LOG("ИТОГИ ФИЗИЧЕСКОЙ СЕССИИ: проверок сетки = %d, позиций вне сетки = %d.",
        (int)g_gridChecks, (int)g_gridOutside);
    DEEP_SCAN_LOG("Монитор Физики отключен.");
}
/////////////////////////////////////////////////////////////////////////////