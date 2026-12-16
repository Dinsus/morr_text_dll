// src/3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.cpp
// HealthEngine3 G.3 (проблема 2): мониторинг сохранения/загрузки игры.
//
// ПЕРЕНОС ИЗ MemoryMonitor (по решению пользователя 21.11.2026): хук точки
// входа в Load движка, отметки «до/после Load», замер «НЕ ВЕРНУЛОСЬ после
// Load» и фоновый сэмплер отметок — теперь живут ЗДЕСЬ. MemoryMonitor
// оставлен чистым аллокаторным шпионом.
//
// IDA-карта (1.6.1820):
//   LOAD  sub_4C4800(char __thiscall(int this/*мир*/, int a2/*имя сейва*/))
//         a2 = const char*, NULL/пусто = "Quiksave.ess" (см. sub_4C4530).
//         Коллеры: sub_41AAF0 (F9, a2=0), sub_5DD4F0 (Esc-меню, a2=запись+12),
//         sub_5DD1E0 (выбор в меню), sub_5FB5C0 (главное меню, a2=*(мир+8)+12).
//   SAVE  sub_4C4250(bool __thiscall(int this, const char* a2/*имя*/, char* a3/*окно*/))
//         a2 пустое -> имя генерится sub_4C4130 (8 alnum от a3 + %04x.ess).
//         Коллеры: sub_41AAF0 (F5 quicksave), sub_5C8D70, меню sub_610*.
//   RVA: LOAD M 0xBE270 / MT 0xBFEC0 / MT14 0xC2450 / MB 0xC4800; LOAD-МЕНЮ MB 0xC4EB0; SAVE M 0xBDC60 / MT 0xBF910 / MT14 0xC1EA0 / MB 0xC4250.
//
// Типы сейвов — по имени файла: Quik*/Savegame????.ess -> quick,
// autosave* -> auto, иначе обычный.
//
// БЕЗОПАСНОСТЬ: детуры редкие (пользовательские действия), CRT допустим.
// Фоновый сэмплер — как в MemoryMonitor (раз в 10 с), kernel32 only.

#include "stdafx.h"
#include <windows.h>
#include <psapi.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.h"
#include "MinHook.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"

static volatile bool g_slInitialized = false;
static volatile bool g_inLoadDetour = false;
static volatile bool g_inSaveDetour = false;

static const int kSaveLoadLogLimit = 50;   // детальных логов загрузок
static const int kSaveLogLimit = 50;       // детальных логов сохранений

// --- Счётчики сессии ---
static volatile LONG g_saves = 0;
static volatile LONG g_loads = 0;
static volatile LONG g_badSaves = 0;
static volatile LONG g_badLoads = 0;
static volatile LONG g_saveMs = 0;
static volatile LONG g_loadMs = 0;
static volatile LONG g_savesLogged = 0;
static volatile LONG g_loadsLogged = 0;
static char g_lastSaveName[128];
static char g_lastLoadName[128];
static DWORD g_lastSaveSize = 0;
static DWORD g_lastLoadSize = 0;

// --- Отметки «до/после Load» (перенос из MemoryMonitor) ---
static volatile LONG g_loadMarks = 0;
static volatile LONG g_seenLoadMarks = 0;
static DWORD g_loadMarkTick = 0;
static DWORD g_memBeforeLoadWsKb = 0;
static DWORD g_memBeforeLoadPrivateKb = 0;
static HANDLE g_slSamplerThread = NULL;
static volatile bool g_slSamplerRun = false;
static volatile LONG g_slSamplerCount = 0;
static DWORD g_slSamplerStartTick = 0;
static DWORD g_lastSampleWsKb = 0;

// --- G.5: гигиена куч после LoadGame (HeapHygiene=1) ---
// Движок после теардауна мира не возвращает ОС свободные страницы куч
// (фрагментация копится между загрузками). HeapCompact+HeapOptimizeResources
// возвращают их; EmptyWorkingSet отдаёт физику. Трогают ТОЛЬКО свободные блоки.
static volatile LONG g_hygieneEnabled = 0;
static volatile LONG g_hygieneRuns = 0;
static volatile LONG g_hygieneFreedKb = 0;

// G.7 (28.11.2026): независимые ключи. SaveLoadMonitor=1 включает СОБСТВЕННО
// мониторинг (статистика save/load, отметки памяти, сэмплер), а HeapHygiene=1
// и SaveInspector=1 живут сами по себе. InitSaveLoadMonitor ставит только те
// хуки, которые реально нужны включённым частям.
static volatile bool g_monitorEnabled = false;

static void RunHeapHygiene(void); // определена ниже, перед SlInstallHook

// --- Сигнатуры (SEH-прологи 16 б, сняты в IDA 21.11.2026) ---
static const unsigned char kSaveSigM[16]  = { 0x6A,0xFF,0x68,0x7E,0x6B,0x71,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kSaveSigMT[16] = { 0x6A,0xFF,0x68,0x7E,0x34,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
// 1.4.1313 (SEH 0x7262FE, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kSaveSigMT14[16] = { 0x6A,0xFF,0x68,0xFE,0x62,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kSaveSigMB[16] = { 0x6A,0xFF,0x68,0xCE,0xC8,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigM[16]  = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xC3,0x6B,0x71,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigMT[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xC3,0x34,0x72,0x00,0x50,0x64,0x89 };
// 1.4.1313 (SEH 0x726343, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kLoadSigMT14[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x43,0x63,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigMB[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x13,0xC9,0x72,0x00,0x50,0x64,0x89 };
// G.9: загрузка сейва ИЗ ГЛАВНОГО МЕНЮ (NonDynamicData::loadGameMainMenu, VA 0x4C4EB0).
// MWSE tes3.loadGame при неинициализированном мире зовёт именно его, поэтому
// хук только на 0x4C4800 не ловит загрузки кнопкой «Продолжить» и из меню.
static const unsigned char kLoadMenuSigMB[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x28,0xC9,0x72,0x00,0x50,0xA1,0xDC };

static DWORD SaveRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0xBDC60;
    case MW_TRIBUNAL:  return 0xBF910;
    case MW_TRIBUNAL14: return 0xC1EA0;  // 1.4.1313 (VA 0x4C1EA0)
    case MW_BLOODMOON: return 0xC4250;
    default: return 0;
    }
}

