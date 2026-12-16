// src/3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h"
#include "MinHook.h"

// Фаза 4.2: хук NIF-валидатора движка (проверка заголовка .nif).
// G.2 (HealthEngine3 §5.5): добавлены два хука цепочки загрузки моделей:
//   A. «получить модель по имени» (менеджер моделей, кэш-поиск) — запросы + имена;
//   B. «создать объект модели» (фактическая загрузка .nif) — загрузки + полный путь.
// Карта адресов (IDA, 4 exe; VA = ea, RVA = VA - 0x400000):
//   A: M sub_4E68D0 (RVA 0x0E68D0) / MT sub_4E8BC0 (0x0E8BC0) / MT14 sub_4EB2F0 (0x0EB2F0) / MB sub_4EE0A0 (0x0EE0A0)
//   B: M sub_4E5F30 (RVA 0x0E5F30) / MT sub_4E8200 (0x0E8200) / MT14 sub_4EA930 (0x0EA930) / MB sub_4ED6C0 (0x0ED6C0)
//   C (валидатор, старый хук): M 0x2AE290 / MT 0x2BAA60 / MT14 0x2BD250 / MB 0x2C3790
//   D (выгрузка модели, G.4 слепые зоны): M 0x0EA290 / MT 0x0EC780 / MT14 0x0EEE10 / MB 0x0F1BB0
//   E (освобождение модели, G.4): M 0x0E4270 / MT 0x0E6540 / MT14 0x0E8A60 / MB 0x0EBA00

// Сигнатура валидатора (27 байт, общая для четырёх версий):
//   81 ec a8 00 00 00 53 55 56 57 8d 44 24 38 89 4c 24 10 8b 49 58 68 80 00 00 00 50
static const unsigned char kNifValidateSig[27] = {
    0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57,
    0x8D, 0x44, 0x24, 0x38, 0x89, 0x4C, 0x24, 0x10, 0x8B, 0x49,
    0x58, 0x68, 0x80, 0x00, 0x00, 0x00, 0x50
};

