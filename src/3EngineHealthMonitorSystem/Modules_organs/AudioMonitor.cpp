// src/3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.cpp
#define WIN32_LEAN_AND_MEAN
#include "stdafx.h"
#include <windows.h>
#include <mmsystem.h>
#include <initguid.h>
#include <dsound.h> // Подключаем заголовочный файл DirectSound
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.h"
#include "MinHook.h"
// --- 1. Память для хранения оригинальных функций ---
typedef HRESULT(WINAPI* DIRECTSOUNDCREATE8_T)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);
DIRECTSOUNDCREATE8_T pOriginal_DirectSoundCreate8 = NULL;
typedef HRESULT(WINAPI* DIRECTSOUNDCREATE_T)(LPCGUID, LPDIRECTSOUND*, LPUNKNOWN);
DIRECTSOUNDCREATE_T pOriginal_DirectSoundCreate = NULL;
// Фаза 2.4: счётчики аудиосессии.
static volatile LONG g_buffersCreated = 0;
static volatile LONG g_buffersReleased = 0; // HealthEngine3 G.2: освобождено буферов (Release с r==0)
static volatile LONG g_plays = 0;
static volatile LONG g_stops = 0;
static volatile LONG g_restores = 0;
static volatile LONG g_coopLevels = 0;
static const LONG kAudioLogLimit = 100; // лимит детальных логов
static volatile LONG g_audioLogged = 0;
static volatile LONG g_audioFailLogged = 0; // G.10.109: лимит на логи НЕУДАЧ
/////////////////////////////////////////////////////////////////////////////
// HealthEngine3 G.2: расширение Аудио Монитора
// --------------------------------------------------------------------------
// 1) ИМЯ/ПУТЬ ЗВУКОВОГО ФАЙЛА: хук центрального загрузчика звуков движка
//    (для каждой версии exe свой RVA + своя сигнатура, верификация байтов).
//    Загрузчик: HMMIO __thiscall sub(_BYTE* this, char* FileName, char a3) —
//    имя файла в аргументе ("data files\sound\..."), внутри он читает .wav
//    (mmio) или .mp3 (Bink, для голосов) и создаёт DS-буфер ЧЕРЕЗ указатель
//    менеджера звука (this+12) — а это НАШ DSProxy. Значит связка
//    «имя -> буфер» детерминированная: детур вешает имя, первый
//    CreateSoundBuffer (из того же потока) его подхватывает.
//    ВАЖНО: движок МУТИРУЕТ имя прямо в буфере (голоса: .wav -> .mp3),
//    поэтому копируем строку ДО вызова оригинала.
// 2) LEAK-УЧЁТ: счётчик освобождённых буферов (DSB_Release с r==0) +
//    статический реестр живых буферов с именами и форматом.
// 3) PLAY/STOP НА БУФЕР: реестр хранит счётчики Play/Stop каждого буфера,
//    при выходе — ТОП-10 по Play и список незакрытых.
// Адреса загрузчика (проверены в IDA, SEH-прологи по 16 байт):
//   1.2.0722 RVA 0x1DB0 (VA 0x401DB0): 6A FF 68 BC 21 71 00 64 A1 00 00 00 00 50 64 89
//   1.3.1029 RVA 0x1E20 (VA 0x401E20): 6A FF 68 6C EA 71 00 64 A1 00 00 00 00 50 64 89
//   1.4.1313 RVA 0x1E40 (VA 0x401E40): 6A FF 68 AC 17 72 00 64 A1 00 00 00 00 50 64 89
//   1.6.1820 RVA 0x1DB0 (VA 0x401DB0): 6A FF 68 CC 7C 72 00 64 A1 00 00 00 00 50 64 89
/////////////////////////////////////////////////////////////////////////////
static const unsigned char kSoundLoadSigM[16]  = { 0x6A, 0xFF, 0x68, 0xBC, 0x21, 0x71, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
static const unsigned char kSoundLoadSigMT[16] = { 0x6A, 0xFF, 0x68, 0x6C, 0xEA, 0x71, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
// 1.4.1313: тот же пролог, SEH 0x7217AC
static const unsigned char kSoundLoadSigMT14[16] = { 0x6A, 0xFF, 0x68, 0xAC, 0x17, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
static const unsigned char kSoundLoadSigMB[16] = { 0x6A, 0xFF, 0x68, 0xCC, 0x7C, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89 };
// void* __thiscall (self=ECX, FileName и a3 на стеке) — эмулируем fastcall.
typedef void* (__fastcall* SOUND_LOAD_T)(void* self, void* edxUnused, char* FileName, char a3);
static SOUND_LOAD_T pOriginal_SoundLoad = NULL;
static volatile bool g_inSoundLoadDetour = false;
static volatile LONG g_soundLoads = 0;    // всего загрузок звуковых файлов
static volatile LONG g_soundLoadOk = 0;   // успешных (вернулся объект)
static volatile LONG g_soundLoadFail = 0; // неудачных (null)

// «Подвешенное» имя: детур загрузчика кладёт имя, CreateSoundBuffer его забирает.
// Держим ID потока, чтобы фоновые потоки (MGE/Bink) не украли чужое имя.
static char g_pendingSoundName[260];
static volatile LONG g_pendingSoundValid = 0;
static volatile DWORD g_pendingSoundThread = 0;

// Статический реестр буферов: без аллокаций в хуках, фикс. ёмкость.
#define K_MAX_AUDIO_BUFFERS 1024
typedef struct AudioBufReg
{
    char name[128];      // имя звукового файла (если известно)
    DWORD freq;          // из WAVEFORMATEX
    WORD channels;
    WORD bits;
    volatile LONG plays; // частота Play НА этом буфере
    volatile LONG stops; // частота Stop НА этом буфере
    volatile LONG alive; // 1 = жив, 0 = освобождён (Release с r==0)
} AudioBufReg;
static AudioBufReg g_bufReg[K_MAX_AUDIO_BUFFERS];
static volatile LONG g_bufRegUsed = 0;

// Каталог игры для сборки полных путей звуков.
static char g_gameDir[MAX_PATH] = { 0 };

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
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

// Полный путь звука. Движок сам передаёт "data files\sound\..." — префикс
// НЕ дублируем (как в TextureMonitor: "Data Files" проверяем без регистра).
static void BuildSoundPath(char* out, size_t outSize, const char* name)
{
    out[0] = 0;
    if (name == NULL || name[0] == 0) return;
    if (name[1] == ':')
    {
        lstrcpynA(out, name, (int)outSize); // уже абсолютный путь
        return;
    }
    const char* src = name;
    if (name[0] == '.' && (name[1] == '\\' || name[1] == '/')) src = name + 2;

    int hasDfPrefix = 0;
    {
        char dfHead[12] = { 0 };
        lstrcpynA(dfHead, src, 11);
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
                lstrcpynA(out + used, "Data Files\\", (int)(outSize - used));
        }
    }
    size_t used = lstrlenA(out);
    if (used < outSize)
        lstrcpynA(out + used, src, (int)(outSize - used));
}

// Забираем «подвешенное» имя, если его оставил загрузчик ИЗ ЭТОГО ЖЕ ПОТОКА.
static void TryTakePendingName(char* out, size_t outSize)
{
    out[0] = 0;
    if (g_pendingSoundValid != 1) return;
    if ((DWORD)g_pendingSoundThread != (DWORD)GetCurrentThreadId()) return;
    if (InterlockedCompareExchange(&g_pendingSoundValid, 0, 1) == 1)
    {
        lstrcpynA(out, g_pendingSoundName, (int)outSize);
    }
}

///////////////////////////////////////////////////////////////////////////
// COM-ПРОКСИ IDirectSound8 / IDirectSoundBuffer (Фаза 2.4)
// --------------------------------------------------------------------------
// УРОК 2.4: НЕЛЬЗЯ подменять vtable-слоты dsound.dll-объектов напрямую:
// dsound.dll ВНУТРИ своего CreateSoundBuffer обращается к публичному слоту 3
// (в т.ч. у объектов, созданных Bink) -> вечная рекурсия детур->оригинал->
// слот->детур -> C00000FD (три смерти подряд, 31683 вложенных вызова).
// Вместо этого возвращаем игре ПРОКСИ-объекты: все вызовы идут через наши
// методы, внутри которых только делегирование оригиналу. Никакой рекурсии.
///////////////////////////////////////////////////////////////////////////
struct DSProxy
{
    void** vtbl;
    IDirectSound8* inner;
};
struct DSBProxy
{
    void** vtbl;
    IDirectSoundBuffer* inner;
    // HealthEngine3 G.2: индекс в реестре буферов (-1 = не зарегистрирован).
    LONG regIndex;
};
static void** s_dsVtbl = NULL;
static void** s_dsbVtbl = NULL;

// Регистрация буфера в статическом реестре (имя + формат, счётчики в 0).
static void RegisterAudioBuffer(DSBProxy* bp, const char* name, DWORD freq, WORD ch, WORD bits)
{
    LONG ri = InterlockedIncrement(&g_bufRegUsed) - 1;
    if (ri < K_MAX_AUDIO_BUFFERS)
    {
        AudioBufReg* slot = &g_bufReg[ri];
        lstrcpynA(slot->name, name, sizeof(slot->name));
        slot->freq = freq;
        slot->channels = ch;
        slot->bits = bits;
        InterlockedExchange(&slot->plays, 0);
        InterlockedExchange(&slot->stops, 0);
        InterlockedExchange(&slot->alive, 1);
        bp->regIndex = ri;
    }
    else
    {
        bp->regIndex = -1; // реестр переполнен — только глобальные счётчики
    }
}

// Имя буфера из реестра (для детальных логов).
static const char* BufRegName(const DSBProxy* p)
{
    LONG ri = p->regIndex;
    if (ri >= 0 && ri < K_MAX_AUDIO_BUFFERS && g_bufReg[ri].name[0] != 0)
        return g_bufReg[ri].name;
    return TEXT_RUEN("(без имени)", "(unnamed)");
}
// --- IDirectSound8: QueryInterface/AddRef/Release/... ---
static HRESULT STDMETHODCALLTYPE DS_Q(void* self, REFIID riid, void** ppvObj)
{
    DSProxy* p = (DSProxy*)self;
    if (riid == IID_IDirectSound8 || riid == IID_IDirectSound || riid == IID_IUnknown)
    {
        p->inner->AddRef();
        *ppvObj = self;
        return S_OK;
    }
    return p->inner->QueryInterface(riid, ppvObj);
}
static ULONG STDMETHODCALLTYPE DS_AddRef(void* self)
{
    return ((DSProxy*)self)->inner->AddRef();
}
static ULONG STDMETHODCALLTYPE DS_Release(void* self)
{
    DSProxy* p = (DSProxy*)self;
    ULONG r = p->inner->Release();
    if (r == 0)
    {
        // Больше никто не держит объект - освобождаем прокси.
        HeapFree(GetProcessHeap(), 0, p);
    }
    return r;
}
static HRESULT STDMETHODCALLTYPE DS_CoopLevel(void* self, HWND hwnd, DWORD dwLevel)
{
    InterlockedIncrement(&g_coopLevels);
    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("SetCooperativeLevel: уровень=0x%X", "SetCooperativeLevel: level=0x%X"), dwLevel);
    }
    return ((DSProxy*)self)->inner->SetCooperativeLevel(hwnd, dwLevel);
}
static HRESULT STDMETHODCALLTYPE DS_CreateSB(void* self, LPCDSBUFFERDESC d, LPDIRECTSOUNDBUFFER* pp, LPUNKNOWN outer)
{
    DSProxy* p = (DSProxy*)self;
    IDirectSoundBuffer* real = NULL;
    HRESULT hr = p->inner->CreateSoundBuffer(d, &real, outer);
    if (SUCCEEDED(hr) && real != NULL)
    {
        InterlockedIncrement(&g_buffersCreated);
        char nameBuf[128];
        nameBuf[0] = 0;
        TryTakePendingName(nameBuf, sizeof(nameBuf)); // G.2: имя от загрузчика звуков

        DWORD freq = 0; WORD ch = 0; WORD bits = 0; DWORD bytes = 0; DWORD flags = 0;
        if (d != NULL)
        {
            bytes = d->dwBufferBytes;
            flags = d->dwFlags;
            if (d->lpwfxFormat != NULL)
            {
                const WAVEFORMATEX* wf = d->lpwfxFormat;
                freq = wf->nSamplesPerSec;
                ch = wf->nChannels;
                bits = wf->wBitsPerSample;
            }
        }
        // Оборачиваем буфер в прокси.
        DSBProxy* bp = (DSBProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSBProxy));
        if (bp != NULL)
        {
            bp->vtbl = s_dsbVtbl;
            bp->inner = real;
            RegisterAudioBuffer(bp, nameBuf, freq, ch, bits);
            if (pp != NULL) *pp = (IDirectSoundBuffer*)bp;
        }
        else
        {
            if (pp != NULL) *pp = real;
        }
        if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
        {
            if (d != NULL && d->lpwfxFormat != NULL)
            {
                if (nameBuf[0] != 0)
                    DEEP_SCAN_LOG(TEXT_RUEN("Создание звукового буфера: %u Гц, каналов=%u, бит=%u, размер=%u байт, флаги=0x%X, имя=\"%s\"",
                        "Creating sound buffer: %u Hz, channels=%u, bits=%u, size=%u bytes, flags=0x%X, name=\"%s\""),
                        freq, ch, bits, bytes, flags, nameBuf);
                else
                    DEEP_SCAN_LOG(TEXT_RUEN("Создание звукового буфера: %u Гц, каналов=%u, бит=%u, размер=%u байт, флаги=0x%X (без имени)",
                        "Creating sound buffer: %u Hz, channels=%u, bits=%u, size=%u bytes, flags=0x%X (unnamed)"),
                        freq, ch, bits, bytes, flags);
            }
            else if (d == NULL)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("Создание звукового буфера (без описания).", "Creating sound buffer (no description)."));
            }
            else
            {
                DEEP_SCAN_LOG(TEXT_RUEN("Создание звукового буфера (описание без WAVEFORMATEX).", "Creating sound buffer (description without WAVEFORMATEX)."));
            }
        }
    }
    else
    {
        if (pp != NULL) *pp = NULL;
        if (InterlockedIncrement(&g_audioFailLogged) <= kAudioLogLimit)
            DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. HRESULT=0x%08X", "  -> RESULT: FAILURE. HRESULT=0x%08X"), (unsigned)hr);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE DS_GetCaps(void* self, LPDSCAPS c) { return ((DSProxy*)self)->inner->GetCaps(c); }
static HRESULT STDMETHODCALLTYPE DS_DupSB(void* self, LPDIRECTSOUNDBUFFER orig, LPDIRECTSOUNDBUFFER* pp)
{
    DSProxy* p = (DSProxy*)self;
    IDirectSoundBuffer* realOrig = NULL;
    char dupName[128];
    dupName[0] = 0;
    if (orig != NULL)
    {
        // orig может быть нашим прокси.
        if (*(void**)orig == (void*)s_dsbVtbl)
        {
            realOrig = ((DSBProxy*)orig)->inner;
            // G.2: дубликат наследует имя исходного буфера.
            LONG sri = ((DSBProxy*)orig)->regIndex;
            if (sri >= 0 && sri < K_MAX_AUDIO_BUFFERS)
                lstrcpynA(dupName, g_bufReg[sri].name, sizeof(dupName));
        }
        else
        {
            realOrig = orig;
        }
    }
    IDirectSoundBuffer* realDup = NULL;
    HRESULT hr = p->inner->DuplicateSoundBuffer(realOrig, &realDup);
    if (SUCCEEDED(hr) && realDup != NULL && pp != NULL)
    {
        InterlockedIncrement(&g_buffersCreated);
        DSBProxy* bp = (DSBProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSBProxy));
        if (bp != NULL)
        {
            bp->vtbl = s_dsbVtbl;
            bp->inner = realDup;
            RegisterAudioBuffer(bp, dupName, 0, 0, 0); // формат дубликата = формат оригинала
            *pp = (IDirectSoundBuffer*)bp;
        }
        else
        {
            *pp = realDup;
        }
        if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
        {
            if (dupName[0] != 0)
                DEEP_SCAN_LOG(TEXT_RUEN("Дублирование звукового буфера (DuplicateSoundBuffer), имя=\"%s\"", "Duplicating sound buffer (DuplicateSoundBuffer), name=\"%s\""), dupName);
            else
                DEEP_SCAN_LOG(TEXT_RUEN("Дублирование звукового буфера (DuplicateSoundBuffer) (без имени).", "Duplicating sound buffer (DuplicateSoundBuffer) (unnamed)."));
        }
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE DS_Compact(void* self) { return ((DSProxy*)self)->inner->Compact(); }
static HRESULT STDMETHODCALLTYPE DS_GetSpk(void* self, LPDWORD c) { return ((DSProxy*)self)->inner->GetSpeakerConfig(c); }
static HRESULT STDMETHODCALLTYPE DS_SetSpk(void* self, DWORD c) { return ((DSProxy*)self)->inner->SetSpeakerConfig(c); }
static HRESULT STDMETHODCALLTYPE DS_Init(void* self, LPCGUID g) { return ((DSProxy*)self)->inner->Initialize(g); }
// --- IDirectSoundBuffer: 21 метод ---
static HRESULT STDMETHODCALLTYPE DSB_Q(void* self, REFIID riid, void** ppvObj)
{
    DSBProxy* p = (DSBProxy*)self;
    if (riid == IID_IDirectSoundBuffer || riid == IID_IDirectSoundBuffer8 || riid == IID_IUnknown)
    {
        p->inner->AddRef();
        *ppvObj = self;
        return S_OK;
    }
    return p->inner->QueryInterface(riid, ppvObj);
}
static ULONG STDMETHODCALLTYPE DSB_AddRef(void* self) { return ((DSBProxy*)self)->inner->AddRef(); }
static ULONG STDMETHODCALLTYPE DSB_Release(void* self)
{
    DSBProxy* p = (DSBProxy*)self;
    ULONG r = p->inner->Release();
    if (r == 0)
    {
        // G.2: leak-учёт — буфер окончательно закрыт.
        InterlockedIncrement(&g_buffersReleased);
        LONG ri = p->regIndex;
        if (ri >= 0 && ri < K_MAX_AUDIO_BUFFERS)
            InterlockedExchange(&g_bufReg[ri].alive, 0);
        HeapFree(GetProcessHeap(), 0, p);
    }
    return r;
}
static HRESULT STDMETHODCALLTYPE DSB_GetCaps(void* self, LPDSBCAPS c) { return ((DSBProxy*)self)->inner->GetCaps(c); }
static HRESULT STDMETHODCALLTYPE DSB_GetPos(void* self, LPDWORD a, LPDWORD b) { return ((DSBProxy*)self)->inner->GetCurrentPosition(a, b); }
static HRESULT STDMETHODCALLTYPE DSB_GetFmt(void* self, LPWAVEFORMATEX w, DWORD s, LPDWORD wr) { return ((DSBProxy*)self)->inner->GetFormat(w, s, wr); }
static HRESULT STDMETHODCALLTYPE DSB_GetVol(void* self, LPLONG v) { return ((DSBProxy*)self)->inner->GetVolume(v); }
static HRESULT STDMETHODCALLTYPE DSB_GetPan(void* self, LPLONG v) { return ((DSBProxy*)self)->inner->GetPan(v); }
static HRESULT STDMETHODCALLTYPE DSB_GetFreq(void* self, LPDWORD v) { return ((DSBProxy*)self)->inner->GetFrequency(v); }
static HRESULT STDMETHODCALLTYPE DSB_GetStatus(void* self, LPDWORD v) { return ((DSBProxy*)self)->inner->GetStatus(v); }
static HRESULT STDMETHODCALLTYPE DSB_Init(void* self, LPDIRECTSOUND ds, LPCDSBUFFERDESC d)
{
    DSBProxy* p = (DSBProxy*)self;
    IDirectSound* realDS = ds;
    if (ds != NULL && *(void**)ds == (void*)s_dsVtbl)
        realDS = (IDirectSound*)((DSProxy*)ds)->inner;
    return p->inner->Initialize(realDS, d);
}
static HRESULT STDMETHODCALLTYPE DSB_Lock(void* self, DWORD a, DWORD b, LPVOID* c, LPDWORD d, LPVOID* e, LPDWORD f, DWORD g) { return ((DSBProxy*)self)->inner->Lock(a, b, c, d, e, f, g); }
static HRESULT STDMETHODCALLTYPE DSB_Play(void* self, DWORD r1, DWORD prio, DWORD flags)
{
    DSBProxy* p = (DSBProxy*)self;
    InterlockedIncrement(&g_plays);
    // G.2: частота Play НА этом буфере.
    LONG ri = p->regIndex;
    if (ri >= 0 && ri < K_MAX_AUDIO_BUFFERS)
        InterlockedIncrement(&g_bufReg[ri].plays);
    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Воспроизведение звука (Play) \"%s\", приоритет=%u, флаги=0x%X", "Playing sound (Play) \"%s\", priority=%u, flags=0x%X"), BufRegName(p), prio, flags);
    }
    return p->inner->Play(r1, prio, flags);
}
static HRESULT STDMETHODCALLTYPE DSB_SetPos(void* self, DWORD v) { return ((DSBProxy*)self)->inner->SetCurrentPosition(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetFmt(void* self, LPCWAVEFORMATEX w) { return ((DSBProxy*)self)->inner->SetFormat(w); }
static HRESULT STDMETHODCALLTYPE DSB_SetVol(void* self, LONG v) { return ((DSBProxy*)self)->inner->SetVolume(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetPan(void* self, LONG v) { return ((DSBProxy*)self)->inner->SetPan(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetFreq(void* self, DWORD v) { return ((DSBProxy*)self)->inner->SetFrequency(v); }
static HRESULT STDMETHODCALLTYPE DSB_Stop(void* self)
{
    DSBProxy* p = (DSBProxy*)self;
    InterlockedIncrement(&g_stops);
    // G.2: частота Stop НА этом буфере.
    LONG ri = p->regIndex;
    if (ri >= 0 && ri < K_MAX_AUDIO_BUFFERS)
        InterlockedIncrement(&g_bufReg[ri].stops);
    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Остановка звука (Stop) \"%s\".", "Stopping sound (Stop) \"%s\"."), BufRegName(p));
    }
    return p->inner->Stop();
}
static HRESULT STDMETHODCALLTYPE DSB_Unlock(void* self, LPVOID a, DWORD b, LPVOID c, DWORD d) { return ((DSBProxy*)self)->inner->Unlock(a, b, c, d); }
static HRESULT STDMETHODCALLTYPE DSB_Restore(void* self)
{
    InterlockedIncrement(&g_restores);
    DEEP_SCAN_LOG(TEXT_RUEN("ВНИМАНИЕ: аудиобуфер ВОССТАНОВЛЕН (Restore) - он был потерян (audio device lost).", "WARNING: audio buffer RESTORED (Restore) - it was lost (audio device lost)."));
    return ((DSBProxy*)self)->inner->Restore();
}
// --- Строим vtable-массивы прокси (порядок строго по dsound.h) ---
static void BuildProxyVtables()
{
    static bool built = false;
    if (built) return;
    built = true;
    // IDirectSound8: 11 методов
    static void* ds[11];
    ds[0] = (void*)&DS_Q;
    ds[1] = (void*)&DS_AddRef;
    ds[2] = (void*)&DS_Release;
    ds[3] = (void*)&DS_CreateSB;
    ds[4] = (void*)&DS_GetCaps;
    ds[5] = (void*)&DS_DupSB;
    ds[6] = (void*)&DS_CoopLevel;
    ds[7] = (void*)&DS_Compact;
    ds[8] = (void*)&DS_GetSpk;
    ds[9] = (void*)&DS_SetSpk;
    ds[10] = (void*)&DS_Init;
    s_dsVtbl = ds;
    // IDirectSoundBuffer: 21 метод
    static void* dsb[21];
    dsb[0] = (void*)&DSB_Q;
    dsb[1] = (void*)&DSB_AddRef;
    dsb[2] = (void*)&DSB_Release;
    dsb[3] = (void*)&DSB_GetCaps;
    dsb[4] = (void*)&DSB_GetPos;
    dsb[5] = (void*)&DSB_GetFmt;
    dsb[6] = (void*)&DSB_GetVol;
    dsb[7] = (void*)&DSB_GetPan;
    dsb[8] = (void*)&DSB_GetFreq;
    dsb[9] = (void*)&DSB_GetStatus;
    dsb[10] = (void*)&DSB_Init;
    dsb[11] = (void*)&DSB_Lock;
    dsb[12] = (void*)&DSB_Play;
    dsb[13] = (void*)&DSB_SetPos;
    dsb[14] = (void*)&DSB_SetFmt;
    dsb[15] = (void*)&DSB_SetVol;
    dsb[16] = (void*)&DSB_SetPan;
    dsb[17] = (void*)&DSB_SetFreq;
    dsb[18] = (void*)&DSB_Stop;
    dsb[19] = (void*)&DSB_Unlock;
    dsb[20] = (void*)&DSB_Restore;
    s_dsbVtbl = dsb;
}
///////////////////////////////////////////////////////////////////////////
// Detour_DirectSoundCreate8
// --------------------------------------------------------------------------
// Перехватываем создание главного объекта DirectSound и подсовываем ПРОКСИ.
///////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_DirectSoundCreate8(LPCGUID pcGuidDevice, LPDIRECTSOUND8* ppDS8, LPUNKNOWN pUnkOuter)
{
    DEEP_SCAN_LOG(TEXT_RUEN("Перехвачен вызов DirectSoundCreate8.", "Intercepted DirectSoundCreate8 call."));
    IDirectSound8* real = NULL;
    HRESULT hr = pOriginal_DirectSoundCreate8(pcGuidDevice, &real, pUnkOuter);
    if (FAILED(hr))
    {
        if (InterlockedIncrement(&g_audioFailLogged) <= kAudioLogLimit)
            DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: 0x%X", "  -> RESULT: FAILURE. Error code: 0x%X"), hr);
    }
    else if (real != NULL)
    {
        BuildProxyVtables();
        DSProxy* p = (DSProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSProxy));
        if (p != NULL && ppDS8 != NULL)
        {
            p->vtbl = s_dsVtbl;
            p->inner = real;
            *ppDS8 = (IDirectSound8*)p;
            DEEP_SCAN_LOG(TEXT_RUEN("  -> УСПЕХ. Объект IDirectSound8 обёрнут в прокси: 0x%p -> 0x%p", "  -> SUCCESS. IDirectSound8 object wrapped in proxy: 0x%p -> 0x%p"), real, p);
        }
        else
        {
            if (ppDS8 != NULL) *ppDS8 = real;
            DEEP_SCAN_LOG(TEXT_RUEN("  -> УСПЕХ. Объект IDirectSound8: 0x%p (прокси не создан).", "  -> SUCCESS. IDirectSound8 object: 0x%p (proxy not created)."), real);
        }
    }
    return hr;
}
///////////////////////////////////////////////////////////////////////////
// Detour_DirectSoundCreate (классический)
///////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_DirectSoundCreate(LPCGUID pcGuidDevice, LPDIRECTSOUND* ppDS, LPUNKNOWN pUnkOuter)
{
    DEEP_SCAN_LOG(TEXT_RUEN("Перехвачен вызов DirectSoundCreate (классический).", "Intercepted DirectSoundCreate (classic) call."));
    IDirectSound* real = NULL;
    HRESULT hr = pOriginal_DirectSoundCreate(pcGuidDevice, &real, pUnkOuter);
    if (FAILED(hr))
    {
        if (InterlockedIncrement(&g_audioFailLogged) <= kAudioLogLimit)
            DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: 0x%X", "  -> RESULT: FAILURE. Error code: 0x%X"), hr);
    }
    else if (real != NULL)
    {
        BuildProxyVtables();
        DSProxy* p = (DSProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSProxy));
        if (p != NULL && ppDS != NULL)
        {
            p->vtbl = s_dsVtbl;
            p->inner = (IDirectSound8*)real;
            *ppDS = (IDirectSound*)p;
            DEEP_SCAN_LOG(TEXT_RUEN("  -> УСПЕХ. Объект IDirectSound обёрнут в прокси: 0x%p -> 0x%p", "  -> SUCCESS. IDirectSound object wrapped in proxy: 0x%p -> 0x%p"), real, p);
        }
        else
        {
            if (ppDS != NULL) *ppDS = real;
            DEEP_SCAN_LOG(TEXT_RUEN("  -> УСПЕХ. Объект IDirectSound: 0x%p (прокси не создан).", "  -> SUCCESS. IDirectSound object: 0x%p (proxy not created)."), real);
        }
    }
    return hr;
}
///////////////////////////////////////////////////////////////////////////
// Detour_SoundLoad (HealthEngine3 G.2) — центральный загрузчик звуков движка
///////////////////////////////////////////////////////////////////////////
static void* __fastcall Detour_SoundLoad(void* self, void* edxUnused, char* FileName, char a3)
{
    if (g_inSoundLoadDetour)
    {
        if (pOriginal_SoundLoad) return pOriginal_SoundLoad(self, NULL, FileName, a3);
        return NULL;
    }
    g_inSoundLoadDetour = true;

    LONG callNo = InterlockedIncrement(&g_soundLoads);
    // ВАЖНО: копируем имя ДО оригинала — движок мутирует его (голоса: .wav -> .mp3).
    char nameBefore[260];
    SafeCopyStr(nameBefore, sizeof(nameBefore), FileName);

    // Вешаем имя для следующего CreateSoundBuffer ИЗ ЭТОГО ЖЕ ПОТОКА.
    lstrcpynA(g_pendingSoundName, nameBefore, sizeof(g_pendingSoundName));
    g_pendingSoundThread = GetCurrentThreadId();
    InterlockedExchange(&g_pendingSoundValid, 1);

    void* result = NULL;
    if (pOriginal_SoundLoad) result = pOriginal_SoundLoad(self, NULL, FileName, a3);

    InterlockedExchange(&g_pendingSoundValid, 0);

    if (result != NULL) InterlockedIncrement(&g_soundLoadOk);
    else InterlockedIncrement(&g_soundLoadFail);

    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        if (nameBefore[0] != 0)
        {
            char fullPath[400];
            BuildSoundPath(fullPath, sizeof(fullPath), nameBefore);
            DWORD attrs = GetFileAttributesA(fullPath);
            if (attrs != INVALID_FILE_ATTRIBUTES)
                DEEP_SCAN_LOG(TEXT_RUEN("Загрузка звука #%d: \"%s\" [%s] -> %s", "Loading sound #%d: \"%s\" [%s] -> %s"), (int)callNo, nameBefore,
                    a3 ? "3D" : TEXT_RUEN("простой", "simple"), result != NULL ? TEXT_RUEN("УСПЕХ", "SUCCESS") : TEXT_RUEN("ОШИБКА", "ERROR"));
            else
                DEEP_SCAN_LOG(TEXT_RUEN("Загрузка звука #%d: \"%s\" [%s] -> %s [на диске нет - вероятно из BSA]", "Loading sound #%d: \"%s\" [%s] -> %s [not on disk - probably from BSA]"), (int)callNo, nameBefore,
                    a3 ? "3D" : TEXT_RUEN("простой", "simple"), result != NULL ? TEXT_RUEN("УСПЕХ", "SUCCESS") : TEXT_RUEN("ОШИБКА", "ERROR"));
            DEEP_SCAN_LOG(TEXT_RUEN("  -> полный путь: \"%s\"", "  -> full path: \"%s\""), fullPath);
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Загрузка звука #%d: имя не прочитано [%s] -> %s", "Loading sound #%d: name not read [%s] -> %s"), (int)callNo,
                a3 ? "3D" : TEXT_RUEN("простой", "simple"), result != NULL ? TEXT_RUEN("УСПЕХ", "SUCCESS") : TEXT_RUEN("ОШИБКА", "ERROR"));
        }
    }

    g_inSoundLoadDetour = false;
    return result;
}
///////////////////////////////////////////////////////////////////////////
// Установка хука загрузчика звуков: версия -> верификация байтов -> MinHook
///////////////////////////////////////////////////////////////////////////
static DWORD SoundLoadRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0x1DB0;  // 1.2.0722 (VA 0x401DB0)
    case MW_TRIBUNAL:  return 0x1E20;  // 1.3.1029 (VA 0x401E20)
    case MW_TRIBUNAL14: return 0x1E40;  // 1.4.1313 (VA 0x401E40)
    case MW_BLOODMOON: return 0x1DB0;  // 1.6.1820 (VA 0x401DB0)
    default: return 0;
    }
}
static const unsigned char* SoundLoadSigForVersion(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return kSoundLoadSigM;
    case MW_TRIBUNAL:  return kSoundLoadSigMT;
    case MW_TRIBUNAL14: return kSoundLoadSigMT14;
    case MW_BLOODMOON: return kSoundLoadSigMB;
    default: return NULL;
    }
}
static bool InstallEngineSoundHook()
{
    DWORD rva = SoundLoadRva();
    const unsigned char* sig = SoundLoadSigForVersion();
    if (rva == 0 || sig == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук загрузчика звуков НЕ установлен.", "  -> ERROR: unknown engine version (mw_version=%d), sound loader hook NOT installed."), (int)mw_version);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    if (!VerifyEngineBytes(fn, sig, 16))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук загрузчика звуков НЕ установлен.", "  -> BYTE VERIFICATION ERROR: RVA 0x%X did not match the signature! Sound loader hook NOT installed."), rva);
        return false;
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_SoundLoad, (LPVOID*)&pOriginal_SoundLoad);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (загрузчик звуков) = %d", "  -> ERROR: MH_CreateHook (sound loader) = %d"), (int)status);
        return false;
    }
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook (загрузчик звуков) = %d", "  -> ERROR: MH_EnableHook (sound loader) = %d"), (int)status);
        return false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук загрузчика звуков установлен (RVA 0x%X).", "  -> Sound loader hook installed (RVA 0x%X)."), rva);
    return true;
}
///////////////////////////////////////////////////////////////////////////
// InitAudioMonitor
///////////////////////////////////////////////////////////////////////////
void InitAudioMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Аудио Монитора...", "Initializing Audio Monitor..."));
    InterlockedExchange(&g_buffersCreated, 0);
    InterlockedExchange(&g_buffersReleased, 0);
    InterlockedExchange(&g_plays, 0);
    InterlockedExchange(&g_stops, 0);
    InterlockedExchange(&g_restores, 0);
    InterlockedExchange(&g_coopLevels, 0);
    InterlockedExchange(&g_audioLogged, 0);
    InterlockedExchange(&g_audioFailLogged, 0);
    InterlockedExchange(&g_soundLoads, 0);
    InterlockedExchange(&g_soundLoadOk, 0);
    InterlockedExchange(&g_soundLoadFail, 0);
    InterlockedExchange(&g_bufRegUsed, 0);
    InterlockedExchange(&g_pendingSoundValid, 0);
    g_pendingSoundName[0] = 0;
    g_pendingSoundThread = 0;
    g_inSoundLoadDetour = false;
    for (int i = 0; i < K_MAX_AUDIO_BUFFERS; ++i)
    {
        g_bufReg[i].name[0] = 0;
        g_bufReg[i].freq = 0;
        g_bufReg[i].channels = 0;
        g_bufReg[i].bits = 0;
        g_bufReg[i].plays = 0;
        g_bufReg[i].stops = 0;
        g_bufReg[i].alive = 0;
    }
    // Каталог игры для сборки полных путей звуков (HealthEngine3 G.2).
    {
        char exePath[MAX_PATH];
        if (GetModuleFileNameA(NULL, exePath, MAX_PATH) > 0)
        {
            lstrcpynA(g_gameDir, exePath, MAX_PATH);
            int len = lstrlenA(g_gameDir);
            while (len > 0 && g_gameDir[len - 1] != '\\') --len;
            g_gameDir[len] = 0;
            DEEP_SCAN_LOG(TEXT_RUEN("  Каталог игры: \"%s\"", "  Game directory: \"%s\""), g_gameDir);
        }
    }
    // HealthEngine3 G.2: хук центрального загрузчика звуков движка.
    if (!InstallEngineSoundHook())
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Имена звуковых файлов будут недоступны; остальной монитор работает.", "  -> Sound file names will be unavailable; the rest of the monitor keeps working."));
    }
    HMODULE hDSound = GetModuleHandleA("dsound.dll");
    LPVOID pTarget8 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate8");
    if (pTarget8 != NULL)
    {
        if (MH_CreateHook(pTarget8, &Detour_DirectSoundCreate8, reinterpret_cast<LPVOID*>(&pOriginal_DirectSoundCreate8)) == MH_OK &&
            MH_EnableHook(pTarget8) == MH_OK)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Хук на DirectSoundCreate8 установлен.", "Hook on DirectSoundCreate8 installed."));
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось установить хук для DirectSoundCreate8!", "ERROR: Failed to install hook for DirectSoundCreate8!"));
        }
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось найти адрес функции DirectSoundCreate8 в dsound.dll!", "ERROR: Failed to find address of DirectSoundCreate8 in dsound.dll!"));
    }
    LPVOID pTarget = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate");
    if (pTarget != NULL)
    {
        if (MH_CreateHook(pTarget, &Detour_DirectSoundCreate, reinterpret_cast<LPVOID*>(&pOriginal_DirectSoundCreate)) == MH_OK &&
            MH_EnableHook(pTarget) == MH_OK)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Хук на DirectSoundCreate (классический) установлен.", "Hook on DirectSoundCreate (classic) installed."));
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: Не удалось установить хук для DirectSoundCreate.", "WARNING: Failed to install hook for DirectSoundCreate."));
        }
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: DirectSoundCreate не найден в dsound.dll!", "WARNING: DirectSoundCreate not found in dsound.dll!"));
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Аудио Монитор активирован (COM-прокси + имена файлов).", "Audio Monitor activated (COM proxy + file names)."));
}
///////////////////////////////////////////////////////////////////////////
// ShutdownAudioMonitor
///////////////////////////////////////////////////////////////////////////
void ShutdownAudioMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Аудио Монитора...", "Shutting down Audio Monitor..."));
    HMODULE hDSound = GetModuleHandleA("dsound.dll");
    if (hDSound != NULL)
    {
        LPVOID p1 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate8");
        if (p1) { MH_DisableHook(p1); MH_RemoveHook(p1); }
        LPVOID p2 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate");
        if (p2) { MH_DisableHook(p2); MH_RemoveHook(p2); }
    }
    {
        DWORD rva = SoundLoadRva();
        if (rva != 0 && pOriginal_SoundLoad != NULL)
        {
            LPVOID fn = (LPVOID)((unsigned char*)GetModuleHandleA(NULL) + rva);
            MH_DisableHook(fn);
            MH_RemoveHook(fn);
        }
        pOriginal_SoundLoad = NULL;
    }
    InterlockedExchange(&g_pendingSoundValid, 0);

    LONG created = g_buffersCreated;
    LONG released = g_buffersReleased;
    LONG used = g_bufRegUsed;
    if (used > K_MAX_AUDIO_BUFFERS) used = K_MAX_AUDIO_BUFFERS;

    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ АУДИОСЕССИИ:", "AUDIO SESSION SUMMARY:"));
    DEEP_SCAN_LOG(TEXT_RUEN("  Загрузок звуковых файлов: %d (успешно %d, ошибок %d)", "  Sound files loaded: %d (ok %d, failed %d)"),
        (int)g_soundLoads, (int)g_soundLoadOk, (int)g_soundLoadFail);
    DEEP_SCAN_LOG(TEXT_RUEN("  Буферов создано: %d, освобождено: %d, НЕ ЗАКРЫТО: %d", "  Buffers created: %d, released: %d, NOT CLOSED: %d"),
        (int)created, (int)released, (int)(created - released));
    DEEP_SCAN_LOG(TEXT_RUEN("  SetCooperativeLevel: %d, Play: %d, Stop: %d, Restore (после потери): %d", "  SetCooperativeLevel: %d, Play: %d, Stop: %d, Restore (after loss): %d"),
        (int)g_coopLevels, (int)g_plays, (int)g_stops, (int)g_restores);

    // G.2: незакрытые буферы (leak-список, сначала — до пометок ТОПа).
    if (used > 0)
    {
        LONG aliveCount = 0;
        for (LONG i = 0; i < used; ++i)
            if (g_bufReg[i].alive) ++aliveCount;
        if (aliveCount > 0)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  НЕЗАКРЫТЫЕ БУФЕРЫ (%d):", "  UNCLOSED BUFFERS (%d):"), (int)aliveCount);
            LONG shown = 0;
            for (LONG i = 0; i < used && shown < 20; ++i)
            {
                if (!g_bufReg[i].alive) continue;
                const char* nm = g_bufReg[i].name;
                DEEP_SCAN_LOG(TEXT_RUEN("    #%d \"%s\" (%u Гц, %u кан., %u бит), Play=%d, Stop=%d", "    #%d \"%s\" (%u Hz, %u ch, %u bits), Play=%d, Stop=%d"),
                    (int)(i + 1),
                    (nm[0] ? nm : TEXT_RUEN("(без имени)", "(unnamed)")),
                    g_bufReg[i].freq, g_bufReg[i].channels, g_bufReg[i].bits,
                    (int)g_bufReg[i].plays, (int)g_bufReg[i].stops);
                ++shown;
            }
            if (aliveCount > shown)
                DEEP_SCAN_LOG(TEXT_RUEN("    ... и ещё %d буферов.", "    ... and %d more buffers."), (int)(aliveCount - shown));
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  Незакрытых буферов нет (все освобождены).", "  No unclosed buffers (all released)."));
        }

        // G.2: ТОП-10 буферов по частоте Play.
        LONG top = (used < 10) ? used : 10;
        for (LONG pass = 0; pass < top; ++pass)
        {
            LONG best = -1;
            LONG bestPlays = 0;
            for (LONG i = 0; i < used; ++i)
            {
                if (g_bufReg[i].plays > bestPlays)
                {
                    bestPlays = g_bufReg[i].plays;
                    best = i;
                }
            }
            if (best < 0 || bestPlays <= 0) break;
            const char* nm = g_bufReg[best].name;
            DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] \"%s\" — Play: %d, Stop: %d (%u Гц, %u кан., %u бит%s)", "  TOP[%d] \"%s\" — Play: %d, Stop: %d (%u Hz, %u ch, %u bits%s)"),
                (int)(pass + 1),
                (nm[0] ? nm : TEXT_RUEN("(без имени)", "(unnamed)")),
                (int)bestPlays, (int)g_bufReg[best].stops,
                g_bufReg[best].freq, g_bufReg[best].channels, g_bufReg[best].bits,
                g_bufReg[best].alive ? TEXT_RUEN(", ЖИВ", ", ALIVE") : "");
            InterlockedExchange(&g_bufReg[best].plays, -1); // помечаем выбранным
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Аудио Монитор отключен.", "Audio Monitor shut down."));
}
///////////////////////////////////////////////////////////////////////////