static DWORD LoadRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0xBE270;
    case MW_TRIBUNAL:  return 0xBFEC0;
    case MW_TRIBUNAL14: return 0xC2450;  // 1.4.1313 (VA 0x4C2450)
    case MW_BLOODMOON: return 0xC4800;
    default: return 0;
    }
}

static DWORD LoadMenuRva(void)
{
    switch (mw_version)
    {
    case MW_BLOODMOON: return 0xC4EB0;  // NonDynamicData::loadGameMainMenu (MWSE: 0x4C4EB0)
    default: return 0;                  // для M/MT адрес не известен — хук пропускается
    }
}

static const unsigned char* LoadMenuSig(void)
{
    switch (mw_version)
    {
    case MW_BLOODMOON: return kLoadMenuSigMB;
    default: return NULL;
    }
}
static const unsigned char* SaveSig(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kSaveSigM;
    case MW_TRIBUNAL:  return kSaveSigMT;
    case MW_TRIBUNAL14: return kSaveSigMT14;
    case MW_BLOODMOON: return kSaveSigMB;
    default: return NULL;
    }
}

static const unsigned char* LoadSig(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kLoadSigM;
    case MW_TRIBUNAL:  return kLoadSigMT;
    case MW_TRIBUNAL14: return kLoadSigMT14;
    case MW_BLOODMOON: return kLoadSigMB;
    default: return NULL;
    }
}

// --- Хелперы ---

// Безопасное копирование строки из движка (может быть битый указатель).
static bool SafeCopyStr(DWORD addr, char* out, size_t outSize)
{
    out[0] = 0;
    if (addr == 0) return false;
    __try
    {
        const char* src = (const char*)addr;
        if (IsBadReadPtr(src, 1)) return false;
        size_t i = 0;
        while (i + 1 < outSize)
        {
            char c = src[i];
            if (c == 0) break;
            if (!((c >= 0x20 && c < 0x7F) || c < 0)) { out[i] = 0; return false; }
            out[i++] = c;
        }
        out[i] = 0;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        out[0] = 0;
        return false;
    }
}

// Точное время в миллисекундах (QPC).
static double NowMs()
{
    LARGE_INTEGER freq, cnt;
    if (!QueryPerformanceFrequency(&freq) || !QueryPerformanceCounter(&cnt)) return 0.0;
    return (double)cnt.QuadPart * 1000.0 / (double)freq.QuadPart;
}

// Тип сейва по имени файла (без учёта регистра, вручную — CRT в детурах нежелателен).
static const char* ClassifySaveName(const char* name)
{
    if (name == NULL || name[0] == 0) return TEXT_RUEN("quick (пустое имя = Quiksave)", "quick (empty name = Quiksave)");
    // Quik / Savegame????.ess (рус. 1С генерит "Savegame0000.ess" для быстрого)
    if ((name[0] == 'Q' || name[0] == 'q') && (name[1] == 'u' || name[1] == 'U')) return "quick";
    if ((name[0] == 'S' || name[0] == 's') && (name[1] == 'a' || name[1] == 'A')) return "quick/auto (Savegame?)";
    if ((name[0] == 'a' || name[0] == 'A') && (name[1] == 'u' || name[1] == 'U')) return "auto";
    return TEXT_RUEN("обычный", "normal");
}

// Полный путь сейва: CurrentDirectory\Saves\name[.ess].
static void BuildSavePath(const char* name, char* path, size_t pathSize)
{
    path[0] = 0;
    char dir[260] = { 0 };
    if (GetCurrentDirectoryA(sizeof(dir) - 1, dir) == 0) return;
    _snprintf_s(path, pathSize, _TRUNCATE, "%s\\Saves\\%s", dir, name);
}

// --- Сейв-инспектор (G.6): разбор .ess после сохранения ---
// Формат выверен на quiksave.ess MFR (1.3) и чистом 1.2.0722: записи type(4)+size(4)+
// unknown(4)+flags(4) (16 б заголовок); TES3.size НЕ совпадает с фактическим концом
// заголовка (движок пишет хвостовую таблицу) — начало записей ищем сканированием.
static LONG g_saveInspectorEnabled = 0;
static LONG g_saveInspectorRuns = 0;
// Кольцевая очередь отложенных разборов (писатель = главный поток в Detour_SaveGame,
// читатель = фоновый сэмплер / shutdown). Каждый сейв оставляет свой путь.
#define K_SAVE_INSP_QUEUE 16
static char g_saveInspectorQueue[K_SAVE_INSP_QUEUE][420];
static volatile LONG g_saveInspectorHead = 0;
static volatile LONG g_saveInspectorTail = 0;
static volatile LONG g_saveInspectorDropped = 0;
static volatile LONG g_lastInspectOk = 0;

typedef struct SiTypeCount { char type[4]; DWORD count; DWORD bytes; } SiTypeCount;
static SiTypeCount g_siTypes[40];
static DWORD g_siTypeCount = 0;
static DWORD g_siRecords = 0;
static DWORD g_siCellsChanged = 0;

static int SiIsType(const unsigned char* t)
{
    for (int k = 0; k < 4; ++k)
    {
        unsigned char c = t[k];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return 0;
    }
    return 1;
}

static int SiFind(const char* t)
{
    for (DWORD i = 0; i < g_siTypeCount; ++i)
        if (g_siTypes[i].type[0] == t[0] && g_siTypes[i].type[1] == t[1] &&
            g_siTypes[i].type[2] == t[2] && g_siTypes[i].type[3] == t[3]) return (int)i;
    return -1;
}