// G.2: сигнатуры (16 байт, SEH-прологи, rel32-обработчик различается по версиям).
static const unsigned char kGetModelSigM[16]  = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x3B,0x77,0x71,0x00,0x50,0x64,0x89 };
static const unsigned char kGetModelSigMT[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x3B,0x40,0x72,0x00,0x50,0x64,0x89 };
// 1.4.1313: тот же пролог, SEH 0x726EBB
static const unsigned char kGetModelSigMT14[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xBB,0x6E,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kGetModelSigMB[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xAB,0xD4,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kCreateModelSigM[16]  = { 0x6A,0xFF,0x68,0xE5,0x76,0x71,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kCreateModelSigMT[16] = { 0x6A,0xFF,0x68,0xE5,0x3F,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
// 1.4.1313: тот же пролог, SEH 0x726E65
static const unsigned char kCreateModelSigMT14[16] = { 0x6A,0xFF,0x68,0x65,0x6E,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kCreateModelSigMB[16] = { 0x6A,0xFF,0x68,0x55,0xD4,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };

// G.4 (слепые зоны): сигнатура удаления модели из хэш-мапы (16 байт, общая для трёх версий).
// sub_XXXXXX(this=хэш-мапа, key=имя модели) — remove; в бинаре ДВЕ копии (модель-менеджер + др. мапа).
static const unsigned char kRemoveModelSig[16] = {
    0x53, 0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x56, 0x57,
    0x8B, 0xF1, 0x8B, 0x06, 0x55, 0xFF, 0x50, 0x04
};

// G.4 (слепые зоны): сигнатура освобождения геометрии модели (24 байта, общая для трёх версий).
// sub_XXXXXX(this=запись модели в хэш-мапе) — релиз субресурса при смене клетки.
static const unsigned char kModelReleaseSig[24] = {
    0x8B, 0x41, 0x44, 0x85, 0xC0, 0x74, 0x21, 0x83,
    0x38, 0x02, 0x74, 0x08, 0x8B, 0x40, 0x04, 0x85,
    0xC0, 0x75, 0xF4, 0xC3, 0x85, 0xC0, 0x74, 0x10
};

// int __thiscall sub_XXXXXX(int this, char* name) — менеджер моделей: кэш-поиск по имени,
// при промахе вызывает создателя модели. Возвращает модель (int).
typedef int(__fastcall* GET_MODEL_T)(void* self, void* edxUnused, char* name);
static GET_MODEL_T pOriginal_GetModel = NULL;

// const char** __thiscall sub_XXXXXX(const char** this, char* name) — создатель объекта
// модели: strdup имени, проверка файла, fallback на Marker_Error.NIF. Возвращает this.
typedef const char** (__fastcall* CREATE_MODEL_T)(void* self, void* edxUnused, char* name);
static CREATE_MODEL_T pOriginal_CreateModel = NULL;

// int __thiscall sub_XXXXXX(int this) — валидатор NIF. this+4 = версия.
typedef char(__fastcall* NIF_VALIDATE_T)(void* self, void* edxUnused);
static NIF_VALIDATE_T pOriginal_NifValidate = NULL;

// char __thiscall sub_XXXXXX(void* hashMap, const char* key) — удаление модели из хэш-мапы
// менеджера моделей (освобождение при счётчике использования до 0). Возвращает 0/1.
typedef char(__fastcall* REMOVE_MODEL_T)(void* self, void* edxUnused, const char* key);
static REMOVE_MODEL_T pOriginal_RemoveModel = NULL;

// int __thiscall sub_XXXXXX(void* modelEntry) — освобождение геометрии модели
// (вызывается при смене клетки для каждого узла модель-хэш-мапы).
typedef int(__fastcall* MODEL_RELEASE_T)(void* self, void* edxUnused);
static MODEL_RELEASE_T pOriginal_ModelRelease = NULL;

static volatile bool g_nifMonitorInitialized = false;
static volatile bool g_inNifDetour = false;
static volatile bool g_inGetModelDetour = false;
static volatile bool g_inCreateModelDetour = false;

static volatile LONG g_nifCalls = 0;        // всего проверок валидатора
static volatile LONG g_nifFailed = 0;       // валидация не прошла
static volatile LONG g_nifLogged = 0;       // детальных логов валидатора
static volatile LONG g_modelRequests = 0;   // запросов моделей (хук A)
static volatile LONG g_modelLoads = 0;      // фактических загрузок (хук B)
static volatile LONG g_modelReqLogged = 0;  // логов запросов выдано
static volatile LONG g_modelLoadLogged = 0; // логов загрузок выдано
static const LONG kModelLogLimit = 100;     // лимит детальных логов
static const LONG kModelErrLogLimit = 50;   // лимит логов ошибок

// Каталог игры (для полных путей). Уникальное имя — защита от LTCG-слияния статиков.
static volatile bool g_inRemoveModelDetour = false;
static volatile LONG g_modelUnloads = 0;      // выгрузок моделей (хук D)
static volatile LONG g_modelUnloadLogged = 0; // логов выгрузок выдано
static volatile bool g_inModelReleaseDetour = false;
static volatile LONG g_modelGeomReleases = 0;   // выгрузок геометрии (хук E, cell change)
static volatile LONG g_modelGeomLogged = 0;

// --- G.5 (вариант A): LRU-выселение вечного кэша моделей ---
// Таблица имя -> последний тик запроса. Выселение идёт движковым remove
// (pOriginal_RemoveModel) по имени — free-колбэк хэш-мапы сам освободит узел.
typedef struct { char name[128]; volatile LONG lastTick; volatile LONG ninode; } ModelLruSlot;
#define K_MODEL_LRU_SLOTS 512
static ModelLruSlot g_modelLru[K_MODEL_LRU_SLOTS];
static volatile LONG g_lruTick = 0;
static volatile LONG g_lruEntries = 0;
static volatile LONG g_lruEvictions = 0;  // успешных remove (наша кнопка)
static volatile LONG g_lruSkips = 0;      // remove вернул 0 (записи уже нет)
static volatile LONG g_lruReleased = 0;   // релизнутых NiNode (ref==1 -> вирт. dtor)
static volatile LONG g_lruHeld = 0;       // пропущено: модель ещё держат (ref>1)
static volatile LONG g_evictCalls = 0;    // сколько раз звали выселение
static LONG g_evictEnabled = 0;           // angel.ini [DeepScanner] ModelCacheEvict
static LONG g_evictMaxPerCell = 16;       // ModelCacheMax
static LONG g_evictMinAge = 5000;         // ModelCacheMinAge (тиков с последнего запроса)

static char g_mdlGameDir[MAX_PATH] = { 0 };

// Таблица имён моделей: имя -> число упоминаний (для ТОП-10).
typedef struct { char name[128]; volatile LONG count; } ModelNameSlot;
static ModelNameSlot g_modelNames[256];

// FNV-1a хеш (без CRT) + линейное пробирование (8 шагов).
static unsigned int FnvHashName(const char* s)
{
    unsigned int h = 2166136261u;
    if (s == NULL) return h;
    while (*s)
    {
        h ^= (unsigned char)(*s);
        h *= 16777619u;
        ++s;
    }
    return h;
}

static void CountModelName(const char* name)
{
    if (name == NULL || name[0] == 0) return;
    unsigned int slot = (FnvHashName(name) >> 4) % 256;
    for (int step = 0; step < 8; ++step)
    {
        ModelNameSlot* s = &g_modelNames[slot];
        if (s->name[0] == 0)
        {
            lstrcpynA(s->name, name, 128);
            InterlockedIncrement(&s->count);
            return;
        }
        if (lstrcmpA(s->name, name) == 0)
        {
            InterlockedIncrement(&s->count);
            return;
        }
        slot = (slot + 17) % 256;
    }
}

// «Meshes\» без CRT: сравнение первых 7 символов без учёта регистра.
static bool StartsWithMeshes(const char* s)
{
    static const char m[8] = "meshes\\"; // нижний регистр: вход нормализуется к нижнему
    if (s == NULL) return false;
    for (int i = 0; i < 7; ++i)
    {
        char c = s[i];
        if (c == 0) return false;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c != m[i]) return false;
    }
    return true;
}

// Полный путь .nif по логике движка (из декомпиляции создателя модели):
//   имя с "C:" -> как есть; имя с префиксом "Meshes\" -> как есть;
//   иначе -> "Meshes\" + имя; затем <каталог игры>Data Files\<результат>.
static void BuildModelPath(char* out, size_t outSize, const char* name)
{
    if (out == NULL || outSize == 0) return;
    out[0] = 0;
    if (name == NULL || name[0] == 0) return;
    if (name[1] == ':')
    {
        lstrcpynA(out, name, (int)outSize);
        return;
    }
    char rel[256] = { 0 };
    if (StartsWithMeshes(name))
    {
        lstrcpynA(rel, name, 256);
    }
    else
    {
        lstrcpynA(rel, "Meshes\\", 256);
        lstrcatA(rel, name);
    }
    lstrcpynA(out, g_mdlGameDir, (int)outSize);
    lstrcatA(out, "Data Files\\");
    lstrcatA(out, rel);
}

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

// RVA функций по версии движка (реальные RVA = VA - 0x400000).
static DWORD NifValidateRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2AE290;  // 1.2.0722 (VA 0x6AE290)
    case MW_TRIBUNAL:  return 0x2BAA60;  // 1.3.1029 (VA 0x6BAA60)
    case MW_TRIBUNAL14: return 0x2BD250;  // 1.4.1313 (VA 0x6BD250)
    case MW_BLOODMOON: return 0x2C3790;  // 1.6.1820 (VA 0x6C3790)
    default: return 0;
    }
}

static DWORD GetModelRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x0E68D0;  // 1.2.0722 (VA 0x4E68D0)
    case MW_TRIBUNAL:  return 0x0E8BC0;  // 1.3.1029 (VA 0x4E8BC0)
    case MW_TRIBUNAL14: return 0x0EB2F0;  // 1.4.1313 (VA 0x4EB2F0)
    case MW_BLOODMOON: return 0x0EE0A0;  // 1.6.1820 (VA 0x4EE0A0)
    default: return 0;
    }
}

