// src/3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"
#include "MinHook.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"

// Флаги для отладки и безопасного логирования
static volatile bool g_memoryMonitorInitialized = false;
static volatile bool g_inDetour = false; // Фаза 1.2: НЕ __declspec(thread)! Хук HeapAlloc вызывается из LdrpGetNewTlsVector
// (ntdll) ДО создания TLS-вектора потока: доступ к TLS-переменной внутри хука = чтение [fs:2Ch+idx*4]
// с нулевым __tls_array = AV C0000005 (краш всех 10 прогонов батареи 1.2g).

// Безопасная функция логирования БЕЗ рекурсии 
void SafeMemoryLog(const char* format, ...)
{
    // Защита от рекурсии - если мы уже внутри детора, не логируем
    if (g_inDetour) {
        return;
    }
    
    char buffer[2048]; // Увеличиваем буфер для полных сообщений
    va_list args;
    va_start(args, format);
    _vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, format, args);
    va_end(args);
    
    // Используем наш стандартный логгер, но с защитой от рекурсии
    g_inDetour = true;
    DEEP_SCAN_LOG("%s", buffer);
    g_inDetour = false;
}

// --- 1. Память для хранения оригинальных функций ---
typedef LPVOID(WINAPI* VIRTUALALLOC_T)(LPVOID, SIZE_T, DWORD, DWORD);
VIRTUALALLOC_T pOriginal_VirtualAlloc = NULL;
typedef LPVOID(WINAPI* HEAPALLOC_T)(HANDLE, DWORD, SIZE_T);
HEAPALLOC_T pOriginal_HeapAlloc = NULL;
typedef BOOL(WINAPI* VIRTUALFREE_T)(LPVOID, SIZE_T, DWORD);
VIRTUALFREE_T pOriginal_VirtualFree = NULL;
typedef BOOL(WINAPI* HEAPFREE_T)(HANDLE, DWORD, LPVOID);
HEAPFREE_T pOriginal_HeapFree = NULL;
// Фаза 1.4: детуры больше НЕ логируют каждую операцию (CRT в детуре HeapAlloc
// сдвигает карту кучи и проявляет баг игры + риск рекурсии). Вместо этого -
// лёгкие счётчики InterlockedIncrement (без CRT, без аллокаций, без гонок).
// Итоги пишутся один раз в ShutdownMemoryMonitor.
static volatile LONG g_vaCalls = 0;   // всего вызовов VirtualAlloc
static volatile LONG g_vaErrors = 0;  // из них неудачных
static volatile LONG g_vaBytes = 0;   // суммарно запрошено байт (Фаза 2.2)
static volatile LONG g_haCalls = 0;   // всего вызовов HeapAlloc
static volatile LONG g_haErrors = 0;  // из них неудачных
static volatile LONG g_haBytes = 0;   // суммарно запрошено байт (Фаза 2.2)
static volatile LONG g_hfCalls = 0;   // всего вызовов HeapFree (Фаза 2.2)
static volatile LONG g_hfErrors = 0;  // неудачных HeapFree = индикатор double-free (Фаза 2.2)
static volatile LONG g_vfCalls = 0;   // всего вызовов VirtualFree
static volatile LONG g_vfErrors = 0;  // из них неудачных
// Фаза 2.2: снимки памяти процесса в начале и конце сессии (рост кучи).
// Снимаются ВНЕ детуров (Init/Shutdown), поэтому здесь можно CRT.
static PROCESS_MEMORY_COUNTERS g_memStart = { 0 };
static PROCESS_MEMORY_COUNTERS g_memEnd = { 0 };

// ============================================================================
// HealthEngine3 G.2 (расширение MemoryMonitor):
//   1) гистограмма размеров (0-1К/1-4К/4-64К/64К-1М/>1М);
//   2) счётчики по потокам (256 слотов, прямой мап по (tid & 255));
//   3) «горячие сайты» частых аллокаций (64 слота по ((retAddr>>4) & 63));
//   4) стеки (CaptureStackBackTrace) для крупных аллокаций >= 64 КБ (кольцо 64);
//   5) детект «alloc без free»: мап адрес->сайт (8192 слота по ((addr>>3) & 8191));
//   6) отметки «до/после Load»: хук точки входа в загрузку движка + фоновый сэмплер.
// ВСЁ в детурах - только Interlocked + kernel32 (без CRT!), как в Фазе 1.4.
// ============================================================================

// (1) Гистограмма размеров
static volatile LONG g_histCount[5] = { 0, 0, 0, 0, 0 };
static volatile LONG g_histBytes[5] = { 0, 0, 0, 0, 0 };

static size_t HistBin(SIZE_T sz)
{
    if (sz <= 1024)     return 0;
    if (sz <= 4096)     return 1;
    if (sz <= 65536)    return 2;
    if (sz <= 1048576)  return 3;
    return 4;
}

// (2) Счётчики по потокам
static DWORD g_thrTid[256];
static volatile LONG g_thrAllocs[256];
static volatile LONG g_thrFrees[256];
static volatile LONG g_thrBytes[256];

// (3) Горячие сайты (частые аллокации) - по адресу возврата
static DWORD g_siteAddr[64];
static volatile LONG g_siteCount[64];
static volatile LONG g_siteBytes[64];

// (4) Крупные аллокации (>= 64 КБ) со стеками - кольцо на 64 записи
typedef struct _LargeAllocRec {
    DWORD tid;
    SIZE_T size;
    DWORD retAddr;
    DWORD nFrames;
    DWORD_PTR frames[12];
} LargeAllocRec;
static LargeAllocRec g_largeAllocs[64];
static volatile LONG g_largeAllocIdx = -1;