static void SiCount(const char* t, DWORD sz, DWORD flg)
{
    int i = SiFind(t);
    if (i < 0)
    {
        if (g_siTypeCount >= 40) return;
        i = (int)g_siTypeCount++;
        memcpy(g_siTypes[i].type, t, 4);
    }
    ++g_siTypes[i].count;
    g_siTypes[i].bytes += sz;
    if (t[0] == 'C' && t[1] == 'E' && t[2] == 'L' && t[3] == 'L' && (flg & 1)) ++g_siCellsChanged;
}

static DWORD SiGet(const char* t) { int i = SiFind(t); return (i >= 0) ? g_siTypes[i].count : 0; }
static DWORD SiBytes(const char* t) { int i = SiFind(t); return (i >= 0) ? g_siTypes[i].bytes : 0; }

// Полный путь самого свежего .ess в Saves\ (для автоимён).
static void GetNewestSavePath(char* out, size_t outSize)
{
    out[0] = 0;
    char dir[320] = { 0 };
    char pat[360];
    GetCurrentDirectoryA(sizeof(dir) - 1, dir);
    _snprintf_s(pat, sizeof(pat), _TRUNCATE, "%s\\Saves\\*.ess", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    char best[320] = { 0 };
    FILETIME bestTime = { 0 };
    do
    {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            if (CompareFileTime(&fd.ftLastWriteTime, &bestTime) > 0)
            {
                bestTime = fd.ftLastWriteTime;
                _snprintf_s(best, sizeof(best), _TRUNCATE, "%s\\Saves\\%s", dir, fd.cFileName);
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    if (best[0]) strncpy(out, best, outSize - 1);
}

// Разбор .ess: гистограмма типов + ключевые счётчики (только kernel32, без CRT).
static void InspectSaveFile(const char* full)
{
    HANDLE h = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        DWORD e = GetLastError();
        const char* fn = full;
        for (const char* p = full; *p; ++p) if (*p == '\\') fn = p + 1;
        DEEP_SCAN_LOG(TEXT_RUEN("СЕЙВ-ИНСПЕКТОР: \"%s\" не открыт (err %lu) — движок держит файл, попробуем позже.", "SAVE INSPECTOR: \"%s\" not open (err %lu) — engine holds the file, retrying later."), fn, e);
        return;
    }
    DWORD fsz = GetFileSize(h, NULL);
    if (fsz < 24 || fsz > 32 * 1024 * 1024)
    {
        CloseHandle(h);
        DEEP_SCAN_LOG(TEXT_RUEN("СЕЙВ-ИНСПЕКТОР: файл пока %u байт — дописывается, попробуем позже.", "SAVE INSPECTOR: file still %u bytes — still being written, retrying later."), fsz);
        return;
    }
    unsigned char* buf = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, fsz);
    if (!buf) { CloseHandle(h); return; }
    DWORD rd = 0;
    BOOL okRead = ReadFile(h, buf, fsz, &rd, NULL);
    CloseHandle(h);
    if (!okRead || rd != fsz || memcmp(buf, "TES3", 4) != 0) { HeapFree(GetProcessHeap(), 0, buf); return; }

    DWORD hs = (DWORD)buf[4] | ((DWORD)buf[5] << 8) | ((DWORD)buf[6] << 16) | ((DWORD)buf[7] << 24);
    if ((long)hs + 16 > (long)fsz) { HeapFree(GetProcessHeap(), 0, buf); return; }

    memset(g_siTypes, 0, sizeof(g_siTypes));
    g_siTypeCount = 0; g_siRecords = 0; g_siCellsChanged = 0;

    // Начало записей: сканируем окно вокруг 8+hs (см. комментарий вверху блока).
    long start = 8 + (long)hs;
    long found = -1;
    for (long s = start - 96; s <= start + 192; s += 4)
    {
        if (s < 8 || s + 16 > (long)fsz) continue;
        long pos = s;
        int ok = 1;
        while (pos + 16 <= (long)fsz)
        {
            if (!SiIsType(buf + pos)) { ok = 0; break; }
            DWORD sz = (DWORD)buf[pos + 4] | ((DWORD)buf[pos + 5] << 8) | ((DWORD)buf[pos + 6] << 16) | ((DWORD)buf[pos + 7] << 24);
            if (pos + 16 + (long)sz > (long)fsz) { ok = 0; break; }
            pos += 16 + (long)sz;
        }
        if (ok && pos == (long)fsz) { found = s; break; }
    }
    if (found < 0) { HeapFree(GetProcessHeap(), 0, buf); return; }

    long pos = found;
    while (pos + 16 <= (long)fsz)
    {
        if (!SiIsType(buf + pos)) break;
        DWORD sz = (DWORD)buf[pos + 4] | ((DWORD)buf[pos + 5] << 8) | ((DWORD)buf[pos + 6] << 16) | ((DWORD)buf[pos + 7] << 24);
        DWORD flg = (DWORD)buf[pos + 12] | ((DWORD)buf[pos + 13] << 8) | ((DWORD)buf[pos + 14] << 16) | ((DWORD)buf[pos + 15] << 24);
        SiCount((const char*)(buf + pos), sz, flg);
        ++g_siRecords;
        pos += 16 + (long)sz;
    }
    HeapFree(GetProcessHeap(), 0, buf);

    const char* fn = full;
    for (const char* p = full; *p; ++p) if (*p == '\\') fn = p + 1;

    DEEP_SCAN_LOG(TEXT_RUEN("СЕЙВ-ИНСПЕКТОР \"%s\": %u КБ, записей %d | CELL %d (изменённых %d), NPCC %d, CREC %d, SCPT %d, GLOB %d, QUES %d, FMAP %u КБ",
        "SAVE INSPECTOR \"%s\": %u KB, records %d | CELL %d (modified %d), NPCC %d, CREC %d, SCPT %d, GLOB %d, QUES %d, FMAP %u KB"),
        fn, (unsigned)(fsz / 1024), (int)g_siRecords,
        (int)SiGet("CELL"), (int)g_siCellsChanged, (int)SiGet("NPCC"), (int)SiGet("CREC"),
        (int)SiGet("SCPT"), (int)SiGet("GLOB"), (int)SiGet("QUES"), SiBytes("FMAP") / 1024);
    InterlockedIncrement(&g_saveInspectorRuns);
    InterlockedExchange(&g_lastInspectOk, 1);
}


static DWORD GetSaveFileSize(const char* name)
{
    if (name == NULL || name[0] == 0) return 0;
    char nameEss[160];
    strncpy(nameEss, name, sizeof(nameEss) - 1);
    nameEss[sizeof(nameEss) - 1] = 0;
    size_t nl = strlen(nameEss);
    if (nl < 4 || _stricmp(nameEss + nl - 4, ".ess") != 0)
    {
        if (nl + 4 < sizeof(nameEss)) strcat(nameEss, ".ess");
    }
    char full[400];
    BuildSavePath(nameEss, full, sizeof(full));
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(full, GetFileExInfoStandard, &fa)) return 0;
    return fa.nFileSizeLow;
}

