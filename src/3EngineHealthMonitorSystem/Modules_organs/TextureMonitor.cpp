// src/3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h"
#include "MinHook.h"

// Фаза 4.3: хук DDS-парсера движка (заголовок .dds: 'DDS ', флаги, FourCC).
// Фаза HealthEngine3 G.2 (расширение): имя/путь текстуры (хук центрального загрузчика),
// MIP-уровни (расширение DDS-хука), счётчик загрузок по именам и баланс
// «загружено-но-не-выгружено» (хук освобождения пиксельных данных).
// Карта адресов — docs/health-engine/04-engine-map.md.
// Сигнатура DDS-парсера (32 байта, общая для 1.2.0722 / 1.3.1029 / 1.4.1313 / 1.6.1820):
//   81 ec c4 00 00 00 53 8b d9 55 56 8d 6b 04 57 6a 06 8d 4c 24 20 c7 45 00 00 00 00 00 c7 43 08 00
static const unsigned char kDdsParseSig[32] = {
    0x81, 0xEC, 0xC4, 0x00, 0x00, 0x00, 0x53, 0x8B, 0xD9, 0x55,
    0x56, 0x8D, 0x6B, 0x04, 0x57, 0x6A, 0x06, 0x8D, 0x4C, 0x24,
    0x20, 0xC7, 0x45, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC7, 0x43,
    0x08, 0x00
};

// char __thiscall sub_XXXXXX(void* this, int a2, void* a3, void* a4, int a5, BYTE* a6)
// this=ECX, a2..a6 на стеке. Возврат 1 = валидно.
// ПОСЛЕ вызова: *a3 = ширина, *a4 = высота, this+12 = число MIP-уровней.
// (thiscall в typedef нельзя — эмулируем fastcall: self=ECX, edxUnused=EDX, остальное на стеке.)
typedef char(__fastcall* DDS_PARSE_T)(void* self, void* edxUnused, int a2, void* a3, void* a4, int a5, unsigned char* a6);
static DDS_PARSE_T pOriginal_DdsParse = NULL;

// ============================================================================
// НОВОЕ (HealthEngine3 G.2)
// ============================================================================