// (4b) HealthEngine3 G.4: сэмпл стеков аллокаций (каждый 256-й вызов) —
// полный стек частых (в т.ч. мелких) аллокаций, агрегация по хэшу стека.
// Итоги — в ShutdownMemoryMonitor (ТОП по байтам с полным стеком).
typedef struct _SampledSite {
    volatile LONG hash;     // хэш стека (0 = слот пуст)
    volatile LONG count;    // сколько раз встретился этот стек
    volatile LONG bytes;    // суммарно байт
    DWORD retAddr;          // сайт вызова (адрес возврата из детура)
    DWORD tid;              // поток-представитель
    DWORD nFrames;          // число кадров стека
    DWORD_PTR frames[12];   // сам стек
} SampledSite;
static SampledSite g_sampledSites[128];
static volatile LONG g_allocSeq = 0;   // счётчик всех аллокаций (для сэмпла 1/256)

// FNV-1a по кадрам стека (без CRT — вызывается из детуров).
static DWORD HashStack(const DWORD_PTR* frames, DWORD n)
{
    DWORD h = 2166136261u;
    for (DWORD i = 0; i < n; ++i)
    {
        DWORD v = (DWORD)frames[i];
        h ^= v;
        h *= 16777619u;
    }
    if (h == 0) h = 0x9E3779B9u; // избегаем значения 0 («пустой» слот)
    return h;
}

// (5) Детект «alloc без free»: 8192 слота, прямой мап по ((DWORD)addr >> 3) & 8191
typedef struct _AllocSlot {
    PVOID addr;
    DWORD size;
    DWORD retAddr;
    DWORD tid;
} AllocSlot;
static AllocSlot g_allocMap[8192];

// (6) Load-часть ПЕРЕНЕСЕНА в SaveLoadMonitor (G.3, 21.11.2026):
// хук точки входа Load, отметки «до/после Load», «НЕ ВЕРНУЛОСЬ после Load»
// теперь живут в Modules_organs\SaveLoadMonitor.cpp. Здесь остался только
// общий сэмплер WorkingSet.
static HANDLE g_samplerThread = NULL;
static volatile bool g_samplerRun = false;
static volatile LONG g_samplerCount = 0;
static DWORD g_samplerStartTick = 0;
static DWORD g_lastSampleWsKb = 0;

// Учёт одной успешной аллокации (ВСЁ без CRT - вызывается из детуров!).
// addr == NULL - только статистика (для VirtualAlloc адрес узнаём после вызова).
static void RecordAlloc(PVOID addr, SIZE_T size, DWORD retAddr)
{
    size_t bin = HistBin(size);
    InterlockedIncrement(&g_histCount[bin]);
    InterlockedExchangeAdd(&g_histBytes[bin], (LONG)size);
    DWORD tid = GetCurrentThreadId();
    DWORD tSlot = tid & 255;
    g_thrTid[tSlot] = tid;
    InterlockedIncrement(&g_thrAllocs[tSlot]);
    InterlockedExchangeAdd(&g_thrBytes[tSlot], (LONG)size);
    DWORD sSlot = (retAddr >> 4) & 63;
    g_siteAddr[sSlot] = retAddr;
    InterlockedIncrement(&g_siteCount[sSlot]);
    InterlockedExchangeAdd(&g_siteBytes[sSlot], (LONG)size);
    if (size >= 65536)
    {
        LONG idx = InterlockedIncrement(&g_largeAllocIdx) & 63;
        LargeAllocRec* rec = &g_largeAllocs[idx];
        rec->tid = tid;
        rec->retAddr = retAddr;
        rec->size = size;
        rec->nFrames = (DWORD)CaptureStackBackTrace(0, 12, (PVOID*)rec->frames, NULL);
    }

    // HealthEngine3 G.4: сэмпл стеков аллокаций (каждый 256-й вызов) —
    // полный стек частых (в т.ч. мелких) аллокаций, агрегация по хэшу стека.
    {
        LONG seq = InterlockedIncrement(&g_allocSeq);
        if ((seq & 255) == 0)
        {
            DWORD_PTR frames[12];
            DWORD nf = (DWORD)CaptureStackBackTrace(0, 12, (PVOID*)frames, NULL);
            DWORD h = HashStack(frames, nf);
            DWORD slot = h & 127;
            SampledSite* s = &g_sampledSites[slot];
            if (s->hash == (LONG)h)
            {
                InterlockedIncrement(&s->count);
                InterlockedExchangeAdd(&s->bytes, (LONG)size);
            }
            else if (InterlockedCompareExchange(&s->hash, (LONG)h, 0) == 0)
            {
                s->retAddr = retAddr;
                s->tid = tid;
                s->nFrames = nf;
                for (DWORD i = 0; i < nf; ++i) s->frames[i] = frames[i];
                s->count = 1;
                s->bytes = (LONG)size;
            }
        }
    }
    if (addr != NULL)
    {
        DWORD mSlot = ((DWORD)(DWORD_PTR)addr >> 3) & 8191;
        AllocSlot* slot = &g_allocMap[mSlot];
        slot->size = (DWORD)size;
        slot->retAddr = retAddr;
        slot->tid = tid;
        InterlockedExchangePointer(&slot->addr, addr);
    }
}

// Учёт одного успешного освобождения (без CRT).
static void RecordFree(PVOID addr)
{
    DWORD tid = GetCurrentThreadId();
    DWORD tSlot = tid & 255;
    g_thrTid[tSlot] = tid;
    InterlockedIncrement(&g_thrFrees[tSlot]);
    if (addr != NULL)
    {
        DWORD mSlot = ((DWORD)(DWORD_PTR)addr >> 3) & 8191;
        AllocSlot* slot = &g_allocMap[mSlot];
        if (slot->addr == addr)
        {
            slot->size = 0;
            InterlockedExchangePointer(&slot->addr, NULL);
        }
    }
}