static DWORD CreateModelRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x0E5F30;  // 1.2.0722 (VA 0x4E5F30)
    case MW_TRIBUNAL:  return 0x0E8200;  // 1.3.1029 (VA 0x4E8200)
    case MW_TRIBUNAL14: return 0x0EA930;  // 1.4.1313 (VA 0x4EA930)
    case MW_BLOODMOON: return 0x0ED6C0;  // 1.6.1820 (VA 0x4ED6C0)
    default: return 0;
    }
}

static DWORD RemoveModelRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x0EA290;  // 1.2.0722 (VA 0x4EA290)
    case MW_TRIBUNAL:  return 0x0EC780;  // 1.3.1029 (VA 0x4EC780)
    case MW_TRIBUNAL14: return 0x0EEE10;  // 1.4.1313 (VA 0x4EEE10)
    case MW_BLOODMOON: return 0x0F1BB0;  // 1.6.1820 (VA 0x4F1BB0)
    default: return 0;
    }
}

static DWORD ModelReleaseRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x0E4270;  // 1.2.0722 (VA 0x4E4270)
    case MW_TRIBUNAL:  return 0x0E6540;  // 1.3.1029 (VA 0x4E6540)
    case MW_TRIBUNAL14: return 0x0E8A60;  // 1.4.1313 (VA 0x4E8A60)
    case MW_BLOODMOON: return 0x0EBA00;  // 1.6.1820 (VA 0x4EBA00)
    default: return 0;
    }
}

