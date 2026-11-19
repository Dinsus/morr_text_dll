// src/3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.h"
#include "MinHook.h"

// Фаза 4.4e: хук ТИКА скрипт-машины (а не входа интерпретатора).
// Карта адресов - docs/health-engine/04-engine-map.md.
//
// ИСТОРИЯ (крахи 4.4-4.4d на загрузке сейва, MTB 1.6.1820):
//  4.4a/b: хук входа interp 0x4FDB00 с 4 лишними push -> разъезд стека (retn 0). ФИКС: bare-вызов.
//  4.4c: имя скрипта читалось как указатель слота this+16, а там ИНЛАЙН-буфер имени
//        (в дампе 11232 слот содержал ASCII "alum" = 0x6C756D61) -> AV. ФИКС: инлайн-чтение.
//  4.4d: LogAngel -> OutputDebugStringA -> RaiseException(0x40010006) в потоке загрузки
//        без SEH убивал процесс. ФИКС: OutputDebugStringA убран из логгера.
//  4.4e: даже ГОЛЫЙ прокси-детур на входе interp валил игру в call sub_47E720 цикла
//        0x40FC40 (дампы 16928/24508: eip=0x40FC6A, esp=0x1B0004, 0xC0000409; вторичные
//        дампы: eip=0x1B0004 - прыжок в стек). Патч САМОЙ горячей функции VM небезопасен.
// РЕШЕНИЕ 4.4e: хук перенесён НА ВХОД ФУНКЦИИ-ТИКА sub_40FC40 (VA 0x40FC40, RVA 0xFC40):
//  - интерпретатор НЕ патчится вообще (никакого трамплина на горячем коде);
//  - вызывается в разы реже (4 коллера за кадр: 0x419AC4/0x4C601D/0x5FB11A/0x5FE929);
//  - замеряется ЦЕЛЫЙ прогон (тик) скрипт-машины - ровно то, что нужно для
//    детекции зависаний скриптов (цель 4.4 «бесконечные циклы»).
// this = dword_7C67DC (глобальный объект скрипт-машины); имя конкретного скрипта из
// тика не достать - логируем сам тик (без имени).
// В 1.2.0722/1.3.1029 хук ставится на ВХОДЕ функции-тика (SEH-функции) - HealthEngine2 C.1/C.2:
//   1.2.0722 = sub_40F5E0 (VA 0x40F5E0, RVA 0xF5E0)
//   1.3.1029 = sub_40F5F0 (VA 0x40F5F0, RVA 0xF5F0)
// Прологи обеих начинаются с mov eax, fs:[0] (64 A1 00 00 00 00) - MinHook перенесёт
// 6 байт в трамплин, SEH-каркас строится дальше как обычно. Адреса валидированы
// (docs/health-engine2/01-feature-map.md, параграф 2).

// Сигнатура входа sub_40FC40 (1.6.1820, 17 байт; первый байт A1 = mov eax,moffs32):
//   8b 05 e0 67 7c 00 53 8b d9 8b 08 56 8b 71 2c 57 8b ce
static const unsigned char kScriptTickSigMTB[17] = {
    0xA1, 0xE0, 0x67, 0x7C, 0x00, 0x53, 0x8B,
    0xD9, 0x8B, 0x08, 0x56, 0x8B, 0x71, 0x2C, 0x57, 0x8B, 0xCE
};

// Сигнатуры входа тика 1.2.0722 / 1.3.1029 (27 байт каждая; различаются только
// адресом SEH-хэндлера - маски VerifyEngineBytes не поддерживает, сигнатуры точные):
//   1.2.0722: 64 a1 00 00 00 00 6a ff 68 40 29 71 00 50 64 89 25 00 00 00 00 83 ec 08 56 8b f1
//   1.3.1029: 64 a1 00 00 00 00 6a ff 68 f0 f1 71 00 50 64 89 25 00 00 00 00 83 ec 08 56 8b f1
static const unsigned char kScriptTickSigM[27] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68,
    0x40, 0x29, 0x71, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
    0x00, 0x00, 0x00, 0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1
};
static const unsigned char kScriptTickSigMT[27] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68,
    0xF0, 0xF1, 0x71, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
    0x00, 0x00, 0x00, 0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1
};

// int __thiscall sub_40FC40(void* this) - БЕЗ стековых аргументов (коллеры: mov ecx, dword_7C67DC; call).
typedef int(__fastcall* SCRIPT_TICK_T)(void* self, void* edxUnused);
static SCRIPT_TICK_T pOriginal_ScriptTick = NULL;

static volatile bool g_scriptMonitorInitialized = false;
static volatile bool g_inScriptDetour = false; // НЕ __declspec(thread)! (урок 1.2g)
static volatile LONG g_scriptCalls = 0;   // всего тиков скрипт-машины
static volatile LONG g_scriptSlow = 0;    // > kScriptSlowMs
static volatile LONG g_scriptHangs = 0;   // > kScriptMaxMs (подозрение на вечный цикл)
static volatile LONG g_scriptLogged = 0;  // детальных логов выдано
static LARGE_INTEGER g_qpcFreq;
static volatile bool g_qpcReady = false;

