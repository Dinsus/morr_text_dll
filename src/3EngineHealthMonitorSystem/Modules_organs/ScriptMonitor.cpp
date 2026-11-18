// src/3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.h"
#include "MinHook.h"

// Фаза 4.4: хук интерпретатора скриптового VM движка.
// Карта адресов — docs/health-engine/04-engine-map.md.
// Один вызов = выполнение одного скрипт-рана (цикл интерпретации внутри).
// Имя скрипта во ВСЕХ трёх версиях: (const char*)*(this + 16) — подтверждено
// sprintf("%s->%s", (const char*)(v13 + 16), ...) в декомпиляции 1.2.0722 и 1.6.1820.

// Сигнатуры (24 байта, начало функции):
// 1.2.0722: 55 8b ec 83 e4 f8 6a ff 68 d9 7b 71 00 64 a1 00 00 00 00 50 64 89 25 00
// 1.3.1029: 55 8b ec 83 e4 f8 6a ff 68 d9 44 72 00 64 a1 00 00 00 00 50 64 89 25 00
// 1.6.1820: 51 53 8b d9 b9 78 b4 7c 00 e8 d2 76 fd ff 89 44 24 04 8b 43 08 c1 e8 03
static const unsigned char kScriptInterpSigM[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF, 0x68, 0xD9,
    0x7B, 0x71, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50,
    0x64, 0x89, 0x25, 0x00
};
static const unsigned char kScriptInterpSigMT[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x6A, 0xFF, 0x68, 0xD9,
    0x44, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50,
    0x64, 0x89, 0x25, 0x00
};
static const unsigned char kScriptInterpSigMTB[24] = {
    0x51, 0x53, 0x8B, 0xD9, 0xB9, 0x78, 0xB4, 0x7C, 0x00, 0xE8,
    0xD2, 0x76, 0xFD, 0xFF, 0x89, 0x44, 0x24, 0x04, 0x8B, 0x43,
    0x08, 0xC1, 0xE8, 0x03
};

// 1.6.1820: int __thiscall(void* this) БЕЗ стековых аргументов (retn 0; коллеры 0x40FC60 и 0x4FDAE5 вызывают без push).
// 1.2.0722/1.3.1029: int __thiscall(void* this, int a2, int a3, int a4, int a5) — 4 стековых аргумента.
typedef int(__fastcall* SCRIPT_INTERP_T)(void* self, void* edxUnused, int a2, int a3, int a4, int a5);
// ФИКС 4.4b: для 1.6 вызов БЕЗ стековых аргументов — лишние push разъезжали стек на 16 байт и роняли игру на первом скрипт-ране (загрузка сейва).
typedef int(__fastcall* SCRIPT_INTERP_BARE_T)(void* self, void* edxUnused);
static SCRIPT_INTERP_T pOriginal_ScriptInterp = NULL;

static volatile bool g_scriptMonitorInitialized = false;
static volatile bool g_inScriptDetour = false; // НЕ __declspec(thread)! (урок 1.2g)
static volatile LONG g_scriptCalls = 0;   // всего скрипт-ранов
static volatile LONG g_scriptSlow = 0;    // > kScriptSlowMs
static volatile LONG g_scriptHangs = 0;   // > kScriptMaxMs (подозрение на вечный цикл)
static volatile LONG g_scriptLogged = 0;  // детальных логов выдано
static LARGE_INTEGER g_qpcFreq;
static volatile bool g_qpcReady = false;

static const LONG kScriptLogLimit = 50;      // первые N вызовов логируются детально
static const LONG kScriptSlowLogLimit = 100; // лимит логов медленных скриптов
static const LONG kScriptHangLogLimit = 20;  // лимит логов зависаний
static const DWORD kScriptSlowMs = 100;      // «медленный» скрипт
static const DWORD kScriptMaxMs = 3000;      // «подозрение на бесконечный цикл»

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static const unsigned char* ScriptInterpSigForVersion(DWORD* rvaOut)
{
    switch (mw_version)
    {
    case MW_MORROWIND: *rvaOut = 0x0F8B40; return kScriptInterpSigM;   // VA 0x4F8B40
    case MW_TRIBUNAL:  *rvaOut = 0x0FD420; return kScriptInterpSigMT;  // VA 0x4FD420
    case MW_BLOODMOON: *rvaOut = 0x0FDB00; return kScriptInterpSigMTB; // VA 0x4FDB00
    default: *rvaOut = 0; return NULL;
    }
}