static const unsigned char* GetModelSig(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kGetModelSigM;
    case MW_TRIBUNAL:  return kGetModelSigMT;
    case MW_TRIBUNAL14: return kGetModelSigMT14;
    case MW_BLOODMOON: return kGetModelSigMB;
    default: return NULL;
    }
}

static const unsigned char* CreateModelSig(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kCreateModelSigM;
    case MW_TRIBUNAL:  return kCreateModelSigMT;
    case MW_TRIBUNAL14: return kCreateModelSigMT14;
    case MW_BLOODMOON: return kCreateModelSigMB;
    default: return NULL;
    }
}

// Установка хука с верификацией байтов (возвращает true при успехе).
static bool InstallModelHook(const char* what, DWORD rva, const unsigned char* sig, size_t sigLen,
                             void* detour, void** pOriginal)
{
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, sig, sigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (%s): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.",
            "  -> BYTE VERIFICATION ERROR (%s): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."),
            what, (void*)fn, rva);
        return false;
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, detour, (LPVOID*)pOriginal);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (%s) = %d", "  -> ERROR: MH_CreateHook (%s) = %d"), what, (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook (%s) = %d", "  -> ERROR: MH_EnableHook (%s) = %d"), what, (int)status);
        return false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук установлен: %s (RVA 0x%X).", "  -> Hook installed: %s (RVA 0x%X)."), what, rva);
    return true;
}

