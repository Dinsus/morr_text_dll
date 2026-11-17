// src/3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h"
#include "MinHook.h"

// Фаза 4.3: хук DDS-парсера движка (заголовок .dds: 'DDS ', флаги, FourCC).
// Карта адресов — docs/health-engine/04-engine-map.md.
// Сигнатура (32 байта, общая для 1.2.0722 / 1.3.1029 / 1.6.1820):
//   81 ec c4 00 00 00 53 8b d9 55 56 8d 6b 04 57 6a 06 8d 4c 24 20 c7 45 00 00 00 00 00 c7 43 08 00
static const unsigned char kDdsParseSig[32] = {
    0x81, 0xEC, 0xC4, 0x00, 0x00, 0x00, 0x53, 0x8B, 0xD9, 0x55,
    0x56, 0x8D, 0x6B, 0x04, 0x57, 0x6A, 0x06, 0x8D, 0x4C, 0x24,
    0x20, 0xC7, 0x45, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC7, 0x43,
    0x08, 0x00
};

// char __thiscall sub_XXXXXX(void* this, int a2, void* a3, void* a4, int a5, BYTE* a6)
// this=ECX, a2..a6 на стеке. Возврат 1 = валидно.
// ПОСЛЕ вызова: *a3 = ширина, *a4 = высота (из this+2 / this+1).
// (thiscall в typedef нельзя — эмулируем fastcall: self=ECX, edxUnused=EDX, остальное на стеке.)
typedef char(__fastcall* DDS_PARSE_T)(void* self, void* edxUnused, int a2, void* a3, void* a4, int a5, unsigned char* a6);
static DDS_PARSE_T pOriginal_DdsParse = NULL;

static volatile bool g_textureMonitorInitialized = false;
static volatile bool g_inDdsDetour = false;
static volatile LONG g_ddsCalls = 0;        // всего проверок
static volatile LONG g_ddsFailed = 0;       // валидация не прошла
static volatile LONG g_ddsLogged = 0;       // детальных логов выдано
static const LONG kTextureLogLimit = 100;   // лимит детальных логов
static const LONG kTextureErrLogLimit = 50; // лимит логов ошибок

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static DWORD DdsParseRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2F2670;  // 1.2.0722 (VA 0x6F2670)
    case MW_TRIBUNAL:  return 0x2FEF90;  // 1.3.1029 (VA 0x6FEF90)
    case MW_BLOODMOON: return 0x307C10;  // 1.6.1820 (VA 0x707C10)
    default: return 0;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_DdsParse
/////////////////////////////////////////////////////////////////////////////
static char __fastcall Detour_DdsParse(void* self, void* edxUnused, int a2, void* a3, void* a4, int a5, unsigned char* a6)
{
    if (g_inDdsDetour)
    {
        if (pOriginal_DdsParse) return pOriginal_DdsParse(self, NULL, a2, a3, a4, a5, a6);
        return 0;
    }
    g_inDdsDetour = true;

    LONG callNo = InterlockedIncrement(&g_ddsCalls);
    char result = 0;
    if (pOriginal_DdsParse)
    {
        result = pOriginal_DdsParse(self, NULL, a2, a3, a4, a5, a6);
    }

    if (result == 1 && callNo <= kTextureLogLimit)
    {
        InterlockedIncrement(&g_ddsLogged);
        DEEP_SCAN_LOG("DDS-проверка: OK, ширина %d, высота %d (вызов %d)",
            (a3 != NULL) ? *(int*)a3 : -1,
            (a4 != NULL) ? *(int*)a4 : -1,
            (int)callNo);
    }
    else if (result == 0)
    {
        LONG failed = InterlockedIncrement(&g_ddsFailed);
        if (failed <= kTextureErrLogLimit)
        {
            DEEP_SCAN_LOG("  -> ОШИБКА: DDS не прошёл валидацию движка (вызов %d)!", (int)callNo);
        }
    }

    g_inDdsDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitTextureMonitor
/////////////////////////////////////////////////////////////////////////////
void InitTextureMonitor()
{
    DEEP_SCAN_LOG("Инициализация Монитора Текстур...");
    if (g_textureMonitorInitialized || pOriginal_DdsParse != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    DWORD rva = DdsParseRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук не установлен.", (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, kDdsParseSig, sizeof(kDdsParseSig)))
    {
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG("  -> Верификация байтов пройдена (RVA 0x%X).", rva);

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_DdsParse, (LPVOID*)&pOriginal_DdsParse);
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

    InterlockedExchange(&g_ddsCalls, 0);
    InterlockedExchange(&g_ddsFailed, 0);
    InterlockedExchange(&g_ddsLogged, 0);
    g_textureMonitorInitialized = true;
    DEEP_SCAN_LOG("  -> Хук DDS-парсера установлен. Монитор Текстур активен.");
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownTextureMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownTextureMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Текстур...");
    if (g_textureMonitorInitialized && pOriginal_DdsParse != NULL)
    {
        DWORD rva = DdsParseRva();
        if (rva != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_DdsParse = NULL;
        g_textureMonitorInitialized = false;
    }
    DEEP_SCAN_LOG("ИТОГИ ТЕКСТУРНОЙ СЕССИИ: DDS-проверок = %d, ошибок валидации = %d, детальных логов = %d.",
        (int)g_ddsCalls, (int)g_ddsFailed, (int)g_ddsLogged);
    DEEP_SCAN_LOG("Монитор Текстур отключен.");
}
/////////////////////////////////////////////////////////////////////////////