// Размер самого свежего .ess в Saves\ (для автоимён).
static DWORD GetNewestSaveSize(void)
{
    char dir[320] = { 0 };
    char pat[360];
    GetCurrentDirectoryA(sizeof(dir) - 1, dir);
    _snprintf_s(pat, sizeof(pat), _TRUNCATE, "%s\\Saves\\*.ess", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD best = 0;
    FILETIME bestTime = { 0 };
    do
    {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            if (CompareFileTime(&fd.ftLastWriteTime, &bestTime) > 0)
            {
                bestTime = fd.ftLastWriteTime;
                best = fd.nFileSizeLow;
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return best;
}

// Memory snapshot (WorkingSet + Private, KB). SaveLoadCorrelator core (step 2).
static void SnapshotMem(DWORD* wsKb, DWORD* privKb)
{
    PROCESS_MEMORY_COUNTERS_EX mc = { 0 };
    mc.cb = sizeof(mc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mc, sizeof(mc)))
    {
        *wsKb = (DWORD)(mc.WorkingSetSize / 1024);
        *privKb = (DWORD)(mc.PrivateUsage / 1024);
    }
    else
    {
        *wsKb = 0;
        *privKb = 0;
    }
}

// Before/after snapshots (SaveLoadCorrelator, step 2).
static DWORD g_memBeforeSaveWsKb = 0;
static DWORD g_memBeforeSavePrivateKb = 0;
static DWORD g_memAfterSaveWsKb = 0;
static DWORD g_memAfterSavePrivateKb = 0;
static DWORD g_memAfterLoadWsKb = 0;
static DWORD g_memAfterLoadPrivateKb = 0;

// --- Детуры ---

// SAVE: bool __thiscall(this, const char* a2 /*имя*/, char* a3 /*заголовок окна*/).
static bool (__fastcall* pOriginal_SaveGame)(void* self, void* edxUnused, const char* a2, char* a3) = NULL;

static bool __fastcall Detour_SaveGame(void* self, void* edxUnused, const char* a2, char* a3)
{
    if (g_inSaveDetour) { if (pOriginal_SaveGame) return pOriginal_SaveGame(self, NULL, a2, a3); return false; }
    g_inSaveDetour = true;

    // G.7: имя и тип снимаем всегда — нужны и монитору, и сейв-инспектору.
    char name[128];
    name[0] = 0;
    SafeCopyStr((DWORD)(DWORD_PTR)a2, name, sizeof(name));
    const char* kind = ClassifySaveName(name);

    LONG n = 0;
    if (g_monitorEnabled)
    {
        n = InterlockedIncrement(&g_saves);
        SnapshotMem(&g_memBeforeSaveWsKb, &g_memBeforeSavePrivateKb);
    }
    double t0 = NowMs();
    bool result = false;
    if (pOriginal_SaveGame) result = pOriginal_SaveGame(self, NULL, a2, a3);
    if (g_monitorEnabled)
    {
        double t1 = NowMs();
        SnapshotMem(&g_memAfterSaveWsKb, &g_memAfterSavePrivateKb);
        LONG ms = (LONG)(t1 - t0);

        InterlockedExchangeAdd(&g_saveMs, ms);
        DWORD sz = (name[0] != 0) ? GetSaveFileSize(name) : GetNewestSaveSize();
        if (!result) InterlockedIncrement(&g_badSaves);

        if (name[0] != 0) SafeCopyStr((DWORD)(DWORD_PTR)name, g_lastSaveName, sizeof(g_lastSaveName));
        g_lastSaveSize = sz;

        if (InterlockedIncrement(&g_savesLogged) <= kSaveLogLimit)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("СОХРАНЕНИЕ #%d \"%s\" (%s): %d мс, файл %u байт%s.", "SAVE #%d \"%s\" (%s): %d ms, file %u bytes%s."),
                (int)n, (name[0] != 0) ? name : TEXT_RUEN("(автоимя)", "(auto-name)"), kind, (int)ms, sz,
                result ? "" : TEXT_RUEN(" НЕ УДАЛОСЬ", " FAILED"));
        }

        if ((int)n <= kSaveLogLimit)
        {
            DEEP_SCAN_LOG("  [corr] SAVE #%d: mem WS %+lld KB, Private %+lld KB.",
                (int)n,
                (long long)g_memAfterSaveWsKb - (long long)g_memBeforeSaveWsKb,
                (long long)g_memAfterSavePrivateKb - (long long)g_memBeforeSavePrivateKb);
        }
    }

    if (g_saveInspectorEnabled)
    {
        char inspPath[420];
        inspPath[0] = 0;
        if (name[0] != 0)
        {
            // Движок отдаёт quiksave/autosave БЕЗ расширения — дополняем ".ess".
            char nameEss[160];
            strncpy(nameEss, name, sizeof(nameEss) - 1);
            nameEss[sizeof(nameEss) - 1] = 0;
            size_t nl = strlen(nameEss);
            if (nl < 4 || _stricmp(nameEss + nl - 4, ".ess") != 0)
            {
                if (nl + 4 < sizeof(nameEss)) strcat(nameEss, ".ess");
            }
            BuildSavePath(nameEss, inspPath, sizeof(inspPath));
        }
        else GetNewestSavePath(inspPath, sizeof(inspPath));
        if (inspPath[0] != 0)
        {
            // Отложенный разбор: quiksave/autosave движок дописывает АСИНХРОННО
            // (файл в момент возврата из SaveGame ещё 0 байт) — разбор делает фоновый сэмплер.
            LONG qh = g_saveInspectorHead;
            LONG qt = g_saveInspectorTail;
            if (qh - qt >= K_SAVE_INSP_QUEUE)
            {
                InterlockedIncrement(&g_saveInspectorDropped);
            }
            else
            {
                strncpy(g_saveInspectorQueue[qh % K_SAVE_INSP_QUEUE], inspPath, 419);
                g_saveInspectorQueue[qh % K_SAVE_INSP_QUEUE][419] = 0;
                InterlockedExchange(&g_saveInspectorHead, qh + 1);
            }
        }
    }

    g_inSaveDetour = false;
    return result;
}