// Центральный загрузчик текстур: int __thiscall (int** this, LPCSTR lpText, int a3).
// lpText = имя текстуры; движок может дописать полный путь ПРЯМО В ЭТОТ БУФЕР
// (копируем ДО вызова оригинала). Именно здесь при полной неудаче выводится
// MessageBox «Texture Load Error!».
// SEH-прологи (16 байт; адрес обработчика свой у каждой версии):
//   1.2.0722 RVA 0x2E0FE0: 6a ff 68 48 ec 71 00 64 a1 00 00 00 00 50 64 89
//   1.3.1029 RVA 0x2ED900: 6a ff 68 88 b5 72 00 64 a1 00 00 00 00 50 64 89
//   1.4.1313 RVA 0x2EFED0: 6a ff 68 08 e4 72 00 64 a1 00 00 00 00 50 64 89
//   1.6.1820 RVA 0x2F6570: 6a ff 68 88 4a 73 00 64 a1 00 00 00 00 50 64 89
static const unsigned char kLoadTextureSigM[16]  = { 0x6A, 0xFF, 0x68, 0x48, 0xEC, 0x71, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
static const unsigned char kLoadTextureSigMT[16] = { 0x6A, 0xFF, 0x68, 0x88, 0xB5, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
// 1.4.1313 (SEH 0x72E408, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kLoadTextureSigMT14[16] = { 0x6A, 0xFF, 0x68, 0x08, 0xE4, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
static const unsigned char kLoadTextureSigMB[16] = { 0x6A, 0xFF, 0x68, 0x88, 0x4A, 0x73, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
typedef int(__fastcall* LOAD_TEXTURE_T)(void* self, void* edxUnused, LPCSTR lpText, int a3);
static LOAD_TEXTURE_T pOriginal_LoadTexture = NULL;

// Освобождение пиксельных данных текстуры: int __thiscall (_DWORD* this).
// Имя текстуры хранится в объекте по смещению 44 (this+11).
// Сигнатура (16 байт) ОДИНАКОВА для всех версий: 56 8b f1 8b 4e 34 85 c9 74 16 8b 41 04 48 89 41
//   1.2.0722 RVA 0x2C95C0 / 1.3.1029 RVA 0x2D5EA0 / 1.4.1313 RVA 0x2D85C0 / 1.6.1820 RVA 0x2DEB80
static const unsigned char kReleaseTextureSig[16] = { 0x56, 0x8B, 0xF1, 0x8B, 0x4E, 0x34, 0x85, 0xC9, 0x74, 0x16, 0x8B, 0x41, 0x04, 0x48, 0x89, 0x41 };
typedef int(__fastcall* RELEASE_TEXTURE_T)(void* self, void* edxUnused);
static RELEASE_TEXTURE_T pOriginal_ReleaseTexture = NULL;

// G.5: деструктор 0x48-обёртки текстуры — единственная точка смерти обёртки
// (разрушение мира при Load, выгрузка клеток в MGE). Хукаем, чтобы вычёркивать
// мёртвые указатели из таблицы переиспользования (иначе — битый указатель,
// access violation в фабрике, как в тесте 21.11.2026 на F9).
// Сигнатуры (7 байт, SEH-пролог):
//   1.2.0722 RVA 0x2BFBF0: 6a ff 68 1e d4 71 00
//   1.3.1029 RVA 0x2CC470: 6a ff 68 5e 9d 72 00
//   1.4.1313 RVA 0x2CEB10: 6a ff 68 de cb 72 00
//   1.6.1820 RVA 0x2D5240: 6a ff 68 5e 32 73 00
static const unsigned char kWrapDtorSigM[7]  = { 0x6A, 0xFF, 0x68, 0x1E, 0xD4, 0x71, 0x00 };
static const unsigned char kWrapDtorSigMT[7] = { 0x6A, 0xFF, 0x68, 0x5E, 0x9D, 0x72, 0x00 };
// 1.4.1313 (SEH 0x72CBDE, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kWrapDtorSigMT14[7] = { 0x6A, 0xFF, 0x68, 0xDE, 0xCB, 0x72, 0x00 };
static const unsigned char kWrapDtorSigMB[7] = { 0x6A, 0xFF, 0x68, 0x5E, 0x32, 0x73, 0x00 };
typedef void (__fastcall* TEX_WRAP_DTOR_T)(void* self, void* edxUnused);
static TEX_WRAP_DTOR_T pOriginal_WrapperDtor = NULL;

static volatile bool g_textureMonitorInitialized = false;
static volatile bool g_inDdsDetour = false;
static volatile bool g_inLoadDetour = false;
static volatile bool g_inReleaseDetour = false;
static volatile LONG g_ddsCalls = 0;        // всего проверок DDS-заголовков
static volatile LONG g_ddsOk = 0;           // успешных парсов (валидная текстура)
static volatile LONG g_ddsFailed = 0;       // валидация не прошла
static volatile LONG g_ddsLogged = 0;       // детальных логов выдано
static volatile LONG g_texLoadRequests = 0; // запросов загрузки текстур
static volatile LONG g_texReleased = 0;     // выгрузок пиксельных данных

// G.5 (фикс вечного кэша): движок УМЕЕТ переиспользовать обёртки текстур —
// DDS-фабрика сравнивает 5 стабильных полей (ширина/высота/параметры/мип-каунт)
// и возвращает переданную обёртку как есть. Но NIF-путь зовёт LoadTexture с a3=0
// (обход кэша) и каждый повторный телепорт плодит свежие обёртки + пиксельные
// данные, которые никто никогда не освобождает (Release-слот = заглушка).
// Мы подменяем a3=0 на прошлую обёртку этого же имени: фабрика сама решит,
// совпали ли параметры. Не совпали — создаст новую, как раньше (регресса нет).
// ВАЖНО (тест 21.11.2026): обёртки вечны ТОЛЬКО внутри сессии мира — при Load
// движок разрушает мир и освобождает все обёртки (dtor), а MGE выгружает их и
// при смене клеток. Поэтому таблица инвалидируется хуком на dtor обёртки
// (Detour_WrapperDtor). Таблица только для *.dds (фабрика F2 — единственная,
// чей reuse проверен по байтам).
#define K_MAX_REUSE_TEX 1024
typedef struct TexReuseEntry {
    volatile LONG hash;      // FNV-1a (case-insensitive) имени; 0 = пусто
    char name[128];
    volatile LONG wrapper;   // указатель на 0x48-обёртку (вечна всю сессию)
} TexReuseEntry;
static TexReuseEntry g_reuseMap[K_MAX_REUSE_TEX];
static volatile LONG g_reuseEnabled = 0;      // флаг: angel.ini [DeepScanner] TextureReuse=1
static volatile LONG g_reuseSubstituted = 0; // попыток подмены a3
static volatile LONG g_reuseReused = 0;      // подмена сработала (result == cached)
static volatile LONG g_reuseFresh = 0;       // создано новых обёрток
static volatile LONG g_reuseStored = 0;      // занятых слотов таблицы

static int EndsWithDds(const char* s)
{
    if (s == NULL) return 0;
    int n = lstrlenA(s);
    if (n < 4) return 0;
    const char* p = s + n - 4;
    return (p[0] == '.' && (p[1] == 'd' || p[1] == 'D') && (p[2] == 'd' || p[2] == 'D') && (p[3] == 's' || p[3] == 'S'));
}

static LONG HashNameCI(const char* s)
{
    LONG h = 2166136261u;
    if (s != NULL)
    {
        for (const char* p = s; *p; ++p)
        {
            unsigned char c = (unsigned char)*p;
            if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
            h ^= c;
            h *= 16777619u;
        }
    }
    if (h == 0) h = 0x9E3779B9u;
    return h;
}

static void* ReuseFind(const char* name)
{
    if (name == NULL || name[0] == 0 || !EndsWithDds(name)) return NULL;
    LONG h = HashNameCI(name);
    TexReuseEntry* e = &g_reuseMap[(DWORD)h & (K_MAX_REUSE_TEX - 1)];
    if (e->hash == h && e->name[0] != 0 && lstrcmpiA(e->name, name) == 0)
        return (void*)(LONG_PTR)InterlockedExchangeAdd(&e->wrapper, 0);
    return NULL;
}

static void ReuseRecord(const char* name, void* wrapper)
{
    if (name == NULL || name[0] == 0 || wrapper == NULL || !EndsWithDds(name)) return;
    LONG h = HashNameCI(name);
    TexReuseEntry* e = &g_reuseMap[(DWORD)h & (K_MAX_REUSE_TEX - 1)];
    // 1) тот же хэш и то же имя — обновляем указатель
    if (e->hash == h && e->name[0] != 0 && lstrcmpiA(e->name, name) == 0)
    {
        InterlockedExchange(&e->wrapper, (LONG)(LONG_PTR)wrapper);
        return;
    }
    // 2) свободный слот — захватываем
    if (InterlockedCompareExchange(&e->hash, h, 0) == 0)
    {
        lstrcpynA(e->name, name, sizeof(e->name));
        InterlockedExchange(&e->wrapper, (LONG)(LONG_PTR)wrapper);
        InterlockedIncrement(&g_reuseStored);
    }
    // 3) коллизия — пропускаем (потеря одного слота для фикса некритична)
}

static const LONG kTextureLogLimit = 100;   // лимит детальных логов
static const LONG kTextureErrLogLimit = 50; // лимит логов ошибок

// Простая таблица «имя -> счётчик загрузок»: фикс. ёмкость, без аллокаций в хуке.
#define K_MAX_TEX_NAMES 256
typedef struct TexNameCount {
    char name[128];
    volatile LONG count;
} TexNameCount;
static TexNameCount g_texNames[K_MAX_TEX_NAMES];
static volatile LONG g_texNamesUsed = 0;

static void CountTextureName(const char* name)
{
    if (name == NULL || name[0] == 0) return;
    LONG used = g_texNamesUsed;
    for (LONG i = 0; i < used; ++i)
    {
        if (g_texNames[i].name[0] != 0 && lstrcmpA(g_texNames[i].name, name) == 0)
        {
            InterlockedIncrement(&g_texNames[i].count);
            return;
        }
    }
    if (used < K_MAX_TEX_NAMES)
    {
        // лёгкая гонка тут допустима (монитор): худший случай — дубликат имени в таблице
        lstrcpynA(g_texNames[used].name, name, sizeof(g_texNames[used].name));
        g_texNames[used].count = 1;
        InterlockedExchange(&g_texNamesUsed, used + 1);
    }
}

// Безопасное копирование строки из памяти игры (может быть NULL/мусором)
static void SafeCopyStr(char* dst, size_t dstSize, const char* src)
{
    dst[0] = 0;
    if (src == NULL) return;
    __try
    {
        lstrcpynA(dst, src, (int)dstSize);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        dst[0] = 0;
    }
}

// Безопасное чтение строки из поля объекта по смещению (имя текстуры лежит в this+44)
static void SafeCopyStrAt(char* dst, size_t dstSize, const void* obj, size_t offset)
{
    dst[0] = 0;
    if (obj == NULL) return;
    __try
    {
        const char* src = *(const char**)((const unsigned char*)obj + offset);
        if (src != NULL) lstrcpynA(dst, src, (int)dstSize);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        dst[0] = 0;
    }
}

// HealthEngine3 G.2: полный путь текстуры. Движок в загрузчике НЕ переписывает
// буфер имени (во всех логах nameAfter == nameBefore), поэтому путь строим сами:
// "<каталог игры>\Data Files\<имя>". Абсолютные имена (с двоеточием) берём как есть,
// префикс ".\" срезаем; имя УЖЕ с "Data Files\" (MCP/MWSE) НЕ дублируем.
static char g_gameDir[MAX_PATH] = { 0 };

static void BuildTexturePath(char* out, size_t outSize, const char* name)
{
    out[0] = 0;
    if (name == NULL || name[0] == 0) return;
    if (name[1] == ':')
    {
        // уже абсолютный путь (редкий случай) - копируем как есть
        lstrcpynA(out, name, (int)outSize);
        return;
    }
    const char* src = name;
    if (name[0] == '.' && (name[1] == '\\' || name[1] == '/')) src = name + 2;

    // Некоторые сборки (MCP/MWSE) передают имя УЖЕ с префиксом "Data Files\"
    // (регистр не важен). Второй раз его не добавляем - иначе путь двоится:
    // "<каталог игры>\Data Files\Data Files\..." (лог MFR 22:55-22:57).
    int hasDfPrefix = 0;
    {
        char dfHead[12] = { 0 };
        lstrcpynA(dfHead, src, 11); // iMaxLength включает завершающий \0: 10 символов "Data Files" + \0 = 11
        if (lstrcmpiA(dfHead, "Data Files") == 0 && (src[10] == '\\' || src[10] == '/'))
            hasDfPrefix = 1;
    }

    if (g_gameDir[0] != 0)
    {
        lstrcpynA(out, g_gameDir, (int)outSize);
        if (!hasDfPrefix)
        {
            size_t used = lstrlenA(out);
            if (used + 11 < outSize)
            {
                lstrcpynA(out + used, "Data Files\\", (int)(outSize - used));
            }
        }
    }
    size_t used = lstrlenA(out);
    if (used < outSize)
    {
        lstrcpynA(out + used, src, (int)(outSize - used));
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

static DWORD DdsParseRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2F2670;  // 1.2.0722 (VA 0x6F2670)
    case MW_TRIBUNAL:  return 0x2FEF90;  // 1.3.1029 (VA 0x6FEF90)
    case MW_TRIBUNAL14: return 0x301620;  // 1.4.1313 (VA 0x701620)
    case MW_BLOODMOON: return 0x307C10;  // 1.6.1820 (VA 0x707C10)
    default: return 0;
    }
}

static DWORD LoadTextureRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2E0FE0;  // 1.2.0722 (VA 0x6E0FE0)
    case MW_TRIBUNAL:  return 0x2ED900;  // 1.3.1029 (VA 0x6ED900)
    case MW_TRIBUNAL14: return 0x2EFED0;  // 1.4.1313 (VA 0x6EFED0)
    case MW_BLOODMOON: return 0x2F6570;  // 1.6.1820 (VA 0x6F6570)
    default: return 0;
    }
}

static DWORD ReleaseTextureRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2C95C0;  // 1.2.0722 (VA 0x6C95C0)
    case MW_TRIBUNAL:  return 0x2D5EA0;  // 1.3.1029 (VA 0x6D5EA0)
    case MW_TRIBUNAL14: return 0x2D85C0;  // 1.4.1313 (VA 0x6D85C0)
    case MW_BLOODMOON: return 0x2DEB80;  // 1.6.1820 (VA 0x6DEB80)
    default: return 0;
    }
}