// Точка входа в Load движка ПЕРЕНЕСЕНА в SaveLoadMonitor (G.3, 21.11.2026):
// сигнатуры, EngineLoadRva/Sig, pOriginal_EngineLoad и Detour_EngineLoad
// (снимок памяти «до» + метка) теперь в Modules_organs\SaveLoadMonitor.cpp.
// (RVA: M 0xBE270, MT 0xBFEC0, MB 0xC4800 — thiscall, SEH-пролог.)

// G.5: сторож по PrivateBytes (коммит) - popup-предупреждение в игре.
// Порог в МБ из [DeepScanner] WatchdogPrivateMB (0 = выключен);
// гистерезис: взвод на 256 МБ ниже порога; кулдаун 60 с.
static volatile LONG g_watchdogThresholdMb = 0;
static volatile LONG g_watchdogWarnings = 0;
static volatile LONG g_watchdogPending = 0;   // запрос на внутриигровой попап (снимает ScriptMonitor-тик)
static volatile LONG g_watchdogArmed = 1;
static DWORD g_watchdogLastWarnTick = 0;

// Фоновый сэмплер: раз в 10 с - WorkingSet/PrivateBytes («график» роста) +
// проверка отметок Load («после Load» - сколько памяти не вернулось).
static DWORD WINAPI MemorySamplerThread(LPVOID)
{
    for (;;)
    {
        for (int i = 0; i < 10 && g_samplerRun; ++i) Sleep(1000);
        if (!g_samplerRun) break;

        PROCESS_MEMORY_COUNTERS_EX mc = { 0 };
        mc.cb = sizeof(mc);
        if (!K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&mc, sizeof(mc)))
            continue;

        DWORD wsKb = (DWORD)(mc.WorkingSetSize / 1024);
        DWORD privKb = (DWORD)(mc.PrivateUsage / 1024);
        long long delta = (long long)wsKb - (long long)g_lastSampleWsKb;

        LONG n = InterlockedIncrement(&g_samplerCount);
        SafeMemoryLog(TEXT_RUEN("СЭМПЛЕР[#%d, +%u с]: WorkingSet=%u КБ, Private=%u КБ, дельта с прошлого сэмпла=%+lld КБ", "SAMPLER[#%d, +%u s]: WorkingSet=%u KB, Private=%u KB, delta from previous sample=%+lld KB"),
            (int)n, (GetTickCount() - g_samplerStartTick) / 1000, wsKb, privKb, delta);
        g_lastSampleWsKb = wsKb;

        // G.5: сторож по PrivateBytes (коммит). Флаг ставим тут (поток сэмплера),
        // а ВНУТРИИГРОВОЙ попап показывает главный поток (Detour_ScriptTick) -
        // системный MessageBox замораживал игру и пользователь попросил
        // окошко в стиле LAlt-переключателя раскладки (game_popup_print).
        LONG thresholdMb = InterlockedCompareExchange(&g_watchdogThresholdMb, 0, 0);
        if (thresholdMb > 0)
        {
            LONG privMb = (LONG)(privKb / 1024);
            if (g_watchdogArmed && privMb > thresholdMb)
            {
                DWORD nowTick = GetTickCount();
                if (nowTick - g_watchdogLastWarnTick > 60000)
                {
                    g_watchdogLastWarnTick = nowTick;
                    InterlockedExchange(&g_watchdogArmed, 0);
                    InterlockedIncrement(&g_watchdogWarnings);
                    InterlockedExchange(&g_watchdogPending, 1);
                    SafeMemoryLog(TEXT_RUEN("СТОРОЖ ПАМЯТИ: Private %d МБ превысил порог %d МБ - запрошен внутриигровой попап.", "MEMORY WATCHDOG: Private %d MB exceeded the %d MB threshold - in-game popup requested."),
                        (int)privMb, (int)thresholdMb);
                }
            }
            else if (!g_watchdogArmed && privMb < thresholdMb - 256)
            {
                InterlockedExchange(&g_watchdogArmed, 1);
            }
        }
    }
    return 0;
}

// Установка хука на функцию движка с верификацией байтов (паттерн TextureMonitor).
static bool MemInstallEngineHook(const char* hookName, DWORD rva, const unsigned char* sig, size_t sigLen, LPVOID detour, LPVOID* pOriginal)
{
    if (rva == 0)
    {
        SafeMemoryLog(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук «%s» не установлен.", "  -> ERROR: unknown engine version (mw_version=%d), hook «%s» not installed."), (int)mw_version, hookName);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    for (size_t i = 0; i < sigLen; ++i)
    {
        if (fn[i] != sig[i])
        {
            SafeMemoryLog(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук «%s» НЕ установлен.", "  -> BYTE VERIFICATION ERROR: RVA 0x%X did not match the signature! Hook «%s» NOT installed."), rva, hookName);
            return false;
        }
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, detour, pOriginal);
    if (status != MH_OK)
    {
        SafeMemoryLog(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook («%s») = %d", "  -> ERROR: MH_CreateHook («%s») = %d"), hookName, (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        SafeMemoryLog(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook («%s») = %d", "  -> ERROR: MH_EnableHook («%s») = %d"), hookName, (int)status);
        return false;
    }
    SafeMemoryLog(TEXT_RUEN("  -> Хук «%s» установлен (RVA 0x%X).", "  -> Hook «%s» installed (RVA 0x%X)."), hookName, rva);
    return true;
}

// Разрешение адреса в «модуль+смещение» (только в Shutdown, CRT допустим).
static void ResolveAddress(DWORD addr, char* out, size_t outSize)
{
    out[0] = 0;
    HMODULE mods[256];
    DWORD cbNeeded = 0;
    DWORD n = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &cbNeeded))
        n = cbNeeded / sizeof(HMODULE);
    for (DWORD i = 0; i < n; ++i)
    {
        MODULEINFO mi;
        if (!GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi))) continue;
        DWORD base = (DWORD)(DWORD_PTR)mi.lpBaseOfDll;
        if (addr >= base && addr < base + mi.SizeOfImage)
        {
            char name[MAX_PATH];
            GetModuleFileNameA(mods[i], name, MAX_PATH);
            const char* baseName = name;
            for (const char* p = name; *p; ++p) if (*p == '\\' || *p == '/') baseName = p + 1;
            _snprintf_s(out, outSize, _TRUNCATE, "%s+0x%X", baseName, addr - base);
            return;
        }
    }
    _snprintf_s(out, outSize, _TRUNCATE, "0x%X", addr);
}