// LOAD: char __thiscall(this /*мир*/, int a2 /*имя сейва, NULL/пусто = Quiksave.ess*/).
static char (__fastcall* pOriginal_LoadGame)(void* self, void* edxUnused, int a2) = NULL;
// G.9: тот же LoadGame, но из ГЛАВНОГО МЕНЮ (отдельная функция движка, VA 0x4C4EB0).
static char (__fastcall* pOriginal_LoadGameMenu)(void* self, void* edxUnused, int a2) = NULL;

static char __fastcall Detour_LoadGame(void* self, void* edxUnused, int a2)
{
    if (g_inLoadDetour) { if (pOriginal_LoadGame) return pOriginal_LoadGame(self, NULL, a2); return 0; }
    g_inLoadDetour = true;

    char name[128];
    name[0] = 0;
    SafeCopyStr((DWORD)a2, name, sizeof(name));
    if (name[0] == 0) strncpy(name, "Quiksave.ess", sizeof(name) - 1);
    const char* kind = ClassifySaveName(name);

    LONG n = 0;
    if (g_monitorEnabled)
    {
        n = InterlockedIncrement(&g_loads);

        // Снимок памяти «до» + метка времени (перенос из MemoryMonitor; редкая точка, kernel32 ок).
        PROCESS_MEMORY_COUNTERS_EX mc = { 0 };
        mc.cb = sizeof(mc);
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mc, sizeof(mc)))
        {
            g_memBeforeLoadWsKb = (DWORD)(mc.WorkingSetSize / 1024);
            g_memBeforeLoadPrivateKb = (DWORD)(mc.PrivateUsage / 1024);
        }
        g_loadMarkTick = GetTickCount();
        InterlockedIncrement(&g_loadMarks);
    }

    double t0 = NowMs();
    char result = 0;
    if (pOriginal_LoadGame) result = pOriginal_LoadGame(self, NULL, a2);
    if (g_monitorEnabled)
    {
        double t1 = NowMs();
        SnapshotMem(&g_memAfterLoadWsKb, &g_memAfterLoadPrivateKb);
        LONG ms = (LONG)(t1 - t0);

        InterlockedExchangeAdd(&g_loadMs, ms);
        DWORD sz = GetSaveFileSize(name);
        if (result == 0) InterlockedIncrement(&g_badLoads);

        strncpy(g_lastLoadName, name, sizeof(g_lastLoadName) - 1);
        g_lastLoadName[sizeof(g_lastLoadName) - 1] = 0;
        g_lastLoadSize = sz;

        if (InterlockedIncrement(&g_loadsLogged) <= kSaveLoadLogLimit)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ЗАГРУЗКА #%d \"%s\" (%s): %d мс, файл %u байт%s.", "LOAD #%d \"%s\" (%s): %d ms, file %u bytes%s."),
                (int)n, name, kind, (int)ms, sz,
                (result == 0) ? TEXT_RUEN(" НЕ УДАЛОСЬ", " FAILED") : "");
        }

        if ((int)n <= kSaveLoadLogLimit)
        {
            DEEP_SCAN_LOG("  [corr] LOAD #%d: mem WS %+lld KB, Private %+lld KB (not returned after load).",
                (int)n,
                (long long)g_memAfterLoadWsKb - (long long)g_memBeforeLoadWsKb,
                (long long)g_memAfterLoadPrivateKb - (long long)g_memBeforeLoadPrivateKb);
        }
    }
    // G.5: гигиена куч - возвращаем ОС свободные страницы после теардауна мира.
    // G.7: работает по СВОЕМУ ключу (HeapHygiene), независимо от SaveLoadMonitor.
    if (g_hygieneEnabled) RunHeapHygiene();
    g_inLoadDetour = false;
    return result;
}

