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
// Карта адресов (IDA, 3 exe; VA = ea, RVA = VA - 0x400000):
//   A: M sub_4E68D0 (RVA 0x0E68D0) / MT sub_4E8BC0 (0x0E8BC0) / MB sub_4EE0A0 (0x0EE0A0)
//   B: M sub_4E5F30 (RVA 0x0E5F30) / MT sub_4E8200 (0x0E8200) / MB sub_4ED6C0 (0x0ED6C0)
//   C (валидатор, старый хук): M 0x2AE290 / MT 0x2BAA60 / MB 0x2C3790
//   D (выгрузка модели, G.4 слепые зоны): M 0x0EA290 / MT 0x0EC780 / MB 0x0F1BB0

// Сигнатура валидатора (27 байт, общая для трёх версий):
//   81 ec a8 00 00 00 53 55 56 57 8d 44 24 38 89 4c 24 10 8b 49 58 68 80 00 00 00 50
static const unsigned char kNifValidateSig[27] = {
    0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57,
    0x8D, 0x44, 0x24, 0x38, 0x89, 0x4C, 0x24, 0x10, 0x8B, 0x49,
    0x58, 0x68, 0x80, 0x00, 0x00, 0x00, 0x50
};

// G.2: сигнатуры (16 байт, SEH-прологи, rel32-обработчик различается по версиям).
static const unsigned char kGetModelSigM[16]  = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x3B,0x77,0x71,0x00,0x50,0x64,0x89 };
static const unsigned char kGetModelSigMT[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x3B,0x40,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kGetModelSigMB[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xAB,0xD4,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kCreateModelSigM[16]  = { 0x6A,0xFF,0x68,0xE5,0x76,0x71,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kCreateModelSigMT[16] = { 0x6A,0xFF,0x68,0xE5,0x3F,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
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
        DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (%s): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.",
            what, (void*)fn, rva);
        return false;
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, detour, (LPVOID*)pOriginal);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_CreateHook (%s) = %d", what, (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_EnableHook (%s) = %d", what, (int)status);
        return false;
    }
    DEEP_SCAN_LOG("  -> Хук установлен: %s (RVA 0x%X).", what, rva);
    return true;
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
        DEEP_SCAN_LOG("Запрос модели #%d: \"%s\"", (int)reqNo, safeName);
    }

    int result = 0;
    if (pOriginal_GetModel)
    {
        result = pOriginal_GetModel(self, NULL, name);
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
        DEEP_SCAN_LOG("Загрузка модели #%d: \"%s\" -> \"%s\"", (int)loadNo, safeName, fullPath);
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
        DEEP_SCAN_LOG("Выгрузка модели #%d: \"%s\"", (int)unloadNo, safeName);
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
        DEEP_SCAN_LOG("Выгрузка геометрии модели #%d (cell change).", (int)relNo);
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
    DEEP_SCAN_LOG("  -> Каталог игры для полных путей: \"%s\".", g_mdlGameDir);

    bool any = false;

    DWORD rva = NifValidateRva();
    if (rva == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук валидатора не установлен.", (int)mw_version);
    }
    else if (InstallModelHook("NIF-валидатор", rva, kNifValidateSig, sizeof(kNifValidateSig),
                              (void*)&Detour_NifValidate, (void**)&pOriginal_NifValidate))
    {
        any = true;
    }

    DWORD rvaA = GetModelRva();
    const unsigned char* sigA = GetModelSig();
    if (rvaA == 0 || sigA == NULL)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук запросов моделей не установлен.", (int)mw_version);
    }
    else if (InstallModelHook("запрос модели по имени", rvaA, sigA, 16,
                              (void*)&Detour_GetModel, (void**)&pOriginal_GetModel))
    {
        any = true;
    }

    DWORD rvaB = CreateModelRva();
    const unsigned char* sigB = CreateModelSig();
    if (rvaB == 0 || sigB == NULL)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук загрузки моделей не установлен.", (int)mw_version);
    }
    else if (InstallModelHook("загрузка модели (.nif)", rvaB, sigB, 16,
                              (void*)&Detour_CreateModel, (void**)&pOriginal_CreateModel))
    {
        any = true;
    }

    DWORD rvaD = RemoveModelRva();
    if (rvaD == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук выгрузки моделей не установлен.", (int)mw_version);
    }
    else if (InstallModelHook("выгрузка модели (remove из хэш-мапы)", rvaD, kRemoveModelSig, sizeof(kRemoveModelSig),
                              (void*)&Detour_RemoveModel, (void**)&pOriginal_RemoveModel))
    {
        any = true;
    }

    DWORD rvaE = ModelReleaseRva();
    if (rvaE == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук выгрузки геометрии не установлен.", (int)mw_version);
    }
    else if (InstallModelHook("выгрузка геометрии модели (cell change)", rvaE, kModelReleaseSig, sizeof(kModelReleaseSig),
                              (void*)&Detour_ModelRelease, (void**)&pOriginal_ModelRelease))
    {
        any = true;
    }

    if (!any)
    {
        DEEP_SCAN_LOG("  -> НИ ОДИН хук не установлен, монитор остался неактивен.");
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
    g_nifMonitorInitialized = true;
    DEEP_SCAN_LOG("  -> Монитор Моделей активен.");
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownModelMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownModelMonitor()
{
    DEEP_SCAN_LOG("Отключение Монитора Моделей...");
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

    DEEP_SCAN_LOG("ИТОГИ МОДЕЛЬНОЙ СЕССИИ: NIF-проверок = %d, ошибок валидации = %d; запросов моделей = %d, фактических загрузок = %d, выгрузок из кэша = %d, выгрузок геометрии (cell change) = %d, ЖИВЫХ МОДЕЛЕЙ = %d.",
        (int)g_nifCalls, (int)g_nifFailed, (int)g_modelRequests, (int)g_modelLoads, (int)g_modelUnloads, (int)g_modelGeomReleases, (int)(g_modelLoads - g_modelUnloads));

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
        DEEP_SCAN_LOG("  ТОП[%d] \"%s\" — %d раз", t + 1, topNames[t], (int)topCounts[t]);
    }

    DEEP_SCAN_LOG("Монитор Моделей отключен.");
}
/////////////////////////////////////////////////////////////////////////////