// Безопасное чтение имени скрипта (this + 16). Только при срабатывании таймера — не горячий путь.
static void ReadScriptNameSafe(void* self, char* out, size_t outSize)
{
    if (out == NULL || outSize == 0) return;
    out[0] = '\0';
    if (self == NULL) return;

    // ИМЯ СКРИПТА - ИНЛАЙН-БУФЕР ВНУТРИ СТРУКТУРЫ СКРИПТА, НЕ УКАЗАТЕЛЬ В СЛОТЕ!
    //   1.2.0722 / 1.3.1029: имя на (char*)this + 16  (sprintf "%s->%s", (const char*)this + 16)
    //   1.6.1820:             имя на (char*)this + 4   (ошибки "...in script %s": this + 4)
    // Разыменовывать слот НЕЛЬЗЯ: там лежат первые 4 байта строки, а не адрес
    // (в дампе 11232 слот this+16 содержал ASCII "alum" = 0x6C756D61).
    size_t nameOffset = (mw_version == MW_BLOODMOON) ? 4 : 16;
    const char* src = (const char*)((char*)self + nameOffset);

    __try
    {
        for (size_t i = 0; i + 1 < outSize; ++i)
        {
            out[i] = src[i];
            if (src[i] == '\0') return;
        }
        out[outSize - 1] = '\0';
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        out[0] = '\0';
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptInterp
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_ScriptInterp(void* self, void* edxUnused, int a2, int a3, int a4, int a5)
{
    if (g_inScriptDetour)
    {
        // Вложенный вызов (скрипт запустил другой скрипт): измеряет внешний вызов.
        if (pOriginal_ScriptInterp)
        {
            if (mw_version == MW_BLOODMOON) return ((SCRIPT_INTERP_BARE_T)pOriginal_ScriptInterp)(self, NULL);
            return pOriginal_ScriptInterp(self, NULL, a2, a3, a4, a5);
        }
        return 0;
    }
    g_inScriptDetour = true;

    LONG callNo = InterlockedIncrement(&g_scriptCalls);
    LARGE_INTEGER t0, t1;
    t0.QuadPart = 0;
    t1.QuadPart = 0;
    if (g_qpcReady)
    {
        QueryPerformanceCounter(&t0);
    }

    int result = 0;
    if (pOriginal_ScriptInterp)
    {
        if (mw_version == MW_BLOODMOON) result = ((SCRIPT_INTERP_BARE_T)pOriginal_ScriptInterp)(self, NULL);
        else result = pOriginal_ScriptInterp(self, NULL, a2, a3, a4, a5);
    }

    if (g_qpcReady)
    {
        QueryPerformanceCounter(&t1);
    }

    if (g_qpcReady && t0.QuadPart != 0)
    {
        DWORD ms = (DWORD)(((t1.QuadPart - t0.QuadPart) * 1000) / g_qpcFreq.QuadPart);

        if (ms >= kScriptMaxMs)
        {
            LONG hangs = InterlockedIncrement(&g_scriptHangs);
            if (hangs <= kScriptHangLogLimit)
            {
                char nameBuf[64];
                ReadScriptNameSafe(self, nameBuf, sizeof(nameBuf));
                DEEP_SCAN_LOG("!!! ПОДОЗРЕНИЕ НА БЕСКОНЕЧНЫЙ ЦИКЛ: скрипт \"%s\" выполняется %u мс (> %u)!",
                    nameBuf[0] ? nameBuf : "(имя недоступно)", ms, (unsigned)kScriptMaxMs);
            }
        }
        else if (ms >= kScriptSlowMs)
        {
            LONG slow = InterlockedIncrement(&g_scriptSlow);
            if (slow <= kScriptSlowLogLimit)
            {
                char nameBuf[64];
                ReadScriptNameSafe(self, nameBuf, sizeof(nameBuf));
                DEEP_SCAN_LOG("Медленный скрипт: \"%s\" — %u мс (> %u).",
                    nameBuf[0] ? nameBuf : "(имя недоступно)", ms, (unsigned)kScriptSlowMs);
            }
        }
        else if (callNo <= kScriptLogLimit)
        {
            InterlockedIncrement(&g_scriptLogged);
            char nameBuf[64];
            ReadScriptNameSafe(self, nameBuf, sizeof(nameBuf));
            DEEP_SCAN_LOG("Скрипт \"%s\" выполнен за %u мс (вызов %d).",
                nameBuf[0] ? nameBuf : "(имя недоступно)", ms, (int)callNo);
        }
    }

    g_inScriptDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitScriptMonitor
/////////////////////////////////////////////////////////////////////////////
void InitScriptMonitor()
{
    DEEP_SCAN_LOG("Инициализация Монитора Скриптов...");
    if (g_scriptMonitorInitialized || pOriginal_ScriptInterp != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    DWORD rva = 0;
    const unsigned char* sig = ScriptInterpSigForVersion(&rva);
    if (rva == 0 || sig == NULL)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук не установлен.", (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, sig, 24))
    {
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG("  -> Верификация байтов пройдена (RVA 0x%X).", rva);

    if (QueryPerformanceFrequency(&g_qpcFreq) && g_qpcFreq.QuadPart != 0)
    {
        g_qpcReady = true;
    }

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_ScriptInterp, (LPVOID*)&pOriginal_ScriptInterp);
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

    InterlockedExchange(&g_scriptCalls, 0);
    InterlockedExchange(&g_scriptSlow, 0);
    InterlockedExchange(&g_scriptHangs, 0);
    InterlockedExchange(&g_scriptLogged, 0);
    g_scriptMonitorInitialized = true;
    DEEP_SCAN_LOG("  -> Хук интерпретатора VM установлен. Монитор Скриптов активен (порог медленных %u мс, зависание %u мс).",
        (unsigned)kScriptSlowMs, (unsigned)kScriptMaxMs);
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownScriptMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownScriptMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Скриптов...");
    if (g_scriptMonitorInitialized && pOriginal_ScriptInterp != NULL)
    {
        DWORD rva = 0;
        ScriptInterpSigForVersion(&rva);
        if (rva != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_ScriptInterp = NULL;
        g_scriptMonitorInitialized = false;
    }
    DEEP_SCAN_LOG("ИТОГИ СКРИПТОВОЙ СЕССИИ: вызовов = %d, медленных (>%u мс) = %d, подозрений на зависание = %d, детальных логов = %d.",
        (int)g_scriptCalls, (unsigned)kScriptSlowMs, (int)g_scriptSlow, (int)g_scriptHangs, (int)g_scriptLogged);
    DEEP_SCAN_LOG("Монитор Скриптов отключен.");
}
/////////////////////////////////////////////////////////////////////////////