/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
// G.5 (вариант A4): LRU-выселение вечного кэша моделей (разгадка §2.12b).
// Вызывается из Detour_CellChangeExt (CellLoadMonitor) ПОСЛЕ смены внешней клетки.
// Мапа = ДВУСТОРОННЯЯ {table1, table2}: GetModel ищет в table1, движковый remove
// зовётся с table2. Мы выселяем из table1 (тот же vtable-класс, free-колбэк
// освобождает только ключ) и САМИ релизим NiNode по движковому паттерну
// (refcount--; == 0 -> вирт. dtor) — тогда умирают держатели и D3D-текстуры.
// Только 1.6.1820 (смещения проверены в IDA); ВКЛ ТОЛЬКО через angel.ini
// [DeepScanner] ModelCacheEvict=1.
/////////////////////////////////////////////////////////////////////////////
void ModelMonitor_EvictLRU(void)
{
    if (!g_evictEnabled) return;
    if (pOriginal_RemoveModel == NULL) return;
    if (mw_version != MW_BLOODMOON) return;   // A4: смещения выверены только для 1.6.1820
    HMODULE base = GetModuleHandleA(NULL);
    if (base == NULL) return;

    // Цепочка (MB 1.6.1820, дизасм 4F0433/4F047B): dword_7C67E0 = сцена;
    // сцена[0] = мир; мир+0x14 = двусторонняя мапа {table1, table2}.
    DWORD scene = 0, world = 0, map = 0, table1 = 0, vt1 = 0;
    __try
    {
        scene = *(DWORD*)((unsigned char*)base + 0x3C67E0); // RVA = 0x7C67E0 - 0x400000
        if (scene != 0) world = *(DWORD*)scene;
        if (world != 0) map = *(DWORD*)(world + 20);
        if (map != 0) table1 = *(DWORD*)map;
        if (table1 != 0) vt1 = *(DWORD*)table1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return;
    }
    if (scene == 0 || world == 0 || map == 0 || table1 == 0) return;
    if (vt1 < 0x400000 || vt1 > 0x760000) return;   // sanity: vtable в .rdata

    InterlockedIncrement(&g_evictCalls);
    LONG now = g_lruTick;
    LONG minAge = g_evictMinAge;
    LONG budget = g_evictMaxPerCell;
    if (budget < 1) budget = 16;

    for (int i = 0; i < K_MODEL_LRU_SLOTS && budget > 0; ++i)
    {
        ModelLruSlot* s = &g_modelLru[i];
        if (s->name[0] == 0) continue;
        if (now - s->lastTick < minAge) continue;   // свежий — не трогаем
        char removed = pOriginal_RemoveModel((void*)table1, NULL, s->name);
        if (removed != 0)
        {
            InterlockedIncrement(&g_lruEvictions);
            --budget;
            LONG ninode = InterlockedExchange(&s->ninode, 0);
            if (ninode != 0)
            {
                // Движковый паттерн релиза: refcount-- ; == 0 -> вирт. dtor (delete this).
                LONG ref = InterlockedDecrement((volatile LONG*)(ninode + 4));
                if (ref == 0)
                {
                    typedef void (__fastcall* NIDELETE_T)(void* self, void* edx, int flag);
                    NIDELETE_T dtor = *(NIDELETE_T*)ninode;
                    dtor((void*)ninode, NULL, 1);
                    InterlockedIncrement(&g_lruReleased);
                }
                else
                {
                    InterlockedIncrement(&g_lruHeld);   // модель ещё держат — не трогаем
                }
            }
        }
        else
        {
            InterlockedIncrement(&g_lruSkips);
        }
        s->name[0] = 0;                             // вычёркиваем в любом случае
        InterlockedDecrement(&g_lruEntries);
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_GetModel — запрос модели по имени (хук A).
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_GetModel(void* self, void* edxUnused, char* name)
{
    if (g_inGetModelDetour)
    {
        if (pOriginal_GetModel) return pOriginal_GetModel(self, NULL, name);
        return 0;
    }
    g_inGetModelDetour = true;

    LONG reqNo = InterlockedIncrement(&g_modelRequests);
    char safeName[160] = { 0 };
    if (name != NULL) lstrcpynA(safeName, name, 160);
    CountModelName(safeName);
    if (reqNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_modelReqLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Запрос модели #%d: \"%s\"", "Model request #%d: \"%s\""), (int)reqNo, safeName);
    }

    // G.5: LRU-отметка (имя -> тик) для выселения вечного кэша моделей.
    if (g_evictEnabled && name != NULL && name[0] != 0)
    {
        LONG tick = InterlockedIncrement(&g_lruTick);
        unsigned int lruSlot = (FnvHashName(safeName) >> 4) % K_MODEL_LRU_SLOTS;
        for (int step = 0; step < 8; ++step)
        {
            ModelLruSlot* s = &g_modelLru[lruSlot];
            if (s->name[0] == 0)
            {
                lstrcpynA(s->name, safeName, 128);
                InterlockedExchange(&s->ninode, 0);
                InterlockedExchange(&s->lastTick, tick);
                InterlockedIncrement(&g_lruEntries);
                break;
            }
            if (lstrcmpA(s->name, safeName) == 0)
            {
                InterlockedExchange(&s->lastTick, tick);
                break;
            }
            lruSlot = (lruSlot + 1) % K_MODEL_LRU_SLOTS;
        }
    }

    int result = 0;
    if (pOriginal_GetModel)
    {
        result = pOriginal_GetModel(self, NULL, name);
    }

    // G.5: запоминаем живую модель (возвращённый NiNode) для выселения.
    if (g_evictEnabled && result != 0 && safeName[0] != 0)
    {
        unsigned int lruSlot2 = (FnvHashName(safeName) >> 4) % K_MODEL_LRU_SLOTS;
        for (int step = 0; step < 8; ++step)
        {
            ModelLruSlot* s = &g_modelLru[lruSlot2];
            if (s->name[0] != 0 && lstrcmpA(s->name, safeName) == 0)
            {
                InterlockedExchange(&s->ninode, result);
                break;
            }
            lruSlot2 = (lruSlot2 + 1) % K_MODEL_LRU_SLOTS;
        }
    }

    g_inGetModelDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_CreateModel — фактическая загрузка .nif (хук B).
/////////////////////////////////////////////////////////////////////////////
static const char** __fastcall Detour_CreateModel(void* self, void* edxUnused, char* name)
{
    if (g_inCreateModelDetour)
    {
        if (pOriginal_CreateModel) return pOriginal_CreateModel(self, NULL, name);
        return NULL;
    }
    g_inCreateModelDetour = true;

    LONG loadNo = InterlockedIncrement(&g_modelLoads);
    char safeName[160] = { 0 };
    char fullPath[600] = { 0 };
    if (name != NULL) lstrcpynA(safeName, name, 160);
    BuildModelPath(fullPath, sizeof(fullPath), safeName);
    CountModelName(safeName);
    if (loadNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_modelLoadLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Загрузка модели #%d: \"%s\" -> \"%s\"", "Loading model #%d: \"%s\" -> \"%s\""), (int)loadNo, safeName, fullPath);
    }

    const char** result = NULL;
    if (pOriginal_CreateModel)
    {
        result = pOriginal_CreateModel(self, NULL, name);
    }

    g_inCreateModelDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_NifValidate — валидатор заголовка NIF (хук C, старый).
/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
// Detour_RemoveModel — выгрузка модели (хук D, G.4 слепые зоны).
/////////////////////////////////////////////////////////////////////////////
static char __fastcall Detour_RemoveModel(void* self, void* edxUnused, const char* key)
{
    if (g_inRemoveModelDetour)
    {
        if (pOriginal_RemoveModel) return pOriginal_RemoveModel(self, NULL, key);
        return 0;
    }
    g_inRemoveModelDetour = true;

    LONG unloadNo = InterlockedIncrement(&g_modelUnloads);
    char safeName[160] = { 0 };
    if (key != NULL) lstrcpynA(safeName, key, 160);
    if (unloadNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_modelUnloadLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Выгрузка модели #%d: \"%s\"", "Unloading model #%d: \"%s\""), (int)unloadNo, safeName);
    }

    char result = 0;
    if (pOriginal_RemoveModel)
    {
        result = pOriginal_RemoveModel(self, NULL, key);
    }

    g_inRemoveModelDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ModelRelease — освобождение геометрии модели (хук E, G.4 слепые зоны).
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_ModelRelease(void* self, void* edxUnused)
{
    if (g_inModelReleaseDetour)
    {
        if (pOriginal_ModelRelease) return pOriginal_ModelRelease(self, NULL);
        return 0;
    }
    g_inModelReleaseDetour = true;

    LONG relNo = InterlockedIncrement(&g_modelGeomReleases);
    if (relNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_modelGeomLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Выгрузка геометрии модели #%d (cell change).", "Model geometry release #%d (cell change)."), (int)relNo);
    }

    int result = 0;
    if (pOriginal_ModelRelease)
    {
        result = pOriginal_ModelRelease(self, NULL);
    }

    g_inModelReleaseDetour = false;
    return result;
}

static char __fastcall Detour_NifValidate(void* self, void* edxUnused)
{
    if (g_inNifDetour)
    {
        if (pOriginal_NifValidate) return pOriginal_NifValidate(self, NULL);
        return 0;
    }
    g_inNifDetour = true;

    LONG callNo = InterlockedIncrement(&g_nifCalls);
    int nifVersion = -1;
    if (self != NULL && !IsBadReadPtr((char*)self + 4, sizeof(int))) nifVersion = *(int*)((char*)self + 4);
    if (callNo <= kModelLogLimit)
    {
        InterlockedIncrement(&g_nifLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Проверка NIF-заголовка: версия %d (вызов %d)", "NIF header check: version %d (call %d)"), nifVersion, (int)callNo);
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
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: NIF не прошёл валидацию движка (версия %d)!", "  -> ERROR: NIF failed engine validation (version %d)!"), nifVersion);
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
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Моделей...", "Initializing Model Monitor..."));
    if (g_nifMonitorInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    // Каталог игры (для полных путей моделей).
    {
        char exePath[MAX_PATH] = { 0 };
        if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0)
        {
            lstrcpynA(g_mdlGameDir, exePath, MAX_PATH);
            int len = lstrlenA(g_mdlGameDir);
            while (len > 0 && g_mdlGameDir[len - 1] != '\\') --len;
            g_mdlGameDir[len] = 0;
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Каталог игры для полных путей: \"%s\".", "  -> Game directory for full paths: \"%s\"."), g_mdlGameDir);

    // G.5: конфиг LRU-выселения (по умолчанию ВЫКЛ).
    g_evictEnabled = GetPrivateProfileIntA("DeepScanner", "ModelCacheEvict", 0, ".\\Angel.ini");
    g_evictMaxPerCell = GetPrivateProfileIntA("DeepScanner", "ModelCacheMax", 16, ".\\Angel.ini");
    g_evictMinAge = GetPrivateProfileIntA("DeepScanner", "ModelCacheMinAge", 5000, ".\\Angel.ini");
    if (g_evictEnabled != 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> LRU-выселение кэша моделей (G.5): ВКЛЮЧЕНО (max=%d, age=%d).", "  -> LRU eviction of the model cache (G.5): ENABLED (max=%d, age=%d)."), (int)g_evictMaxPerCell, (int)g_evictMinAge);
    }

    bool any = false;

    DWORD rva = NifValidateRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук валидатора не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), validator hook not installed."), (int)mw_version);
    }
    else if (InstallModelHook(TEXT_RUEN("NIF-валидатор", "NIF validator"), rva, kNifValidateSig, sizeof(kNifValidateSig),
                              (void*)&Detour_NifValidate, (void**)&pOriginal_NifValidate))
    {
        any = true;
    }

    DWORD rvaA = GetModelRva();
    const unsigned char* sigA = GetModelSig();
    if (rvaA == 0 || sigA == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук запросов моделей не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), model request hook not installed."), (int)mw_version);
    }
    else if (InstallModelHook(TEXT_RUEN("запрос модели по имени", "model request by name"), rvaA, sigA, 16,
                              (void*)&Detour_GetModel, (void**)&pOriginal_GetModel))
    {
        any = true;
    }

    DWORD rvaB = CreateModelRva();
    const unsigned char* sigB = CreateModelSig();
    if (rvaB == 0 || sigB == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук загрузки моделей не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), model load hook not installed."), (int)mw_version);
    }
    else if (InstallModelHook(TEXT_RUEN("загрузка модели (.nif)", "model load (.nif)"), rvaB, sigB, 16,
                              (void*)&Detour_CreateModel, (void**)&pOriginal_CreateModel))
    {
        any = true;
    }

    DWORD rvaD = RemoveModelRva();
    if (rvaD == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук выгрузки моделей не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), model unload hook not installed."), (int)mw_version);
    }
    else if (InstallModelHook(TEXT_RUEN("выгрузка модели (remove из хэш-мапы)", "model unload (remove from hash map)"), rvaD, kRemoveModelSig, sizeof(kRemoveModelSig),
                              (void*)&Detour_RemoveModel, (void**)&pOriginal_RemoveModel))
    {
        any = true;
    }

    DWORD rvaE = ModelReleaseRva();
    if (rvaE == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук выгрузки геометрии не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), geometry release hook not installed."), (int)mw_version);
    }
    else if (InstallModelHook(TEXT_RUEN("выгрузка геометрии модели (cell change)", "model geometry release (cell change)"), rvaE, kModelReleaseSig, sizeof(kModelReleaseSig),
                              (void*)&Detour_ModelRelease, (void**)&pOriginal_ModelRelease))
    {
        any = true;
    }

    if (!any)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> НИ ОДИН хук не установлен, монитор остался неактивен.", "  -> NOT A SINGLE hook installed, monitor stayed inactive."));
        return;
    }

    InterlockedExchange(&g_nifCalls, 0);
    InterlockedExchange(&g_nifFailed, 0);
    InterlockedExchange(&g_nifLogged, 0);
    InterlockedExchange(&g_modelRequests, 0);
    InterlockedExchange(&g_modelLoads, 0);
    InterlockedExchange(&g_modelReqLogged, 0);
    InterlockedExchange(&g_modelLoadLogged, 0);
    InterlockedExchange(&g_modelUnloads, 0);
    InterlockedExchange(&g_modelUnloadLogged, 0);
    InterlockedExchange(&g_modelGeomReleases, 0);
    InterlockedExchange(&g_modelGeomLogged, 0);
    ZeroMemory(g_modelNames, sizeof(g_modelNames));
    ZeroMemory(g_modelLru, sizeof(g_modelLru));
    InterlockedExchange(&g_lruTick, 0);
    InterlockedExchange(&g_lruEntries, 0);
    InterlockedExchange(&g_lruEvictions, 0);
    InterlockedExchange(&g_lruSkips, 0);
    InterlockedExchange(&g_lruReleased, 0);
    InterlockedExchange(&g_lruHeld, 0);
    InterlockedExchange(&g_evictCalls, 0);
    g_nifMonitorInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Монитор Моделей активен.", "  -> Model Monitor active."));
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownModelMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownModelMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Моделей...", "Shutting down Model Monitor..."));
    if (g_nifMonitorInitialized)
    {
        HMODULE base = GetModuleHandleA(NULL);
        DWORD rva = NifValidateRva();
        if (rva != 0 && pOriginal_NifValidate != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
            pOriginal_NifValidate = NULL;
        }
        DWORD rvaA = GetModelRva();
        if (rvaA != 0 && pOriginal_GetModel != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaA);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
            pOriginal_GetModel = NULL;
        }
        DWORD rvaB = CreateModelRva();
        if (rvaB != 0 && pOriginal_CreateModel != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaB);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
            pOriginal_CreateModel = NULL;
        }
        DWORD rvaD = RemoveModelRva();
        if (rvaD != 0 && pOriginal_RemoveModel != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaD);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
            pOriginal_RemoveModel = NULL;
        }
        DWORD rvaE = ModelReleaseRva();
        if (rvaE != 0 && pOriginal_ModelRelease != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rvaE);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
            pOriginal_ModelRelease = NULL;
        }
        g_nifMonitorInitialized = false;
    }

    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ МОДЕЛЬНОЙ СЕССИИ: NIF-проверок = %d, ошибок валидации = %d; запросов моделей = %d, фактических загрузок = %d, выгрузок из кэша = %d, выгрузок геометрии (cell change) = %d, ЖИВЫХ МОДЕЛЕЙ = %d.",
        "MODEL SESSION SUMMARY: NIF checks = %d, validation errors = %d; model requests = %d, actual loads = %d, cache unloads = %d, geometry releases (cell change) = %d, ALIVE MODELS = %d."),
        (int)g_nifCalls, (int)g_nifFailed, (int)g_modelRequests, (int)g_modelLoads, (int)g_modelUnloads, (int)g_modelGeomReleases, (int)(g_modelLoads - g_modelUnloads));

    DEEP_SCAN_LOG(TEXT_RUEN("LRU-выселение кэша моделей (G.5): %s; вызовов = %d, выселено = %d, не найдено = %d, релизнуто NiNode = %d, пропущено (занято) = %d, записей в таблице = %d.",
        "LRU eviction of the model cache (G.5): %s; calls = %d, evicted = %d, not found = %d, NiNodes released = %d, skipped (busy) = %d, table entries = %d."),
        g_evictEnabled ? TEXT_RUEN("ВКЛЮЧЕНО", "ENABLED") : TEXT_RUEN("ВЫКЛЮЧЕНО", "DISABLED"), (int)g_evictCalls, (int)g_lruEvictions, (int)g_lruSkips, (int)g_lruReleased, (int)g_lruHeld, (int)g_lruEntries);

    // ТОП-10 имён моделей (сортировка выбором по убыванию).
    char topNames[10][128];
    LONG topCounts[10];
    ZeroMemory(topNames, sizeof(topNames));
    ZeroMemory(topCounts, sizeof(topCounts));
    for (int i = 0; i < 256; ++i)
    {
        LONG c = g_modelNames[i].count;
        if (c <= 0) continue;
        int pos = -1;
        for (int t = 0; t < 10; ++t)
        {
            if (topCounts[t] < c) { pos = t; break; }
        }
        if (pos >= 0)
        {
            for (int t = 9; t > pos; --t)
            {
                topCounts[t] = topCounts[t - 1];
                lstrcpynA(topNames[t], topNames[t - 1], 128);
            }
            topCounts[pos] = c;
            lstrcpynA(topNames[pos], g_modelNames[i].name, 128);
        }
    }
    for (int t = 0; t < 10; ++t)
    {
        if (topNames[t][0] == 0) break;
        DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] \"%s\" — %d раз", "  TOP[%d] \"%s\" — %d times"), t + 1, topNames[t], (int)topCounts[t]);
    }

    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Моделей отключен.", "Model Monitor shut down."));
}
/////////////////////////////////////////////////////////////////////////////