typedef struct { DWORD key; long long value; } TopEntry;

// Вставка в ТОП (по убыванию value); key = индекс слота (уникальный).
static void InsertTop(TopEntry* top, int cap, DWORD key, long long value)
{
    int i = 0;
    for (; i < cap; ++i) if (value > top[i].value) break;
    if (i >= cap) return;
    for (int j = cap - 1; j > i; --j) top[j] = top[j - 1];
    top[i].key = key;
    top[i].value = value;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_VirtualAlloc(LPVOID lpAddress, SIZE_T dwSize, DWORD flAllocationType, DWORD flProtect)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура
    // (хук вызывается и из ранней инициализации потоков, где CRT опасен).
    DWORD ret = (DWORD)_ReturnAddress();
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vaCalls);
        InterlockedExchangeAdd(&g_vaBytes, (LONG)dwSize);
    }
    LPVOID result = pOriginal_VirtualAlloc(lpAddress, dwSize, flAllocationType, flProtect);
    if (result == NULL && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vaErrors);
    }
    else if (result != NULL && g_memoryMonitorInitialized) {
        RecordAlloc(result, dwSize, ret); // HealthEngine3 G.2
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_HeapAlloc
// --------------------------------------------------------------------------
// НАШ ШПИОН для HeapAlloc.
/////////////////////////////////////////////////////////////////////////////
static LPVOID WINAPI Detour_HeapAlloc(HANDLE hHeap, DWORD dwFlags, SIZE_T dwBytes)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура
    // (хук вызывается и из LdrpGetNewTlsVector ДО создания TLS-вектора потока).
    DWORD ret = (DWORD)_ReturnAddress();
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_haCalls);
        InterlockedExchangeAdd(&g_haBytes, (LONG)dwBytes); // Фаза 2.2
    }
    LPVOID result = pOriginal_HeapAlloc(hHeap, dwFlags, dwBytes);
    if (result == NULL && g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_haErrors);
    }
    else if (result != NULL && g_memoryMonitorInitialized) {
        RecordAlloc(result, dwBytes, ret); // HealthEngine3 G.2
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_HeapFree
// --------------------------------------------------------------------------
// Фаза 2.2: шпион для HeapFree. Неудачный HeapFree почти всегда означает
// double-free или освобождение чужого/битого указателя - ценный сигнал
// для диагностики повреждений кучи.
/////////////////////////////////////////////////////////////////////////////
static BOOL WINAPI Detour_HeapFree(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem)
{
    BOOL result = pOriginal_HeapFree(hHeap, dwFlags, lpMem);
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_hfCalls);
        if (result) RecordFree(lpMem); // HealthEngine3 G.2
        else InterlockedIncrement(&g_hfErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_VirtualFree
// --------------------------------------------------------------------------
// НАШ ШПИОН для VirtualFree.
/////////////////////////////////////////////////////////////////////////////
static BOOL WINAPI Detour_VirtualFree(LPVOID lpAddress, SIZE_T dwSize, DWORD dwFreeType)
{
    // Фаза 1.4: только лёгкий счётчик. Никакого CRT/логирования внутри детура.
    BOOL result = pOriginal_VirtualFree(lpAddress, dwSize, dwFreeType);
    if (g_memoryMonitorInitialized) {
        InterlockedIncrement(&g_vfCalls);
        if (result) RecordFree(lpAddress); // HealthEngine3 G.2
        else InterlockedIncrement(&g_vfErrors);
    }
    return result;
}
/////////////////////////////////////////////////////////////////////////////
// InitMemoryMonitor
// --------------------------------------------------------------------------
// Активирует "шпионов" за памятью.
/////////////////////////////////////////////////////////////////////////////
// G.5: авто-порог сторожа по PE-хидеру exe: флаг Large Address Aware
// (MCP-патч 4 ГБ) -> 3500 МБ; чистый exe (2 ГБ) -> 1900 МБ.
static LONG DetectWatchdogDefaultMb(void)
{
    LONG def = 1900;
    __try
    {
        HMODULE exe = GetModuleHandleA(NULL);
        IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)exe;
        if (IsBadReadPtr(dos, sizeof(IMAGE_DOS_HEADER))) return def;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((BYTE*)exe + dos->e_lfanew);
        if (IsBadReadPtr(nt, sizeof(IMAGE_NT_HEADERS))) return def;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE)
            return (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) ? 3500 : 1900;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return def;
}

void InitMemoryMonitor()
{
    // ДЕТАЛЬНОЕ ЛОГИРОВАНИЕ ИНИЦИАЛИЗАЦИИ
    SafeMemoryLog("================================================");
    SafeMemoryLog(TEXT_RUEN(" ИНИЦИАЛИЗАЦИЯ МОНИТОРА ПАМЯТИ - НАЧАЛО", " MEMORY MONITOR INITIALIZATION - START"));
    SafeMemoryLog("================================================");
    
    // Фаза 2.2: снимок памяти процесса ДО начала мониторинга (рост кучи).
    g_memStart.cb = sizeof(g_memStart);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &g_memStart, sizeof(g_memStart)))
    {
        SafeMemoryLog(TEXT_RUEN("Память процесса на старте: %u КБ (пик: %u КБ)", "Process memory at start: %u KB (peak: %u KB)"),
            (unsigned)(g_memStart.WorkingSetSize / 1024), (unsigned)(g_memStart.PeakWorkingSetSize / 1024));
    }
    
    // G.5: сторож по PrivateBytes (порог в МБ). 0/нет ключа = авто-порог по PE-хидеру:
    // LAA-флаг (MCP-патч, 4 ГБ) -> 3500 МБ; без LAA (чистый exe, 2 ГБ) -> 1900 МБ.
    g_watchdogThresholdMb = GetPrivateProfileIntA("DeepScanner", "WatchdogPrivateMB", 0, ".\\Angel.ini");
    if (g_watchdogThresholdMb <= 0)
    {
        g_watchdogThresholdMb = DetectWatchdogDefaultMb();
        SafeMemoryLog(TEXT_RUEN("Сторож памяти: авто-порог %d МБ PrivateBytes (по PE-хидеру exe).", "Memory watchdog: auto-threshold %d MB PrivateBytes (from exe PE header)."), (int)g_watchdogThresholdMb);
    }
    else
    {
        SafeMemoryLog(TEXT_RUEN("Сторож памяти: порог %d МБ PrivateBytes (из Angel.ini).", "Memory watchdog: threshold %d MB PrivateBytes (from Angel.ini)."), (int)g_watchdogThresholdMb);
    }

    // MinHook инициализируется ТОЛЬКО Ядром Сканера (синглтон, Фаза 1.2).
    // Здесь мы лишь проверяем флаг готовности и не трогаем MH_Initialize.
    SafeMemoryLog(TEXT_RUEN("1. MinHook готов (инициализирован Ядром Сканера).", "1. MinHook ready (initialized by Scanner Core)."));
    
    if (!g_minHookInitialized) {
        SafeMemoryLog(TEXT_RUEN(" ОШИБКА: MinHook не инициализирован Ядром Сканера! Хуки не установлены.", " ERROR: MinHook not initialized by Scanner Core! Hooks not installed."));
        return;
    }
    
    // Сбрасываем счётчики перед новой сессией мониторинга (Фаза 1.4).
    InterlockedExchange(&g_vaCalls, 0);
    InterlockedExchange(&g_vaErrors, 0);
    InterlockedExchange(&g_vaBytes, 0);
    InterlockedExchange(&g_haCalls, 0);
    InterlockedExchange(&g_haErrors, 0);
    InterlockedExchange(&g_haBytes, 0);
    InterlockedExchange(&g_hfCalls, 0);
    InterlockedExchange(&g_hfErrors, 0);
    InterlockedExchange(&g_vfCalls, 0);
    InterlockedExchange(&g_vfErrors, 0);
    
    // HealthEngine3 G.2: сброс новых структур.
    for (int i = 0; i < 5; ++i) { g_histCount[i] = 0; g_histBytes[i] = 0; }
    memset(g_thrTid, 0, sizeof(g_thrTid));
    for (int i = 0; i < 256; ++i) { g_thrAllocs[i] = 0; g_thrFrees[i] = 0; g_thrBytes[i] = 0; }
    for (int i = 0; i < 64; ++i) { g_siteAddr[i] = 0; g_siteCount[i] = 0; g_siteBytes[i] = 0; }
    memset(g_largeAllocs, 0, sizeof(g_largeAllocs));
    g_largeAllocIdx = -1;
    memset(g_allocMap, 0, sizeof(g_allocMap));
    memset(g_sampledSites, 0, sizeof(g_sampledSites));
    g_allocSeq = 0;
    g_samplerCount = 0;
    InterlockedExchange(&g_watchdogWarnings, 0);
    g_watchdogLastWarnTick = 0;
    InterlockedExchange(&g_watchdogArmed, 1);
    
    // Создаём и включаем хуки
    MH_STATUS status;
    
    // 1. VirtualAlloc
    status = MH_CreateHook(&VirtualAlloc, &Detour_VirtualAlloc, reinterpret_cast<LPVOID*>(&pOriginal_VirtualAlloc));
    SafeMemoryLog(TEXT_RUEN("2. Создание хука VirtualAlloc: статус = %d", "2. Creating VirtualAlloc hook: status = %d"), status);
    
    status = MH_EnableHook(&VirtualAlloc);
    SafeMemoryLog(TEXT_RUEN("3. Включение хука VirtualAlloc: статус = %d", "3. Enabling VirtualAlloc hook: status = %d"), status);
    
    // 2. HeapAlloc
    status = MH_CreateHook(&HeapAlloc, &Detour_HeapAlloc, reinterpret_cast<LPVOID*>(&pOriginal_HeapAlloc));
    SafeMemoryLog(TEXT_RUEN("4. Создание хука HeapAlloc: статус = %d", "4. Creating HeapAlloc hook: status = %d"), status);
    
    status = MH_EnableHook(&HeapAlloc);
    SafeMemoryLog(TEXT_RUEN("5. Включение хука HeapAlloc: статус = %d", "5. Enabling HeapAlloc hook: status = %d"), status);
    
    // 3. HeapFree (Фаза 2.2)
    status = MH_CreateHook(&HeapFree, &Detour_HeapFree, reinterpret_cast<LPVOID*>(&pOriginal_HeapFree));
    SafeMemoryLog(TEXT_RUEN("6. Создание хука HeapFree: статус = %d", "6. Creating HeapFree hook: status = %d"), status);
    
    status = MH_EnableHook(&HeapFree);
    SafeMemoryLog(TEXT_RUEN("7. Включение хука HeapFree: статус = %d", "7. Enabling HeapFree hook: status = %d"), status);
    
    // 4. VirtualFree
    status = MH_CreateHook(&VirtualFree, &Detour_VirtualFree, reinterpret_cast<LPVOID*>(&pOriginal_VirtualFree));
    SafeMemoryLog(TEXT_RUEN("8. Создание хука VirtualFree: статус = %d", "8. Creating VirtualFree hook: status = %d"), status);
    
    status = MH_EnableHook(&VirtualFree);
    SafeMemoryLog(TEXT_RUEN("9. Включение хука VirtualFree: статус = %d", "9. Enabling VirtualFree hook: status = %d"), status);
    
    // 5. Точка входа в Load движка ПЕРЕНЕСЕНА в SaveLoadMonitor (G.3, 21.11.2026):
    // отметки «до/после Load» и «НЕ ВЕРНУЛОСЬ после Load» теперь там.
    
    // 6. Запуск фонового сэмплера (раз в 10 с)
    g_samplerRun = true;
    g_samplerStartTick = GetTickCount();
    g_lastSampleWsKb = (DWORD)(g_memStart.WorkingSetSize / 1024);
    g_samplerThread = CreateThread(NULL, 0, MemorySamplerThread, NULL, 0, NULL);
    if (g_samplerThread)
        SafeMemoryLog(TEXT_RUEN("12. Фоновый сэмплер памяти запущен (интервал 10 с).", "12. Background memory sampler started (10 s interval)."));
    else
        SafeMemoryLog(TEXT_RUEN("12. ОШИБКА: не удалось создать поток сэмплера!", "12. ERROR: failed to create sampler thread!"));
    
    // ФИНАЛЬНЫЙ ФЛАГ И УВЕДОМЛЕНИЕ
    g_memoryMonitorInitialized = true;
    
    SafeMemoryLog("================================================");
    SafeMemoryLog(TEXT_RUEN(" МОНИТОР ПАМЯТИ УСПЕШНО АКТИВИРОВАН!", " MEMORY MONITOR ACTIVATED SUCCESSFULLY!"));
    SafeMemoryLog(TEXT_RUEN(" Перехвачено: VirtualAlloc, HeapAlloc, HeapFree, VirtualFree", " Intercepted: VirtualAlloc, HeapAlloc, HeapFree, VirtualFree"));
    SafeMemoryLog(TEXT_RUEN(" Готов к мониторингу ВСЕХ операций с памятью", " Ready to monitor ALL memory operations"));
    SafeMemoryLog("================================================");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownMemoryMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownMemoryMonitor()
{
    SafeMemoryLog("================================================");
    SafeMemoryLog(TEXT_RUEN("ОТКЛЮЧЕНИЕ МОНИТОРА ПАМЯТИ - НАЧАЛО", "SHUTTING DOWN MEMORY MONITOR - START"));
    SafeMemoryLog("================================================");
    
    g_memoryMonitorInitialized = false;
    
    // 0. Останавливаем сэмплер ДО снятия хуков (ждём до ~5 с; поток проверяет
    // флаг каждую секунду, поэтому завершится быстро).
    g_samplerRun = false;
    if (g_samplerThread)
    {
        WaitForSingleObject(g_samplerThread, 5000);
        CloseHandle(g_samplerThread);
        g_samplerThread = NULL;
    }
    
    // Отключаем и удаляем все хуки с детальным логированием
    MH_STATUS status;
    
    status = MH_DisableHook(&VirtualAlloc);
    SafeMemoryLog(TEXT_RUEN("1. Отключение VirtualAlloc: статус = %d", "1. Disabling VirtualAlloc: status = %d"), status);
    
    status = MH_RemoveHook(&VirtualAlloc);
    SafeMemoryLog(TEXT_RUEN("2. Удаление VirtualAlloc: статус = %d", "2. Removing VirtualAlloc: status = %d"), status);
    
    status = MH_DisableHook(&HeapAlloc);
    SafeMemoryLog(TEXT_RUEN("3. Отключение HeapAlloc: статус = %d", "3. Disabling HeapAlloc: status = %d"), status);
    
    status = MH_RemoveHook(&HeapAlloc);
    SafeMemoryLog(TEXT_RUEN("4. Удаление HeapAlloc: статус = %d", "4. Removing HeapAlloc: status = %d"), status);
    
    status = MH_DisableHook(&HeapFree);
    SafeMemoryLog(TEXT_RUEN("5. Отключение HeapFree: статус = %d", "5. Disabling HeapFree: status = %d"), status);
    
    status = MH_RemoveHook(&HeapFree);
    SafeMemoryLog(TEXT_RUEN("6. Удаление HeapFree: статус = %d", "6. Removing HeapFree: status = %d"), status);
    
    status = MH_DisableHook(&VirtualFree);
    SafeMemoryLog(TEXT_RUEN("7. Отключение VirtualFree: статус = %d", "7. Disabling VirtualFree: status = %d"), status);
    
    status = MH_RemoveHook(&VirtualFree);
    SafeMemoryLog(TEXT_RUEN("8. Удаление VirtualFree: статус = %d", "8. Removing VirtualFree: status = %d"), status);
    
    // (Точка Load движка теперь снимается в SaveLoadMonitor.)
    
    // Фаза 2.2: снимок памяти в конце сессии > рост кучи.
    g_memEnd.cb = sizeof(g_memEnd);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &g_memEnd, sizeof(g_memEnd)))
    {
        long long grew = (long long)g_memEnd.WorkingSetSize - (long long)g_memStart.WorkingSetSize;
        SafeMemoryLog(TEXT_RUEN("Память процесса в конце: %u КБ (пик: %u КБ), рост за сессию: %+lld КБ", "Process memory at end: %u KB (peak: %u KB), growth this session: %+lld KB"),
            (unsigned)(g_memEnd.WorkingSetSize / 1024), (unsigned)(g_memEnd.PeakWorkingSetSize / 1024), grew / 1024);
    }
    
    // Итоговая сводка счётчиков за сессию (Фаза 1.4/2.2).
    SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (счётчики):", "SESSION SUMMARY (counters):"));
    SafeMemoryLog(TEXT_RUEN("  VirtualAlloc: вызовов = %d, ошибок = %d, запрошено = %d байт", "  VirtualAlloc: calls = %d, errors = %d, requested = %d bytes"), (int)g_vaCalls, (int)g_vaErrors, (int)g_vaBytes);
    SafeMemoryLog(TEXT_RUEN("  HeapAlloc:    вызовов = %d, ошибок = %d, запрошено = %d байт", "  HeapAlloc:    calls = %d, errors = %d, requested = %d bytes"), (int)g_haCalls, (int)g_haErrors, (int)g_haBytes);
    SafeMemoryLog(TEXT_RUEN("  HeapFree:     вызовов = %d, ошибок = %d (ошибка - признак double-free!)", "  HeapFree:     calls = %d, errors = %d (an error is a double-free sign!)"), (int)g_hfCalls, (int)g_hfErrors);
    SafeMemoryLog(TEXT_RUEN("  VirtualFree:  вызовов = %d, ошибок = %d", "  VirtualFree:  calls = %d, errors = %d"), (int)g_vfCalls, (int)g_vfErrors);
    SafeMemoryLog(TEXT_RUEN("  Баланс блоков кучи (грубый индикатор): %d alloc - %d free = %+d; сильный плюс - возможна утечка, минус - норма (free блоков, созданных до хуков)", "  Heap block balance (rough indicator): %d alloc - %d free = %+d; a strong plus suggests a leak, minus is normal (freeing blocks created before hooks)"),
        (int)g_haCalls, (int)g_hfCalls, (int)g_haCalls - (int)g_hfCalls);
    
    // HealthEngine3 G.2: гистограмма размеров.
    SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (гистограмма размеров HeapAlloc+VirtualAlloc):", "SESSION SUMMARY (size histogram HeapAlloc+VirtualAlloc):"));
    SafeMemoryLog(TEXT_RUEN("  0-1К:   вызовов = %d, байт = %d", "  0-1K:   calls = %d, bytes = %d"), (int)g_histCount[0], (int)g_histBytes[0]);
    SafeMemoryLog(TEXT_RUEN("  1-4К:   вызовов = %d, байт = %d", "  1-4K:   calls = %d, bytes = %d"), (int)g_histCount[1], (int)g_histBytes[1]);
    SafeMemoryLog(TEXT_RUEN("  4-64К:  вызовов = %d, байт = %d", "  4-64K:  calls = %d, bytes = %d"), (int)g_histCount[2], (int)g_histBytes[2]);
    SafeMemoryLog(TEXT_RUEN("  64К-1М: вызовов = %d, байт = %d", "  64K-1M: calls = %d, bytes = %d"), (int)g_histCount[3], (int)g_histBytes[3]);
    SafeMemoryLog(TEXT_RUEN("  >1М:    вызовов = %d, байт = %d", "  >1M:    calls = %d, bytes = %d"), (int)g_histCount[4], (int)g_histBytes[4]);
    
    // HealthEngine3 G.2: ТОП потоков по аллокациям.
    {
        TopEntry ttop[8];
        memset(ttop, 0, sizeof(ttop));
        for (int i = 0; i < 256; ++i)
            if (g_thrTid[i] != 0 && g_thrAllocs[i] > 0)
                InsertTop(ttop, 8, (DWORD)i, g_thrAllocs[i]);
        SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (ТОП потоков по числу аллокаций):", "SESSION SUMMARY (TOP threads by allocation count):"));
        for (int k = 0; k < 8; ++k)
        {
            if (ttop[k].value <= 0) break;
            DWORD slot = ttop[k].key;
            SafeMemoryLog(TEXT_RUEN("  поток %u: alloc=%d, free=%d, байт=%d", "  thread %u: alloc=%d, free=%d, bytes=%d"),
                g_thrTid[slot], (int)g_thrAllocs[slot], (int)g_thrFrees[slot], (int)g_thrBytes[slot]);
        }
    }
    
    // HealthEngine3 G.2: ТОП «горячих сайтов» (частых аллокаций).
    {
        TopEntry stop[12];
        memset(stop, 0, sizeof(stop));
        for (int i = 0; i < 64; ++i)
            if (g_siteCount[i] > 0)
                InsertTop(stop, 12, (DWORD)i, g_siteCount[i]);
        SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (ТОП «горячих сайтов» - откуда чаще всего аллоцируют):", "SESSION SUMMARY (TOP «hot sites» - where allocation happens most often):"));
        for (int k = 0; k < 12; ++k)
        {
            if (stop[k].value <= 0) break;
            DWORD slot = stop[k].key;
            char site[128];
            ResolveAddress(g_siteAddr[slot], site, sizeof(site));
            SafeMemoryLog(TEXT_RUEN("  %s: вызовов = %d, байт = %d", "  %s: calls = %d, bytes = %d"), site, (int)g_siteCount[slot], (int)g_siteBytes[slot]);
        }
    }
    
    // HealthEngine3 G.2: крупные аллокации (>= 64 КБ) со стеками.
    {
        int printed = 0;
        SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (крупные аллокации >= 64 КБ, кольцо последних 64, показ до 16):", "SESSION SUMMARY (large allocations >= 64 KB, ring of last 64, showing up to 16):"));
        for (int i = 0; i < 64 && printed < 16; ++i)
        {
            LargeAllocRec* rec = &g_largeAllocs[i];
            if (rec->size < 65536) continue;
            ++printed;
            char site[128];
            ResolveAddress(rec->retAddr, site, sizeof(site));
            SafeMemoryLog(TEXT_RUEN("  [%d] %u байт, поток %u, сайт %s", "  [%d] %u bytes, thread %u, site %s"), i, (unsigned)rec->size, rec->tid, site);
            DWORD nf = rec->nFrames;
            if (nf > 12) nf = 12;
            for (DWORD f = 0; f < nf; ++f)
            {
                char fr[128];
                ResolveAddress((DWORD)rec->frames[f], fr, sizeof(fr));
                SafeMemoryLog("        %s", fr);
            }
        }
    }

    // HealthEngine3 G.4: сэмпл стеков аллокаций (каждый 256-й) — ТОП по байтам.
    {
        TopEntry st[12];
        memset(st, 0, sizeof(st));
        for (int i = 0; i < 128; ++i)
            if (g_sampledSites[i].hash != 0)
                InsertTop(st, 12, (DWORD)i, g_sampledSites[i].bytes);
        SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (сэмпл стеков аллокаций, каждый 256-й, ТОП по байтам):", "SESSION SUMMARY (allocation stack sample, every 256th, TOP by bytes):"));
        int shown = 0;
        for (int k = 0; k < 12; ++k)
        {
            if (st[k].value <= 0) break;
            SampledSite* s = &g_sampledSites[st[k].key];
            char site[128];
            ResolveAddress(s->retAddr, site, sizeof(site));
            SafeMemoryLog(TEXT_RUEN("  [%d] ~%lld байт, вызовов ~%d, поток %u, сайт %s", "  [%d] ~%lld bytes, calls ~%d, thread %u, site %s"),
                ++shown, st[k].value, (int)s->count, s->tid, site);
            DWORD nf = s->nFrames;
            if (nf > 12) nf = 12;
            for (DWORD f = 0; f < nf; ++f)
            {
                char fr[128];
                ResolveAddress((DWORD)s->frames[f], fr, sizeof(fr));
                SafeMemoryLog("        %s", fr);
            }
        }
    }
    
    // HealthEngine3 G.2: детект «alloc без free» (остаток мапа на момент выхода).
    {
        TopEntry ltop[32];
        memset(ltop, 0, sizeof(ltop));
        long long leakedCount = 0;
        long long leakedBytes = 0;
        for (int i = 0; i < 8192; ++i)
        {
            AllocSlot* slot = &g_allocMap[i];
            if (slot->addr != NULL)
            {
                ++leakedCount;
                leakedBytes += slot->size;
                InsertTop(ltop, 32, (DWORD)i, slot->size);
            }
        }
        SafeMemoryLog(TEXT_RUEN("ИТОГИ СЕССИИ (детект «alloc без free» - мап адрес->сайт, 8192 слота):", "SESSION SUMMARY (detect «alloc without free» - address->site map, 8192 slots):"));
        SafeMemoryLog(TEXT_RUEN("  Не освобождено к моменту выключения: %lld блоков, %lld байт (часть - штатно живые объекты на момент выхода)", "  Not freed by shutdown: %lld blocks, %lld bytes (some are normally alive objects at exit)"), leakedCount, leakedBytes);
        SafeMemoryLog(TEXT_RUEN("  Крупнейшие из неосвобождённых (до 32):", "  Largest of the unfreed (up to 32):"));
        int shown = 0;
        for (int k = 0; k < 32; ++k)
        {
            if (ltop[k].value <= 0) break;
            AllocSlot* slot = &g_allocMap[ltop[k].key];
            char site[128];
            ResolveAddress(slot->retAddr, site, sizeof(site));
            SafeMemoryLog(TEXT_RUEN("    [%d] 0x%p: %u байт, сайт %s, поток %u", "    [%d] 0x%p: %u bytes, site %s, thread %u"), ++shown, slot->addr, slot->size, site, slot->tid);
        }
    }
    
    if (g_watchdogThresholdMb > 0)
        SafeMemoryLog(TEXT_RUEN("  Сторож памяти (порог %d МБ): предупреждений показано = %d", "  Memory watchdog (threshold %d MB): warnings shown = %d"), (int)g_watchdogThresholdMb, (int)g_watchdogWarnings);
    SafeMemoryLog(TEXT_RUEN("  Сэмплов памяти за сессию: %d (отметки Load перенесены в SaveLoadMonitor)", "  Memory samples this session: %d (Load marks moved to SaveLoadMonitor)"), (int)g_samplerCount);
    SafeMemoryLog("================================================");
    SafeMemoryLog(TEXT_RUEN("МОНИТОР ПАМЯТИ КОРРЕКТНО ОТКЛЮЧЕН", "MEMORY MONITOR SHUT DOWN CLEANLY"));
    SafeMemoryLog("================================================");
}

// G.5: атомарное «снятие» запроса сторожа. Зовётся из тика ScriptMonitor
// (главный поток) — там же показывается game_popup_print.
long MemoryMonitor_ConsumeWatchdogPending(void)
{
    return InterlockedExchange(&g_watchdogPending, 0);
}
/////////////////////////////////////////////////////////////////////////////