static DWORD WrapperDtorRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x2BFBF0;  // 1.2.0722 (VA 0x6BFBF0)
    case MW_TRIBUNAL:  return 0x2CC470;  // 1.3.1029 (VA 0x6CC470)
    case MW_TRIBUNAL14: return 0x2CEB10;  // 1.4.1313 (VA 0x6CEB10)
    case MW_BLOODMOON: return 0x2D5240;  // 1.6.1820 (VA 0x6D5240)
    default: return 0;
    }
}

static const unsigned char* WrapDtorSigForVersion(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kWrapDtorSigM;
    case MW_TRIBUNAL:  return kWrapDtorSigMT;
    case MW_TRIBUNAL14: return kWrapDtorSigMT14;
    case MW_BLOODMOON: return kWrapDtorSigMB;
    default: return NULL;
    }
}

static const unsigned char* LoadTextureSigForVersion(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kLoadTextureSigM;
    case MW_TRIBUNAL:  return kLoadTextureSigMT;
    case MW_TRIBUNAL14: return kLoadTextureSigMT14;
    case MW_BLOODMOON: return kLoadTextureSigMB;
    default: return NULL;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_DdsParse (расширен: MIP-уровни из this+12)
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

    if (result == 1)
    {
        InterlockedIncrement(&g_ddsOk);
        if (callNo <= kTextureLogLimit)
        {
            InterlockedIncrement(&g_ddsLogged);
            int mips = (self != NULL && !IsBadReadPtr((const unsigned char*)self + 12, sizeof(int))) ? *(int*)((unsigned char*)self + 12) : -1;
            int texW = (a3 != NULL && !IsBadReadPtr(a3, sizeof(int))) ? *(int*)a3 : -1;
            int texH = (a4 != NULL && !IsBadReadPtr(a4, sizeof(int))) ? *(int*)a4 : -1;
            DEEP_SCAN_LOG(TEXT_RUEN("DDS-проверка: OK, ширина %d, высота %d, MIP-уровней %d (вызов %d)", "DDS check: OK, width %d, height %d, MIP levels %d (call %d)"),
                texW, texH, mips, (int)callNo);
        }
    }
    else if (result == 0)
    {
        LONG failed = InterlockedIncrement(&g_ddsFailed);
        if (failed <= kTextureErrLogLimit)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: DDS не прошёл валидацию движка (вызов %d)!", "  -> ERROR: DDS failed engine validation (call %d)!"), (int)callNo);
        }
    }

    g_inDdsDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_LoadTexture — имя/путь текстуры + счётчик загрузок по именам
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_LoadTexture(void* self, void* edxUnused, LPCSTR lpText, int a3)
{
    if (g_inLoadDetour)
    {
        if (pOriginal_LoadTexture) return pOriginal_LoadTexture(self, NULL, lpText, a3);
        return 0;
    }
    g_inLoadDetour = true;

    LONG callNo = InterlockedIncrement(&g_texLoadRequests);
    char nameBefore[260];
    SafeCopyStr(nameBefore, sizeof(nameBefore), lpText);

    int a3Use = a3;
    void* cached = NULL;
    if (g_reuseEnabled && a3 == 0 && nameBefore[0] != 0)
    {
        cached = ReuseFind(nameBefore);
        if (cached != NULL)
        {
            a3Use = (int)(LONG_PTR)cached;
            InterlockedIncrement(&g_reuseSubstituted);
        }
    }

    int result = 0;
    if (pOriginal_LoadTexture) result = pOriginal_LoadTexture(self, NULL, lpText, a3Use);

    // G.5: если создалась НОВАЯ обёртка (первая загрузка имени или параметры
    // не совпали) — кладём её в таблицу для следующих загрузок.
    if (g_reuseEnabled && a3 == 0 && result != 0 && (void*)(LONG_PTR)result != cached)
    {
        ReuseRecord(nameBefore, (void*)(LONG_PTR)result);
        InterlockedIncrement(&g_reuseFresh);
    }
    else if (cached != NULL && (void*)(LONG_PTR)result == cached)
    {
        InterlockedIncrement(&g_reuseReused);
    }

    if (nameBefore[0] != 0)
    {
        CountTextureName(nameBefore);
        if (callNo <= kTextureLogLimit)
        {
            char fullPath[400];
            BuildTexturePath(fullPath, sizeof(fullPath), nameBefore);
            DWORD attrs = GetFileAttributesA(fullPath);
            if (attrs != INVALID_FILE_ATTRIBUTES)
                DEEP_SCAN_LOG(TEXT_RUEN("Загрузка текстуры #%d: \"%s\" -> \"%s\"", "Texture load #%d: \"%s\" -> \"%s\""), (int)callNo, nameBefore, fullPath);
            else
                DEEP_SCAN_LOG(TEXT_RUEN("Загрузка текстуры #%d: \"%s\" -> \"%s\" [на диске нет - вероятно из BSA]", "Texture load #%d: \"%s\" -> \"%s\" [not on disk - likely from BSA]"), (int)callNo, nameBefore, fullPath);
        }
    }

    g_inLoadDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ReleaseTexture — выгрузка пиксельных данных (имя из this+44)
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_ReleaseTexture(void* self, void* edxUnused)
{
    if (g_inReleaseDetour)
    {
        if (pOriginal_ReleaseTexture) return pOriginal_ReleaseTexture(self, NULL);
        return 0;
    }
    g_inReleaseDetour = true;

    LONG callNo = InterlockedIncrement(&g_texReleased);
    char nameCopy[260];
    SafeCopyStrAt(nameCopy, sizeof(nameCopy), self, 44);

    int result = 0;
    if (pOriginal_ReleaseTexture) result = pOriginal_ReleaseTexture(self, NULL);

    if (nameCopy[0] != 0 && callNo <= kTextureLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Выгрузка текстуры #%d: \"%s\"", "Texture unload #%d: \"%s\""), (int)callNo, nameCopy);
    }

    g_inReleaseDetour = false;
    return result;
}

///////////////////////////////////////////////////////////////////////////
// Detour_WrapperDtor — смерть 0x48-обёртки: вычёркиваем её из таблицы G.5.
// Только счётчики и сканирование СВОЕЙ таблицы — без логов в горячем пути.
///////////////////////////////////////////////////////////////////////////
static volatile LONG g_wrapDtorCalls = 0;        // смертей обёрток за сессию
static volatile LONG g_wrapDtorInvalidated = 0;  // вычеркнуто записей из таблицы

static void __fastcall Detour_WrapperDtor(void* self, void* edxUnused)
{
    InterlockedIncrement(&g_wrapDtorCalls);
    for (int i = 0; i < K_MAX_REUSE_TEX; ++i)
    {
        if (g_reuseMap[i].hash != 0 && (void*)(LONG_PTR)InterlockedExchangeAdd(&g_reuseMap[i].wrapper, 0) == self)
        {
            g_reuseMap[i].hash = 0;
            g_reuseMap[i].wrapper = 0;
            InterlockedIncrement(&g_wrapDtorInvalidated);
        }
    }
    if (pOriginal_WrapperDtor) pOriginal_WrapperDtor(self, NULL);
}

/////////////////////////////////////////////////////////////////////////////
// Установка одного хука: версия -> верификация байтов -> MinHook
/////////////////////////////////////////////////////////////////////////////
static bool InstallMonitorHook(const char* hookName, DWORD rva, const unsigned char* sig, size_t sigLen, LPVOID detour, LPVOID* pOriginal)
{
    if (rva == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук «%s» не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), hook \"%s\" not installed."), (int)mw_version, hookName);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, sig, sigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук «%s» НЕ установлен.", "  -> BYTE VERIFICATION ERROR: RVA 0x%X did not match the signature! Hook \"%s\" NOT installed."), rva, hookName);
        return false;
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, detour, pOriginal);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook («%s») = %d", "  -> ERROR: MH_CreateHook (\"%s\") = %d"), hookName, (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook («%s») = %d", "  -> ERROR: MH_EnableHook (\"%s\") = %d"), hookName, (int)status);
        return false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук «%s» установлен (RVA 0x%X).", "  -> Hook \"%s\" installed (RVA 0x%X)."), hookName, rva);
    return true;
}

