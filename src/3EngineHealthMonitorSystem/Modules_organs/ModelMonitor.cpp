// src/3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h"
#include "MinHook.h"

// Фаза 4.2: хук NIF-валидатора движка (проверка заголовка .nif).
// Карта адресов — docs/health-engine/04-engine-map.md (IDA, 3 exe).
// Сигнатура (28 байт, общая для 1.2.0722 / 1.3.1029 / 1.6.1820):
//   81 ec a8 00 00 00 53 55 56 57 8d 44 24 38 89 4c 24 10 8b 49 58 68 80 00 00 00 50
static const unsigned char kNifValidateSig[27] = {
    0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57,
    0x8D, 0x44, 0x24, 0x38, 0x89, 0x4C, 0x24, 0x10, 0x8B, 0x49,
    0x58, 0x68, 0x80, 0x00, 0x00, 0x00, 0x50
};

// int __thiscall sub_XXXXXX(int this) — возвращает 1 (валидно) или 0 (ошибка).
// this+4 = версия NIF (int), this+88 = поток (не трогаем).
typedef char(__fastcall* NIF_VALIDATE_T)(void* self, void* edxUnused);
static NIF_VALIDATE_T pOriginal_NifValidate = NULL;

static volatile bool g_nifMonitorInitialized = false;
static volatile bool g_inNifDetour = false;
static volatile LONG g_nifCalls = 0;        // всего проверок
static volatile LONG g_nifFailed = 0;       // валидация не прошла
static volatile LONG g_nifLogged = 0;       // детальных логов выдано
static const LONG kModelLogLimit = 100;     // лимит детальных логов
static const LONG kModelErrLogLimit = 50;   // лимит логов ошибок

// Побайтовая сверка: патчим/хукаем ТОЛЬКО подтверждённый код (правило проекта).
static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

// RVA валидатора по версии движка (из 04-engine-map.md).
static DWORD NifValidateRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2AE290;  // 1.2.0722 (VA 0x6AE290 - base 0x400000)
    case MW_TRIBUNAL:  return 0x2BAA60;  // 1.3.1029 (VA 0x6BAA60 - base 0x400000)
    case MW_BLOODMOON: return 0x2C3790;  // 1.6.1820 (VA 0x6C3790 - base 0x400000)
    default: return 0;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_NifValidate
/////////////////////////////////////////////////////////////////////////////
static char __fastcall Detour_NifValidate(void* self, void* edxUnused)
{
    if (g_inNifDetour)
    {
        // Вложенный вызов (наш лог попал в рекурсию) — прозрачно пропускаем.
        if (pOriginal_NifValidate) return pOriginal_NifValidate(self, NULL);
        return 0;
    }
    g_inNifDetour = true;

    LONG callNo = InterlockedIncrement(&g_nifCalls);
    int nifVersion = (self != NULL) ? *(int*)((char*)self + 4) : -1;
    if (callNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_nifLogged);
        DEEP_SCAN_LOG("Проверка NIF-заголовка: версия %d (вызов %d)", nifVersion, (int)callNo);
    }

    char result = 0;
    if (pOriginal_NifValidate)
    {
        result = pOriginal_NifValidate(self, NULL);
    }

    if (result == 0)
    {
        LONG failed = InterlockedIncrement(&g_nifFailed);
        if (failed <= kModelErrLogLimit)
        {
            DEEP_SCAN_LOG("  -> ОШИБКА: NIF не прошёл валидацию движка (версия %d)!", nifVersion);
        }
    }

    g_inNifDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitModelMonitor
/////////////////////////////////////////////////////////////////////////////
void InitModelMonitor()
{
    DEEP_SCAN_LOG("Инициализация Монитора Моделей...");
    if (g_nifMonitorInitialized)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }
    if (pOriginal_NifValidate != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    DWORD rva = NifValidateRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук не установлен.", (int)mw_version);
        return;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, kNifValidateSig, sizeof(kNifValidateSig)))
    {
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", (void*)fn, rva);
        return;
    }
    DEEP_SCAN_LOG("  -> Верификация байтов пройдена (RVA 0x%X).", rva);

    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_NifValidate, (LPVOID*)&pOriginal_NifValidate);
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

    InterlockedExchange(&g_nifCalls, 0);
    InterlockedExchange(&g_nifFailed, 0);
    InterlockedExchange(&g_nifLogged, 0);
    g_nifMonitorInitialized = true;
    DEEP_SCAN_LOG("  -> Хук NIF-валидатора установлен. Монитор Моделей активен.");
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownModelMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownModelMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Моделей...");
    if (g_nifMonitorInitialized && pOriginal_NifValidate != NULL)
    {
        DWORD rva = NifValidateRva();
        if (rva != 0)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_NifValidate = NULL;
        g_nifMonitorInitialized = false;
    }
    DEEP_SCAN_LOG("ИТОГИ МОДЕЛЬНОЙ СЕССИИ: NIF-проверок = %d, ошибок валидации = %d, детальных логов = %d.",
        (int)g_nifCalls, (int)g_nifFailed, (int)g_nifLogged);
    DEEP_SCAN_LOG("Монитор Моделей отключен.");
}
/////////////////////////////////////////////////////////////////////////////