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
//   RVA: LOAD M 0xBE270 / MT 0xBFEC0 / MB 0xC4800; SAVE M 0xBDC60 / MT 0xBF910 / MB 0xC4250.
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

static void RunHeapHygiene(void); // определена ниже, перед SlInstallHook

// --- Сигнатуры (SEH-прологи 16 б, сняты в IDA 21.11.2026) ---
static const unsigned char kSaveSigM[16]  = { 0x6A,0xFF,0x68,0x7E,0x6B,0x71,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kSaveSigMT[16] = { 0x6A,0xFF,0x68,0x7E,0x34,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kSaveSigMB[16] = { 0x6A,0xFF,0x68,0xCE,0xC8,0x72,0x00,0x64,0xA1,0x00,0x00,0x00,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigM[16]  = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xC3,0x6B,0x71,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigMT[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0xC3,0x34,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kLoadSigMB[16] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x13,0xC9,0x72,0x00,0x50,0x64,0x89 };

static DWORD SaveRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0xBDC60;
    case MW_TRIBUNAL:  return 0xBF910;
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
    case MW_BLOODMOON: return 0xC4800;
    default: return 0;
    }
}

static const unsigned char* SaveSig(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kSaveSigM;
    case MW_TRIBUNAL:  return kSaveSigMT;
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
    if (name == NULL || name[0] == 0) return "quick (пустое имя = Quiksave)";
    // Quik / Savegame????.ess (рус. 1С генерит "Savegame0000.ess" для быстрого)
    if ((name[0] == 'Q' || name[0] == 'q') && (name[1] == 'u' || name[1] == 'U')) return "quick";
    if ((name[0] == 'S' || name[0] == 's') && (name[1] == 'a' || name[1] == 'A')) return "quick/auto (Savegame?)";
    if ((name[0] == 'a' || name[0] == 'A') && (name[1] == 'u' || name[1] == 'U')) return "auto";
    return "обычный";
}

// Полный путь сейва: CurrentDirectory\Saves\name[.ess].
static void BuildSavePath(const char* name, char* path, size_t pathSize)
{
    path[0] = 0;
    char dir[260] = { 0 };
    if (GetCurrentDirectoryA(sizeof(dir) - 1, dir) == 0) return;
    _snprintf_s(path, pathSize, _TRUNCATE, "%s\\Saves\\%s", dir, name);
}

// Размер файла сейва по имени (0 если нет).
static DWORD GetSaveFileSize(const char* name)
{
    if (name == NULL || name[0] == 0) return 0;
    char full[400];
    BuildSavePath(name, full, sizeof(full));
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

    LONG n = InterlockedIncrement(&g_saves);
    char name[128];
    name[0] = 0;
    SafeCopyStr((DWORD)(DWORD_PTR)a2, name, sizeof(name));
    const char* kind = ClassifySaveName(name);

    SnapshotMem(&g_memBeforeSaveWsKb, &g_memBeforeSavePrivateKb);
    double t0 = NowMs();
    bool result = false;
    if (pOriginal_SaveGame) result = pOriginal_SaveGame(self, NULL, a2, a3);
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
        DEEP_SCAN_LOG("СОХРАНЕНИЕ #%d \"%s\" (%s): %d мс, файл %u байт%s.",
            (int)n, (name[0] != 0) ? name : "(автоимя)", kind, (int)ms, sz,
            result ? "" : " НЕ УДАЛОСЬ");
    }

    if ((int)n <= kSaveLogLimit)
    {
        DEEP_SCAN_LOG("  [corr] SAVE #%d: mem WS %+lld KB, Private %+lld KB.",
            (int)n,
            (long long)g_memAfterSaveWsKb - (long long)g_memBeforeSaveWsKb,
            (long long)g_memAfterSavePrivateKb - (long long)g_memBeforeSavePrivateKb);
    }
    g_inSaveDetour = false;
    return result;
}

// LOAD: char __thiscall(this /*мир*/, int a2 /*имя сейва, NULL/пусто = Quiksave.ess*/).
static char (__fastcall* pOriginal_LoadGame)(void* self, void* edxUnused, int a2) = NULL;

static char __fastcall Detour_LoadGame(void* self, void* edxUnused, int a2)
{
    if (g_inLoadDetour) { if (pOriginal_LoadGame) return pOriginal_LoadGame(self, NULL, a2); return 0; }
    g_inLoadDetour = true;

    LONG n = InterlockedIncrement(&g_loads);
    char name[128];
    name[0] = 0;
    SafeCopyStr((DWORD)a2, name, sizeof(name));
    if (name[0] == 0) strncpy(name, "Quiksave.ess", sizeof(name) - 1);
    const char* kind = ClassifySaveName(name);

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

    double t0 = NowMs();
    char result = 0;
    if (pOriginal_LoadGame) result = pOriginal_LoadGame(self, NULL, a2);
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
        DEEP_SCAN_LOG("ЗАГРУЗКА #%d \"%s\" (%s): %d мс, файл %u байт%s.",
            (int)n, name, kind, (int)ms, sz,
            (result == 0) ? " НЕ УДАЛОСЬ" : "");
    }

    if ((int)n <= kSaveLoadLogLimit)
    {
        DEEP_SCAN_LOG("  [corr] LOAD #%d: mem WS %+lld KB, Private %+lld KB (not returned after load).",
            (int)n,
            (long long)g_memAfterLoadWsKb - (long long)g_memBeforeLoadWsKb,
            (long long)g_memAfterLoadPrivateKb - (long long)g_memBeforeLoadPrivateKb);
    }
    // G.5: гигиена куч - возвращаем ОС свободные страницы после теардауна мира.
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
            DEEP_SCAN_LOG("=== ОТМЕТКА ПОСЛЕ LOAD #%d (начат +%u с назад): WorkingSet=%u КБ, Private=%u КБ | до загрузки: WS=%u, Private=%u | НЕ ВЕРНУЛОСЬ после Load: %+lld КБ ===",
                (int)marks, (GetTickCount() - g_loadMarkTick) / 1000, wsKb, privKb,
                g_memBeforeLoadWsKb, g_memBeforeLoadPrivateKb, notReturned);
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
    DEEP_SCAN_LOG("  [hyg] Гигиена куч после Load: куч = %d, Private %+lld КБ (сессия: чисток %d, возвращено %d КБ).",
        (int)got, freed, (int)g_hygieneRuns, (int)g_hygieneFreedKb);
}

