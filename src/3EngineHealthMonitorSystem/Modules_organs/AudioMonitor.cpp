// src/3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.cpp
#define WIN32_LEAN_AND_MEAN
#include "stdafx.h"
#include <windows.h>
#include <mmsystem.h>
#include <initguid.h>
#include <dsound.h> // Подключаем заголовочный файл DirectSound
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
static volatile LONG g_plays = 0;
static volatile LONG g_stops = 0;
static volatile LONG g_restores = 0;
static volatile LONG g_coopLevels = 0;
static const LONG kAudioLogLimit = 100; // лимит детальных логов
static volatile LONG g_audioLogged = 0;
/////////////////////////////////////////////////////////////////////////////
// COM-ПРОКСИ IDirectSound8 / IDirectSoundBuffer (Фаза 2.4)
// --------------------------------------------------------------------------
// УРОК 2.4: НЕЛЬЗЯ подменять vtable-слоты dsound.dll-объектов напрямую:
// dsound.dll ВНУТРИ своего CreateSoundBuffer обращается к публичному слоту 3
// (в т.ч. у объектов, созданных Bink) -> вечная рекурсия детур->оригинал->
// слот->детур -> C00000FD (три смерти подряд, 31683 вложенных вызова).
// Вместо этого возвращаем игре ПРОКСИ-объекты: все вызовы идут через наши
// методы, внутри которых только делегирование оригиналу. Никакой рекурсии.
/////////////////////////////////////////////////////////////////////////////
struct DSProxy
{
    void** vtbl;
    IDirectSound8* inner;
};
struct DSBProxy
{
    void** vtbl;
    IDirectSoundBuffer* inner;
};
static void** s_dsVtbl = NULL;
static void** s_dsbVtbl = NULL;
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
        DEEP_SCAN_LOG("SetCooperativeLevel: уровень=0x%X", dwLevel);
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
        if (d != NULL && d->lpwfxFormat != NULL)
        {
            const WAVEFORMATEX* wf = d->lpwfxFormat;
            if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
            {
                DEEP_SCAN_LOG("Создание звукового буфера: %u Гц, каналов=%u, бит=%u, размер=%u байт, флаги=0x%X",
                    wf->nSamplesPerSec, wf->nChannels, wf->wBitsPerSample,
                    d->dwBufferBytes, d->dwFlags);
            }
        }
        else
        {
            if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
            {
                DEEP_SCAN_LOG("Создание звукового буфера (описание без WAVEFORMATEX).");
            }
        }
        // Оборачиваем буфер в прокси.
        DSBProxy* bp = (DSBProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSBProxy));
        if (bp != NULL)
        {
            bp->vtbl = s_dsbVtbl;
            bp->inner = real;
            if (pp != NULL) *pp = (IDirectSoundBuffer*)bp;
        }
        else
        {
            if (pp != NULL) *pp = real;
        }
    }
    else
    {
        if (pp != NULL) *pp = NULL;
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. HRESULT=0x%08X", (unsigned)hr);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE DS_GetCaps(void* self, LPDSCAPS c) { return ((DSProxy*)self)->inner->GetCaps(c); }
static HRESULT STDMETHODCALLTYPE DS_DupSB(void* self, LPDIRECTSOUNDBUFFER orig, LPDIRECTSOUNDBUFFER* pp)
{
    DSProxy* p = (DSProxy*)self;
    IDirectSoundBuffer* realOrig = NULL;
    if (orig != NULL)
    {
        // orig может быть нашим прокси.
        if (*(void**)orig == (void*)s_dsbVtbl)
            realOrig = ((DSBProxy*)orig)->inner;
        else
            realOrig = orig;
    }
    IDirectSoundBuffer* realDup = NULL;
    HRESULT hr = p->inner->DuplicateSoundBuffer(realOrig, &realDup);
    if (SUCCEEDED(hr) && realDup != NULL && pp != NULL)
    {
        InterlockedIncrement(&g_buffersCreated);
        DSBProxy* bp = (DSBProxy*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(DSBProxy));
        if (bp != NULL) { bp->vtbl = s_dsbVtbl; bp->inner = realDup; *pp = (IDirectSoundBuffer*)bp; }
        else *pp = realDup;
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
    InterlockedIncrement(&g_plays);
    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        DEEP_SCAN_LOG("Воспроизведение звука (Play), приоритет=%u, флаги=0x%X", prio, flags);
    }
    return ((DSBProxy*)self)->inner->Play(r1, prio, flags);
}
static HRESULT STDMETHODCALLTYPE DSB_SetPos(void* self, DWORD v) { return ((DSBProxy*)self)->inner->SetCurrentPosition(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetFmt(void* self, LPCWAVEFORMATEX w) { return ((DSBProxy*)self)->inner->SetFormat(w); }
static HRESULT STDMETHODCALLTYPE DSB_SetVol(void* self, LONG v) { return ((DSBProxy*)self)->inner->SetVolume(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetPan(void* self, LONG v) { return ((DSBProxy*)self)->inner->SetPan(v); }
static HRESULT STDMETHODCALLTYPE DSB_SetFreq(void* self, DWORD v) { return ((DSBProxy*)self)->inner->SetFrequency(v); }
static HRESULT STDMETHODCALLTYPE DSB_Stop(void* self)
{
    InterlockedIncrement(&g_stops);
    if (InterlockedIncrement(&g_audioLogged) <= kAudioLogLimit)
    {
        DEEP_SCAN_LOG("Остановка звука (Stop).");
    }
    return ((DSBProxy*)self)->inner->Stop();
}
static HRESULT STDMETHODCALLTYPE DSB_Unlock(void* self, LPVOID a, DWORD b, LPVOID c, DWORD d) { return ((DSBProxy*)self)->inner->Unlock(a, b, c, d); }
static HRESULT STDMETHODCALLTYPE DSB_Restore(void* self)
{
    InterlockedIncrement(&g_restores);
    DEEP_SCAN_LOG("ВНИМАНИЕ: аудиобуфер ВОССТАНОВЛЕН (Restore) - он был потерян (audio device lost).");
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
/////////////////////////////////////////////////////////////////////////////
// Detour_DirectSoundCreate8
// --------------------------------------------------------------------------
// Перехватываем создание главного объекта DirectSound и подсовываем ПРОКСИ.
/////////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_DirectSoundCreate8(LPCGUID pcGuidDevice, LPDIRECTSOUND8* ppDS8, LPUNKNOWN pUnkOuter)
{
    DEEP_SCAN_LOG("Перехвачен вызов DirectSoundCreate8.");
    IDirectSound8* real = NULL;
    HRESULT hr = pOriginal_DirectSoundCreate8(pcGuidDevice, &real, pUnkOuter);
    if (FAILED(hr))
    {
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: 0x%X", hr);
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
            DEEP_SCAN_LOG("  -> УСПЕХ. Объект IDirectSound8 обёрнут в прокси: 0x%p -> 0x%p", real, p);
        }
        else
        {
            if (ppDS8 != NULL) *ppDS8 = real;
            DEEP_SCAN_LOG("  -> УСПЕХ. Объект IDirectSound8: 0x%p (прокси не создан).", real);
        }
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_DirectSoundCreate (классический)
/////////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_DirectSoundCreate(LPCGUID pcGuidDevice, LPDIRECTSOUND* ppDS, LPUNKNOWN pUnkOuter)
{
    DEEP_SCAN_LOG("Перехвачен вызов DirectSoundCreate (классический).");
    IDirectSound* real = NULL;
    HRESULT hr = pOriginal_DirectSoundCreate(pcGuidDevice, &real, pUnkOuter);
    if (FAILED(hr))
    {
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: 0x%X", hr);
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
            DEEP_SCAN_LOG("  -> УСПЕХ. Объект IDirectSound обёрнут в прокси: 0x%p -> 0x%p", real, p);
        }
        else
        {
            if (ppDS != NULL) *ppDS = real;
            DEEP_SCAN_LOG("  -> УСПЕХ. Объект IDirectSound: 0x%p (прокси не создан).", real);
        }
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// InitAudioMonitor
/////////////////////////////////////////////////////////////////////////////
void InitAudioMonitor()
{
    DEEP_SCAN_LOG("Инициализация Аудио Монитора...");
    InterlockedExchange(&g_buffersCreated, 0);
    InterlockedExchange(&g_plays, 0);
    InterlockedExchange(&g_stops, 0);
    InterlockedExchange(&g_restores, 0);
    InterlockedExchange(&g_coopLevels, 0);
    InterlockedExchange(&g_audioLogged, 0);
    HMODULE hDSound = GetModuleHandleA("dsound.dll");
    LPVOID pTarget8 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate8");
    if (pTarget8 != NULL)
    {
        if (MH_CreateHook(pTarget8, &Detour_DirectSoundCreate8, reinterpret_cast<LPVOID*>(&pOriginal_DirectSoundCreate8)) == MH_OK &&
            MH_EnableHook(pTarget8) == MH_OK)
        {
            DEEP_SCAN_LOG("Хук на DirectSoundCreate8 установлен.");
        }
        else
        {
            DEEP_SCAN_LOG("ОШИБКА: Не удалось установить хук для DirectSoundCreate8!");
        }
    }
    else
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось найти адрес функции DirectSoundCreate8 в dsound.dll!");
    }
    LPVOID pTarget = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate");
    if (pTarget != NULL)
    {
        if (MH_CreateHook(pTarget, &Detour_DirectSoundCreate, reinterpret_cast<LPVOID*>(&pOriginal_DirectSoundCreate)) == MH_OK &&
            MH_EnableHook(pTarget) == MH_OK)
        {
            DEEP_SCAN_LOG("Хук на DirectSoundCreate (классический) установлен.");
        }
        else
        {
            DEEP_SCAN_LOG("ПРЕДУПРЕЖДЕНИЕ: Не удалось установить хук для DirectSoundCreate.");
        }
    }
    else
    {
        DEEP_SCAN_LOG("ПРЕДУПРЕЖДЕНИЕ: DirectSoundCreate не найден в dsound.dll!");
    }
    DEEP_SCAN_LOG("Аудио Монитор активирован (COM-прокси).");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownAudioMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownAudioMonitor()
{
    DEEP_SCAN_LOG("Отключение Аудио Монитора...");
    HMODULE hDSound = GetModuleHandleA("dsound.dll");
    if (hDSound != NULL)
    {
        LPVOID p1 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate8");
        if (p1) { MH_DisableHook(p1); MH_RemoveHook(p1); }
        LPVOID p2 = (LPVOID)GetProcAddress(hDSound, "DirectSoundCreate");
        if (p2) { MH_DisableHook(p2); MH_RemoveHook(p2); }
    }
    DEEP_SCAN_LOG("ИТОГИ АУДИОСЕССИИ:");
    DEEP_SCAN_LOG("  Буферов создано: %d", (int)g_buffersCreated);
    DEEP_SCAN_LOG("  SetCooperativeLevel: %d, Play: %d, Stop: %d, Restore (после потери): %d",
        (int)g_coopLevels, (int)g_plays, (int)g_stops, (int)g_restores);
    DEEP_SCAN_LOG("Аудио Монитор отключен.");
}
/////////////////////////////////////////////////////////////////////////////