// G.9: загрузка сейва из ГЛАВНОГО МЕНЮ (0x4C4EB0). Движок зовёт её при «Загрузить»
// из главного меню; MWSE tes3.loadGame (кнопка «Продолжить» и др. моды) — тоже.
// Тело зеркалит Detour_LoadGame; общий гард g_inLoadDetour защищает от вложенности.
static char __fastcall Detour_LoadGameMenu(void* self, void* edxUnused, int a2)
{
    if (g_inLoadDetour) { if (pOriginal_LoadGameMenu) return pOriginal_LoadGameMenu(self, NULL, a2); return 0; }
    g_inLoadDetour = true;

    char name[128];
    name[0] = 0;
    SafeCopyStr((DWORD)a2, name, sizeof(name));
    if (name[0] == 0) strncpy(name, "Quiksave.ess", sizeof(name) - 1);
    const char* kind = ClassifySaveName(name);

    LONG n = 0;
    if (g_monitorEnabled)
    {
        n = InterlockedIncrement(&g_loads);

        // Снимок памяти «до» + метка времени (перенос из MemoryMonitor; редкая точка, kernel32 ок).
        PROCESS_MEMORY_COUNTERS_EX mc = { 0 };
        mc.cb = sizeof(mc);
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mc, sizeof(mc)))
        {
            g_memBeforeLoadWsKb = (DWORD)(mc.WorkingSetSize / 1024);
            g_memBeforeLoadPrivateKb = (DWORD)(mc.PrivateUsage / 1024);
        }
        g_loadMarkTick = GetTickCount();
        InterlockedIncrement(&g_loadMarks);
    }

    double t0 = NowMs();
    char result = 0;
    if (pOriginal_LoadGameMenu) result = pOriginal_LoadGameMenu(self, NULL, a2);
    if (g_monitorEnabled)
    {
        double t1 = NowMs();
        SnapshotMem(&g_memAfterLoadWsKb, &g_memAfterLoadPrivateKb);
        LONG ms = (LONG)(t1 - t0);

        InterlockedExchangeAdd(&g_loadMs, ms);
        DWORD sz = GetSaveFileSize(name);
        if (result == 0) InterlockedIncrement(&g_badLoads);

        strncpy(g_lastLoadName, name, sizeof(g_lastLoadName) - 1);
        g_lastLoadName[sizeof(g_lastLoadName) - 1] = 0;
        g_lastLoadSize = sz;

        if (InterlockedIncrement(&g_loadsLogged) <= kSaveLoadLogLimit)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ЗАГРУЗКА #%d \"%s\" (%s) [главное меню]: %d мс, файл %u байт%s.", "LOAD #%d \"%s\" (%s) [main menu]: %d ms, file %u bytes%s."),
                (int)n, name, kind, (int)ms, sz,
                (result == 0) ? TEXT_RUEN(" НЕ УДАЛОСЬ", " FAILED") : "");
        }

        if ((int)n <= kSaveLoadLogLimit)
        {
            DEEP_SCAN_LOG("  [corr] LOAD #%d: mem WS %+lld KB, Private %+lld KB (not returned after load).",
                (int)n,
                (long long)g_memAfterLoadWsKb - (long long)g_memBeforeLoadWsKb,
                (long long)g_memAfterLoadPrivateKb - (long long)g_memBeforeLoadPrivateKb);
        }
    }
    // G.7: гигиена куч по СВОЕМУ ключу (HeapHygiene), независимо от SaveLoadMonitor.
    if (g_hygieneEnabled) RunHeapHygiene();
    g_inLoadDetour = false;
    return result;
}
// --- Фоновый сэмплер (перенос из MemoryMonitor) ---
static DWORD WINAPI SaveLoadSamplerThread(LPVOID)
{
    for (;;)
    {
        for (int i = 0; i < 10 && g_slSamplerRun; ++i) Sleep(1000);
        if (!g_slSamplerRun) break;

        PROCESS_MEMORY_COUNTERS_EX mc = { 0 };
        mc.cb = sizeof(mc);
        if (!K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mc, sizeof(mc)))
            continue;

        DWORD wsKb = (DWORD)(mc.WorkingSetSize / 1024);
        DWORD privKb = (DWORD)(mc.PrivateUsage / 1024);

        LONG marks = InterlockedCompareExchange(&g_loadMarks, 0, 0);
        if (marks != g_seenLoadMarks)
        {
            g_seenLoadMarks = marks;
            long long notReturned = (long long)wsKb - (long long)g_memBeforeLoadWsKb;
            DEEP_SCAN_LOG(TEXT_RUEN("=== ОТМЕТКА ПОСЛЕ LOAD #%d (начат +%u с назад): WorkingSet=%u КБ, Private=%u КБ | до загрузки: WS=%u, Private=%u | НЕ ВЕРНУЛОСЬ после Load: %+lld КБ ===",
                "=== POST-LOAD MARK #%d (started +%u s ago): WorkingSet=%u KB, Private=%u KB | before load: WS=%u, Private=%u | NOT RETURNED after Load: %+lld KB ==="),
                (int)marks, (GetTickCount() - g_loadMarkTick) / 1000, wsKb, privKb,
                g_memBeforeLoadWsKb, g_memBeforeLoadPrivateKb, notReturned);
        }

        for (;;)
        {
            LONG qt = g_saveInspectorTail;
            if (qt >= g_saveInspectorHead) break;
            InterlockedExchange(&g_lastInspectOk, 0);
            InspectSaveFile(g_saveInspectorQueue[qt % K_SAVE_INSP_QUEUE]);
            if (!g_lastInspectOk) break;
            InterlockedExchange(&g_saveInspectorTail, qt + 1);
        }

        InterlockedIncrement(&g_slSamplerCount);
        g_lastSampleWsKb = wsKb;
    }
    return 0;
}

// G.5: гигиена куч после теардауна мира. Замеряем PrivateUsage до/после.
static void RunHeapHygiene(void)
{
    PROCESS_MEMORY_COUNTERS_EX mcBefore = { 0 };
    mcBefore.cb = sizeof(mcBefore);
    K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mcBefore, sizeof(mcBefore));

    DWORD want = GetProcessHeaps(0, NULL);
    if (want > 64) want = 64;
    HANDLE heaps[64];
    DWORD got = GetProcessHeaps(want, heaps);
    for (DWORD i = 0; i < got; ++i)
    {
        HeapCompact(heaps[i], 0);
        HeapSetInformation(heaps[i], HeapOptimizeResources, NULL, 0);
    }
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    PROCESS_MEMORY_COUNTERS_EX mcAfter = { 0 };
    mcAfter.cb = sizeof(mcAfter);
    K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mcAfter, sizeof(mcAfter));

    long long freed = (long long)(mcBefore.PrivateUsage / 1024) - (long long)(mcAfter.PrivateUsage / 1024);
    InterlockedIncrement(&g_hygieneRuns);
    if (freed > 0) InterlockedExchangeAdd(&g_hygieneFreedKb, (LONG)freed);
    DEEP_SCAN_LOG(TEXT_RUEN("  [hyg] Гигиена куч после Load: куч = %d, Private %+lld КБ (сессия: чисток %d, возвращено %d КБ).",
        "  [hyg] Heap hygiene after Load: heaps = %d, Private %+lld KB (session: cleans %d, returned %d KB)."),
        (int)got, freed, (int)g_hygieneRuns, (int)g_hygieneFreedKb);
}