// --- Установка хука с верификацией (паттерн проекта) ---
static bool SlInstallHook(const char* hookName, DWORD rva, const unsigned char* sig, size_t sigLen, LPVOID detour, LPVOID* pOriginal)
{
    if (rva == 0)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук «%s» не установлен.", (int)mw_version, hookName);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    for (size_t i = 0; i < sigLen; ++i)
    {
        if (fn[i] != sig[i])
        {
            DEEP_SCAN_LOG("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук «%s» НЕ установлен.", rva, hookName);
            return false;
        }
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, detour, pOriginal);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_CreateHook («%s») = %d", hookName, (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MH_EnableHook («%s») = %d", hookName, (int)status);
        return false;
    }
    DEEP_SCAN_LOG("  -> Хук «%s» установлен (RVA 0x%X).", hookName, rva);
    return true;
}

// --- Init / Shutdown ---

void InitSaveLoadMonitor()
{
    DEEP_SCAN_LOG("Инициализация Монитора Сохранений/Загрузок...");
    if (g_slInitialized || pOriginal_SaveGame != NULL || pOriginal_LoadGame != NULL)
    {
        DEEP_SCAN_LOG("  -> Уже инициализирован, пропускаю.");
        return;
    }

    if (!g_minHookInitialized)
    {
        DEEP_SCAN_LOG("  -> ОШИБКА: MinHook не инициализирован Ядром Сканера! Хуки не установлены.");
        return;
    }

    g_hygieneEnabled = (GetPrivateProfileIntA("DeepScanner", "HeapHygiene", 0, ".\\Angel.ini") != 0) ? 1 : 0;
    if (g_hygieneEnabled) DEEP_SCAN_LOG("  -> Гигиена куч после Load: ВКЛЮЧЕНА.");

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

    if (!SlInstallHook("SaveGame", SaveRva(), SaveSig(), 16, (LPVOID)&Detour_SaveGame, (LPVOID*)&pOriginal_SaveGame))
    {
        DEEP_SCAN_LOG("  -> ВНИМАНИЕ: хук SaveGame НЕ установлен.");
    }
    if (!SlInstallHook("LoadGame", LoadRva(), LoadSig(), 16, (LPVOID)&Detour_LoadGame, (LPVOID*)&pOriginal_LoadGame))
    {
        DEEP_SCAN_LOG("  -> ВНИМАНИЕ: хук LoadGame НЕ установлен.");
    }

    // Фоновый сэмплер отметок Load (раз в 10 с).
    g_slSamplerRun = true;
    g_slSamplerStartTick = GetTickCount();
    g_slSamplerThread = CreateThread(NULL, 0, SaveLoadSamplerThread, NULL, 0, NULL);
    if (g_slSamplerThread)
        DEEP_SCAN_LOG("  -> Фоновый сэмплер отметок Load запущен (интервал 10 с).");
    else
        DEEP_SCAN_LOG("  -> ОШИБКА: не удалось создать поток сэмплера!");

    g_slInitialized = true;
    DEEP_SCAN_LOG("Монитор Сохранений/Загрузок активен: 2 хука (save/load) + сэмплер.");
}

void ShutdownSaveLoadMonitor()
{
    if (!g_slInitialized && pOriginal_SaveGame == NULL && pOriginal_LoadGame == NULL)
        return;

    DEEP_SCAN_LOG("ОТКЛЮЧЕНИЕ МОНИТОРА СОХРАНЕНИЙ/ЗАГРУЗОК:");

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

    DEEP_SCAN_LOG("ИТОГИ СЕССИИ:");
    DEEP_SCAN_LOG("  Сохранений: %d (неудачных %d), суммарно %d мс; последнее: \"%s\" (%u байт)",
        (int)g_saves, (int)g_badSaves, (int)g_saveMs,
        g_lastSaveName[0] ? g_lastSaveName : "(нет)", g_lastSaveSize);
    DEEP_SCAN_LOG("  Загрузок: %d (неудачных %d), суммарно %d мс; последняя: \"%s\" (%u байт)",
        (int)g_loads, (int)g_badLoads, (int)g_loadMs,
        g_lastLoadName[0] ? g_lastLoadName : "(нет)", g_lastLoadSize);
    DEEP_SCAN_LOG("  Отметок Load за сессию: %d, сэмплов: %d", (int)g_loadMarks, (int)g_slSamplerCount);
    if (g_hygieneEnabled)
        DEEP_SCAN_LOG("  Гигиена куч: чисток %d, возвращено ОС %d КБ (Private).", (int)g_hygieneRuns, (int)g_hygieneFreedKb);
    DEEP_SCAN_LOG("МОНИТОР СОХРАНЕНИЙ/ЗАГРУЗОК ОТКЛЮЧЕН.");
}

// A7: геттер флага «идёт загрузка сейва» для CellLoadMonitor (скип эвакуации при LoadGame).
long SaveLoadMonitor_IsLoadInProgress(void)
{
    return g_inLoadDetour ? 1 : 0;
}