static const LONG kScriptLogLimit = 50;      // первые N тиков логируются детально
static const LONG kScriptSlowLogLimit = 100; // лимит логов медленных тиков
static const LONG kScriptHangLogLimit = 20;  // лимит логов зависаний
static const DWORD kScriptSlowMs = 100;      // «медленный» тик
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

static void ScriptTickRvaAndSig(DWORD* rvaOut, const unsigned char** sigOut, size_t* sigLenOut)
{
    *rvaOut = 0;
    *sigOut = NULL;
    *sigLenOut = 0;
    switch (mw_version)
    {
    case MW_BLOODMOON:
        *rvaOut = 0x000FC40;          // VA 0x40FC40
        *sigOut = kScriptTickSigMTB;
        *sigLenOut = sizeof(kScriptTickSigMTB);
        break;
    case MW_MORROWIND:                 // 1.2.0722, вход функции-тика (HealthEngine2 C.1)
        *rvaOut = 0x000F5E0;           // VA 0x40F5E0
        *sigOut = kScriptTickSigM;
        *sigLenOut = sizeof(kScriptTickSigM);
        break;
    case MW_TRIBUNAL:                  // 1.3.1029, вход функции-тика (HealthEngine2 C.2)
        *rvaOut = 0x000F5F0;           // VA 0x40F5F0
        *sigOut = kScriptTickSigMT;
        *sigLenOut = sizeof(kScriptTickSigMT);
        break;
    default:
        break;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptTick
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_ScriptTick(void* self, void* edxUnused)
{
    if (g_inScriptDetour)
    {
        // Вложенный тик (скрипт-машина пере-вошла в себя): измеряет внешний тик.
        if (pOriginal_ScriptTick) return pOriginal_ScriptTick(self, NULL);
        return 0;
    }
    g_inScriptDetour = true;

    LONG tickNo = InterlockedIncrement(&g_scriptCalls);
    LARGE_INTEGER t0, t1;
    t0.QuadPart = 0;
    t1.QuadPart = 0;
    if (g_qpcReady)
    {
        QueryPerformanceCounter(&t0);
    }

    int result = 0;
    if (pOriginal_ScriptTick)
    {
        result = pOriginal_ScriptTick(self, NULL);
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
                DEEP_SCAN_LOG("!!! ПОДОЗРЕНИЕ НА ЗАВИСАНИЕ СКРИПТА: тик скрипт-машины занял %u мс (> %u)!",
                    ms, (unsigned)kScriptMaxMs);
            }
        }
        else if (ms >= kScriptSlowMs)
        {
            LONG slow = InterlockedIncrement(&g_scriptSlow);
            if (slow <= kScriptSlowLogLimit)
            {
                DEEP_SCAN_LOG("Медленный тик скрипт-машины: %u мс (> %u).",
                    ms, (unsigned)kScriptSlowMs);
            }
        }
        else if (tickNo <= kScriptLogLimit)
        {
            InterlockedIncrement(&g_scriptLogged);
            DEEP_SCAN_LOG("Тик скрипт-машины выполнен за %u мс (тик %d).",
                ms, (int)tickNo);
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
    if (g_scriptMonitorInitialized || pOriginal_ScriptTick != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    DWORD rva = 0;
    const unsigned char* sig = NULL;
    size_t sigLen = 0;
    ScriptTickRvaAndSig(&rva, &sig, &sigLen);
    if (rva == 0 || sig == NULL)
    {
        DEEP_SCAN_LOG("  -> В этой версии движка (mw_version=%d) надёжная точка хука скрипт-машины не валидирована: монитор отключён.", (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, sig, sigLen))
    {
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG("  -> Верификация байтов пройдена (RVA 0x%X).", rva);

    if (QueryPerformanceFrequency(&g_qpcFreq) && g_qpcFreq.QuadPart != 0)
    {
        g_qpcReady = true;
    }

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_ScriptTick, (LPVOID*)&pOriginal_ScriptTick);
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
    DEEP_SCAN_LOG("  -> Хук тика скрипт-машины установлен. Монитор Скриптов активен (порог медленных %u мс, зависание %u мс).",
        (unsigned)kScriptSlowMs, (unsigned)kScriptMaxMs);
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownScriptMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownScriptMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Скриптов...");
    if (g_scriptMonitorInitialized && pOriginal_ScriptTick != NULL)
    {
        DWORD rva = 0;
        const unsigned char* sig = NULL;
        size_t sigLen = 0;
        ScriptTickRvaAndSig(&rva, &sig, &sigLen);
        if (rva != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_ScriptTick = NULL;
        g_scriptMonitorInitialized = false;
    }
    DEEP_SCAN_LOG("ИТОГИ СКРИПТОВОЙ СЕССИИ: тиков = %d, медленных (>%u мс) = %d, подозрений на зависание = %d, детальных логов = %d.",
        (int)g_scriptCalls, (unsigned)kScriptSlowMs, (int)g_scriptSlow, (int)g_scriptHangs, (int)g_scriptLogged);
    DEEP_SCAN_LOG("Монитор Скриптов отключен.");
}
/////////////////////////////////////////////////////////////////////////////