/////////////////////////////////////////////////////////////////////////////
// InitTextureMonitor
/////////////////////////////////////////////////////////////////////////////
void InitTextureMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Текстур...", "Initializing Texture Monitor..."));
    if (g_textureMonitorInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    // Каталог игры для сборки полных путей текстур (HealthEngine3 G.2).
    {
        char exePath[MAX_PATH];
        if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0)
        {
            DEEP_SCAN_LOG("InitTextureMonitor: exePath = \"%s\"", exePath);
            lstrcpynA(g_gameDir, exePath, MAX_PATH);
            int len = lstrlenA(g_gameDir);
            while (len > 0 && g_gameDir[len - 1] != '\\') --len;
            g_gameDir[len] = 0;
            DEEP_SCAN_LOG("InitTextureMonitor: g_gameDir = \"%s\" (len %d)", g_gameDir, (int)lstrlenA(g_gameDir));
        }
    }
    bool any = false;
    any = InstallMonitorHook(TEXT_RUEN("DDS-парсер", "DDS parser"), DdsParseRva(), kDdsParseSig, sizeof(kDdsParseSig), (LPVOID)&Detour_DdsParse, (LPVOID*)&pOriginal_DdsParse) || any;
    any = InstallMonitorHook(TEXT_RUEN("Загрузчик текстур", "Texture loader"), LoadTextureRva(), LoadTextureSigForVersion(), 16, (LPVOID)&Detour_LoadTexture, (LPVOID*)&pOriginal_LoadTexture) || any;
    any = InstallMonitorHook(TEXT_RUEN("Освобождение пиксельных данных", "Pixel data release"), ReleaseTextureRva(), kReleaseTextureSig, sizeof(kReleaseTextureSig), (LPVOID)&Detour_ReleaseTexture, (LPVOID*)&pOriginal_ReleaseTexture) || any;
    any = InstallMonitorHook(TEXT_RUEN("Деструктор обёртки текстуры (G.5)", "Texture wrapper destructor (G.5)"), WrapperDtorRva(), WrapDtorSigForVersion(), 7, (LPVOID)&Detour_WrapperDtor, (LPVOID*)&pOriginal_WrapperDtor) || any;

    if (!any)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Ни один хук не установлен. Монитор Текстур НЕ активен.", "  -> No hook installed. Texture Monitor NOT active."));
        return;
    }

    InterlockedExchange(&g_ddsCalls, 0);
    InterlockedExchange(&g_ddsOk, 0);
    InterlockedExchange(&g_ddsFailed, 0);
    InterlockedExchange(&g_ddsLogged, 0);
    InterlockedExchange(&g_texLoadRequests, 0);
    InterlockedExchange(&g_texReleased, 0);
    InterlockedExchange(&g_texNamesUsed, 0);
    for (int i = 0; i < K_MAX_TEX_NAMES; ++i)
    {
        g_texNames[i].name[0] = 0;
        g_texNames[i].count = 0;
    }
    g_reuseEnabled = (GetPrivateProfileIntA("DeepScanner", "TextureReuse", 0, ".\\Angel.ini") != 0);
    InterlockedExchange(&g_reuseSubstituted, 0);
    InterlockedExchange(&g_reuseReused, 0);
    InterlockedExchange(&g_reuseFresh, 0);
    InterlockedExchange(&g_reuseStored, 0);
    InterlockedExchange(&g_wrapDtorCalls, 0);
    InterlockedExchange(&g_wrapDtorInvalidated, 0);
    if (g_reuseEnabled && pOriginal_WrapperDtor == NULL)
    {
        g_reuseEnabled = 0;
        DEEP_SCAN_LOG(TEXT_RUEN("  -> БЕЗОПАСНОСТЬ: dtor-хук не установлен — переиспользование G.5 ОТКЛЮЧЕНО (иначе битые указатели после Load).", "  -> SAFETY: dtor hook not installed — G.5 reuse DISABLED (otherwise broken pointers after Load)."));
    }
    for (int i = 0; i < K_MAX_REUSE_TEX; ++i)
    {
        g_reuseMap[i].hash = 0;
        g_reuseMap[i].name[0] = 0;
        g_reuseMap[i].wrapper = 0;
    }
    g_textureMonitorInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Монитор Текстур активен.", "  -> Texture Monitor active."));
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownTextureMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownTextureMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Текстур...", "Shutting down Texture Monitor..."));
    if (g_textureMonitorInitialized)
    {
        HMODULE base = GetModuleHandleA(NULL);
        DWORD rva = DdsParseRva();
        if (rva != 0 && pOriginal_DdsParse != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        rva = LoadTextureRva();
        if (rva != 0 && pOriginal_LoadTexture != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        rva = ReleaseTextureRva();
        if (rva != 0 && pOriginal_ReleaseTexture != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        rva = WrapperDtorRva();
        if (rva != 0 && pOriginal_WrapperDtor != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)base + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_DdsParse = NULL;
        pOriginal_LoadTexture = NULL;
        pOriginal_ReleaseTexture = NULL;
        pOriginal_WrapperDtor = NULL;
        g_textureMonitorInitialized = false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ ТЕКСТУРНОЙ СЕССИИ: запросов загрузки = %d, DDS-проверок = %d (OK = %d, ошибок валидации = %d), выгрузок пиксельных данных = %d.",
        "TEXTURE SESSION SUMMARY: load requests = %d, DDS checks = %d (OK = %d, validation errors = %d), pixel data releases = %d."),
        (int)g_texLoadRequests, (int)g_ddsCalls, (int)g_ddsOk, (int)g_ddsFailed, (int)g_texReleased);
    DEEP_SCAN_LOG(TEXT_RUEN("  Переиспользование текстур (G.5): %s. Подмен a3 = %d, из них сработало = %d, свежих обёрток = %d, умерших обёрток = %d (вычеркнуто = %d), в таблице = %d.",
        "  Texture reuse (G.5): %s. a3 substitutions = %d, of which applied = %d, fresh wrappers = %d, dead wrappers = %d (struck out = %d), in table = %d."),
        g_reuseEnabled ? TEXT_RUEN("ВКЛЮЧЕНО", "ENABLED") : TEXT_RUEN("ВЫКЛЮЧЕНО (включить: angel.ini [DeepScanner] TextureReuse=1)", "DISABLED (enable: angel.ini [DeepScanner] TextureReuse=1)"),
        (int)g_reuseSubstituted, (int)g_reuseReused, (int)g_reuseFresh, (int)g_wrapDtorCalls, (int)g_wrapDtorInvalidated, (int)g_reuseStored);
    LONG loadedNotReleased = (LONG)(g_ddsOk - g_texReleased);
    DEEP_SCAN_LOG(TEXT_RUEN("  Баланс «успешные парсы минус выгрузки» = %+d — потенциально загруженных-но-не-выгруженных текстур.", "  Balance \"successful parses minus releases\" = %+d — potentially loaded-but-not-released textures."), (int)loadedNotReleased);

    LONG used = g_texNamesUsed;
    if (used > 0)
    {
        LONG counts[K_MAX_TEX_NAMES];
        for (LONG i = 0; i < used; ++i) counts[i] = g_texNames[i].count;
        LONG top = (used < 10) ? used : 10;
        for (LONG pass = 0; pass < top; ++pass)
        {
            LONG best = -1;
            LONG bestCount = 0;
            for (LONG i = 0; i < used; ++i)
            {
                if (counts[i] > bestCount) { bestCount = counts[i]; best = i; }
            }
            if (best < 0 || bestCount <= 0) break;
            DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] «%s» — загрузок: %d", "  TOP[%d] \"%s\" — loads: %d"), (int)(pass + 1), g_texNames[best].name, (int)bestCount);
            counts[best] = -1;
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Текстур отключен.", "Texture Monitor shut down."));
}
/////////////////////////////////////////////////////////////////////////////

// ---------------------------------------------------------------------------
// Геттеры атомарных счётчиков для анализаторов (MemoryLeakAnalyzer).
// ---------------------------------------------------------------------------
long TextureMonitor_GetLoadRequests()
{
    return (long)g_texLoadRequests;
}

long TextureMonitor_GetReleased()
{
    return (long)g_texReleased;
}