// --- Установка хука с верификацией (паттерн проекта) ---
static bool SlInstallHook(const char* hookName, DWORD rva, const unsigned char* sig, size_t sigLen, LPVOID detour, LPVOID* pOriginal)
{
    if (rva == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук «%s» не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), hook \"%s\" not installed."), (int)mw_version, hookName);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    for (size_t i = 0; i < sigLen; ++i)
    {
        if (fn[i] != sig[i])
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук «%s» НЕ установлен.", "  -> BYTE VERIFICATION ERROR: RVA 0x%X did not match the signature! Hook \"%s\" NOT installed."), rva, hookName);
            return false;
        }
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

// --- Init / Shutdown ---

void InitSaveLoadMonitor()
{
    // G.7: ТРИ НЕЗАВИСИМЫХ ключа. SaveLoadMonitor=1 включает собственно мониторинг
    // (статистика save/load, отметки памяти, сэмплер); HeapHygiene=1 и
    // SaveInspector=1 работают сами по себе. Читаем ДО гардов — в лог всегда
    // попадает реальное состояние, даже когда всё выключено.
    g_monitorEnabled = (GetPrivateProfileIntA("DeepScanner", "SaveLoadMonitor", 0, ".\\Angel.ini") != 0);
    g_hygieneEnabled = (GetPrivateProfileIntA("DeepScanner", "HeapHygiene", 0, ".\\Angel.ini") != 0) ? 1 : 0;
    g_saveInspectorEnabled = (GetPrivateProfileIntA("DeepScanner", "SaveInspector", 0, ".\\Angel.ini") != 0) ? 1 : 0;

    if (g_slInitialized || pOriginal_SaveGame != NULL || pOriginal_LoadGame != NULL || pOriginal_LoadGameMenu != NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    if (!g_minHookInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MinHook не инициализирован Ядром Сканера! Хуки не установлены.", "  -> ERROR: MinHook is not initialized by the Scanner Core! Hooks not installed."));
        return;
    }

    // G.7: какие хуки реально нужны включённым частям.
    bool needSaveHook = g_monitorEnabled || g_saveInspectorEnabled; // SaveGame: монитор или инспектор
    bool needLoadHook = g_monitorEnabled || g_hygieneEnabled;       // LoadGame: монитор или гигиена куч
    bool needSampler  = g_monitorEnabled || g_saveInspectorEnabled; // сэмплер: отметки Load + очередь инспектора

    if (!needSaveHook && !needLoadHook && !needSampler)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> SaveLoadMonitor=0, HeapHygiene=0, SaveInspector=0 — все части выключены, хуки не ставлю.",
            "  -> SaveLoadMonitor=0, HeapHygiene=0, SaveInspector=0 — all parts disabled, no hooks installed."));
        return;
    }

    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Save/Load-части: монитор=%d, гигиена куч=%d, сейв-инспектор=%d.",
        "Initializing Save/Load part: monitor=%d, heap hygiene=%d, save inspector=%d."),
        (int)g_monitorEnabled, (int)g_hygieneEnabled, (int)g_saveInspectorEnabled);

    // Сброс счётчиков.
    InterlockedExchange(&g_saves, 0);
    InterlockedExchange(&g_loads, 0);
    InterlockedExchange(&g_badSaves, 0);
    InterlockedExchange(&g_badLoads, 0);
    InterlockedExchange(&g_saveMs, 0);
    InterlockedExchange(&g_loadMs, 0);
    InterlockedExchange(&g_savesLogged, 0);
    InterlockedExchange(&g_loadsLogged, 0);
    g_lastSaveName[0] = 0;
    g_lastLoadName[0] = 0;
    g_lastSaveSize = 0;
    g_lastLoadSize = 0;
    g_loadMarks = 0;
    g_seenLoadMarks = 0;
    g_loadMarkTick = 0;
    g_slSamplerCount = 0;
    g_lastSampleWsKb = 0;
    InterlockedExchange(&g_hygieneRuns, 0);
    InterlockedExchange(&g_hygieneFreedKb, 0);
    InterlockedExchange(&g_saveInspectorRuns, 0);
    InterlockedExchange(&g_saveInspectorHead, 0);
    InterlockedExchange(&g_saveInspectorTail, 0);
    InterlockedExchange(&g_saveInspectorDropped, 0);

    if (needSaveHook)
    {
        if (!SlInstallHook("SaveGame", SaveRva(), SaveSig(), 16, (LPVOID)&Detour_SaveGame, (LPVOID*)&pOriginal_SaveGame))
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ВНИМАНИЕ: хук SaveGame НЕ установлен.", "  -> WARNING: SaveGame hook NOT installed."));
        }
    }
    if (needLoadHook)
    {
        if (!SlInstallHook("LoadGame", LoadRva(), LoadSig(), 16, (LPVOID)&Detour_LoadGame, (LPVOID*)&pOriginal_LoadGame))
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ВНИМАНИЕ: хук LoadGame НЕ установлен.", "  -> WARNING: LoadGame hook NOT installed."));
        }
        // G.9: вторая точка входа загрузки — из главного меню (0x4C4EB0, только MB).
        if (LoadMenuRva() != 0)
        {
            if (!SlInstallHook("LoadGameMenu", LoadMenuRva(), LoadMenuSig(), 16, (LPVOID)&Detour_LoadGameMenu, (LPVOID*)&pOriginal_LoadGameMenu))
            {
                DEEP_SCAN_LOG(TEXT_RUEN("  -> ВНИМАНИЕ: хук LoadGameMenu (главное меню) НЕ установлен.", "  -> WARNING: LoadGameMenu (main menu) hook NOT installed."));
            }
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук LoadGameMenu (главное меню) пропущен — адрес неизвестен для этой версии движка.", "  -> LoadGameMenu (main menu) hook skipped — address unknown for this engine version."));
        }
    }

    // Фоновый сэмплер отметок Load (раз в 10 с) + очередь сейв-инспектора.
    if (needSampler)
    {
        g_slSamplerRun = true;
        g_slSamplerStartTick = GetTickCount();
        g_slSamplerThread = CreateThread(NULL, 0, SaveLoadSamplerThread, NULL, 0, NULL);
        if (g_slSamplerThread)
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Фоновый сэмплер отметок Load запущен (интервал 10 с).", "  -> Background Load-mark sampler started (10 s interval)."));
        else
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: не удалось создать поток сэмплера!", "  -> ERROR: failed to create the sampler thread!"));
    }

    g_slInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("Save/Load-часть активна: хук SaveGame %s, хук LoadGame %s, сэмплер %s.",
        "Save/Load part active: SaveGame hook %s, LoadGame hook %s, sampler %s."),
        needSaveHook ? TEXT_RUEN("установлен", "installed") : TEXT_RUEN("пропущен", "skipped"),
        needLoadHook ? TEXT_RUEN("установлен", "installed") : TEXT_RUEN("пропущен", "skipped"),
        needSampler ? TEXT_RUEN("запущен", "started") : TEXT_RUEN("пропущен", "skipped"));
}

void ShutdownSaveLoadMonitor()
{
    if (!g_slInitialized && pOriginal_SaveGame == NULL && pOriginal_LoadGame == NULL && pOriginal_LoadGameMenu == NULL)
        return;

    DEEP_SCAN_LOG(TEXT_RUEN("ОТКЛЮЧЕНИЕ SAVE/LOAD-ЧАСТИ:", "SHUTTING DOWN SAVE/LOAD PART:"));

    g_slInitialized = false;
    g_slSamplerRun = false;
    if (g_slSamplerThread)
    {
        WaitForSingleObject(g_slSamplerThread, 5000);
        CloseHandle(g_slSamplerThread);
        g_slSamplerThread = NULL;
    }

    HMODULE base = GetModuleHandleA(NULL);
    if (pOriginal_SaveGame)
    {
        LPVOID fn = (LPVOID)((unsigned char*)base + SaveRva());
        MH_DisableHook(fn);
        MH_RemoveHook(fn);
        pOriginal_SaveGame = NULL;
    }
    if (pOriginal_LoadGame)
    {
        LPVOID fn = (LPVOID)((unsigned char*)base + LoadRva());
        MH_DisableHook(fn);
        MH_RemoveHook(fn);
        pOriginal_LoadGame = NULL;
    }
    if (pOriginal_LoadGameMenu && LoadMenuRva() != 0)
    {
        LPVOID fn = (LPVOID)((unsigned char*)base + LoadMenuRva());
        MH_DisableHook(fn);
        MH_RemoveHook(fn);
        pOriginal_LoadGameMenu = NULL;
    }

    for (int drainAttempt = 0; drainAttempt < 6; ++drainAttempt)
    {
        for (;;)
        {
            LONG qt = g_saveInspectorTail;
            if (qt >= g_saveInspectorHead) break;
            InterlockedExchange(&g_lastInspectOk, 0);
            InspectSaveFile(g_saveInspectorQueue[qt % K_SAVE_INSP_QUEUE]);
            if (!g_lastInspectOk) break;
            InterlockedExchange(&g_saveInspectorTail, qt + 1);
        }
        if (g_saveInspectorTail >= g_saveInspectorHead) break;
        Sleep(500);
    }
    if (g_saveInspectorTail < g_saveInspectorHead)
        DEEP_SCAN_LOG(TEXT_RUEN("  Сейв-инспектор: не разобрано %d сейвов (файлы так и не освободились).", "  Save inspector: %d saves not parsed (files never freed up)."), (int)(g_saveInspectorHead - g_saveInspectorTail));

    if (g_monitorEnabled)
    {
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ СЕССИИ:", "SESSION SUMMARY:"));
    DEEP_SCAN_LOG(TEXT_RUEN("  Сохранений: %d (неудачных %d), суммарно %d мс; последнее: \"%s\" (%u байт)", "  Saves: %d (failed %d), %d ms total; last: \"%s\" (%u bytes)"),
        (int)g_saves, (int)g_badSaves, (int)g_saveMs,
        g_lastSaveName[0] ? g_lastSaveName : TEXT_RUEN("(нет)", "(none)"), g_lastSaveSize);
    DEEP_SCAN_LOG(TEXT_RUEN("  Загрузок: %d (неудачных %d), суммарно %d мс; последняя: \"%s\" (%u байт)", "  Loads: %d (failed %d), %d ms total; last: \"%s\" (%u bytes)"),
        (int)g_loads, (int)g_badLoads, (int)g_loadMs,
        g_lastLoadName[0] ? g_lastLoadName : TEXT_RUEN("(нет)", "(none)"), g_lastLoadSize);
    DEEP_SCAN_LOG(TEXT_RUEN("  Отметок Load за сессию: %d, сэмплов: %d", "  Load marks this session: %d, samples: %d"), (int)g_loadMarks, (int)g_slSamplerCount);
    }
    if (g_hygieneEnabled)
        DEEP_SCAN_LOG(TEXT_RUEN("  Гигиена куч: чисток %d, возвращено ОС %d КБ (Private).", "  Heap hygiene: cleans %d, %d KB returned to OS (Private)."), (int)g_hygieneRuns, (int)g_hygieneFreedKb);
    if (g_saveInspectorEnabled)
        DEEP_SCAN_LOG(TEXT_RUEN("  Сейв-инспектор: разборов %d, пропущено (очередь полна) %d.", "  Save inspector: parses %d, dropped (queue full) %d."), (int)g_saveInspectorRuns, (int)g_saveInspectorDropped);
    DEEP_SCAN_LOG(TEXT_RUEN("SAVE/LOAD-ЧАСТЬ ОТКЛЮЧЕНА.", "SAVE/LOAD PART SHUT DOWN."));
}

// A7: геттер флага «идёт загрузка сейва» для CellLoadMonitor (скип эвакуации при LoadGame).
long SaveLoadMonitor_IsLoadInProgress(void)
{
    return g_inLoadDetour ? 1 : 0;
}
