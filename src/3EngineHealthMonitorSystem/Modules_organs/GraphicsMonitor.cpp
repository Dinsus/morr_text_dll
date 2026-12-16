// src/3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.h"
#include "MinHook.h"
#include <d3d8.h> // Подключаем заголовочный файл DirectX 8
#include <intrin.h> // _ReturnAddress
#include "Headers_2HelperFunctions/ErrorUtils.h"
// --- 1. Память для хранения оригинальных функций ---
// Morrowind использует DirectX 8, поэтому мы перехватываем его функцию создания.
typedef IDirect3D8* (WINAPI* DIRECT3DCREATE8_T)(UINT);
DIRECT3DCREATE8_T pOriginal_Direct3DCreate8 = NULL;
// Фаза 2.3: оригиналы методов Direct3D 8, подменяемых через vtable.
typedef HRESULT(STDMETHODCALLTYPE* D3D8_CREATEDEVICE_T)(IDirect3D8*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice8**);
typedef HRESULT(STDMETHODCALLTYPE* DEV_RESET_T)(IDirect3DDevice8*, D3DPRESENT_PARAMETERS*);
typedef HRESULT(STDMETHODCALLTYPE* DEV_PRESENT_T)(IDirect3DDevice8*, CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*);
typedef HRESULT(STDMETHODCALLTYPE* DEV_CREATETEXTURE_T)(IDirect3DDevice8*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture8**);
typedef HRESULT(STDMETHODCALLTYPE* DEV_CREATEVB_T)(IDirect3DDevice8*, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer8**);
typedef HRESULT(STDMETHODCALLTYPE* DEV_CREATEIB_T)(IDirect3DDevice8*, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer8**);
static D3D8_CREATEDEVICE_T pOrigD3D8_CreateDevice = NULL;
static DEV_RESET_T pOrigDev_Reset = NULL;
static DEV_PRESENT_T pOrigDev_Present = NULL;
static DEV_CREATETEXTURE_T pOrigDev_CreateTexture = NULL;
static DEV_CREATEVB_T pOrigDev_CreateVertexBuffer = NULL;
static DEV_CREATEIB_T pOrigDev_CreateIndexBuffer = NULL;
// Объекты, чьи vtables мы подменили (для восстановления на шатдауне).
static IDirect3D8* g_pD3D = NULL;
static IDirect3DDevice8* g_pDevice = NULL;
// Фаза 2.3: счётчики графической сессии.
static volatile LONG g_devicesCreated = 0;
static volatile LONG g_framesPresented = 0;
static volatile LONG g_deviceLostEvents = 0;
static volatile LONG g_deviceResets = 0;
static volatile LONG g_texturesCreated = 0;
static volatile LONG g_vbsCreated = 0;
static volatile LONG g_ibsCreated = 0;
static volatile LONG g_devLostLogged = 0;
static const LONG kResLogLimit = 50; // лимит детальных логов ресурсов
static volatile LONG g_resLogged = 0;
static DWORD g_sessionStartTick = 0;
// Слоты vtable Direct3D 8.
// IDirect3D8::CreateDevice = слот 15.
// IDirect3DDevice8: Reset=14, Present=15, CreateTexture=20,
// CreateVertexBuffer=23, CreateIndexBuffer=24.
enum { V_D3D8_CREATEDEVICE = 15 };
enum { V_DEV_RESET = 14, V_DEV_PRESENT = 15, V_DEV_CREATETEXTURE = 20, V_DEV_CREATEVB = 23, V_DEV_CREATEIB = 24 };
enum { V_TEX_RELEASE = 2 }; // IUnknown::Release у IDirect3DTexture8
/////////////////////////////////////////////////////////////////////////////
// G.2 (HealthEngine3 §5.3): учёт VRAM + сайты создания + штормы DEVICELOST
/////////////////////////////////////////////////////////////////////////////
// Таблица отслеживаемых текстур (для ловли Release -> освобождение VRAM).
struct TexTrack { IDirect3DTexture8* ptr; LONG64 bytes; LONG released; };
static TexTrack g_texTrack[1024];
static volatile LONG g_trackCount = 0;
static volatile LONG g_trackLost = 0;      // не влезли в лимит 1024
static volatile LONG64 g_vramCreatedBytes = 0;
static volatile LONG64 g_vramReleasedBytes = 0;
typedef ULONG(STDMETHODCALLTYPE* TEX_RELEASE_T)(IDirect3DTexture8*);
static TEX_RELEASE_T g_origTexRelease = NULL;
static bool g_releaseHooked = false;
static IDirect3DTexture8* g_firstTexForVtable = NULL;
// Сайты создания ресурсов (адрес возврата -> счётчик).
struct ResSite { DWORD addr; LONG count; };
static ResSite g_texSites[64];  static volatile LONG g_texSiteCount = 0;
static ResSite g_vbSites[16];   static volatile LONG g_vbSiteCount = 0;
static ResSite g_ibSites[16];   static volatile LONG g_ibSiteCount = 0;
static volatile LONG64 g_vbBytes = 0;
static volatile LONG64 g_ibBytes = 0;
// Шторм потери устройства: кольцо моментов потерь.
static DWORD g_lostTimes[16];
static volatile LONG g_lostIdx = 0;
static volatile LONG g_storms = 0;
static DWORD g_lastStormTick = 0;
// D3DX-загрузки (имена файлов текстур у MGE XE и движка).
typedef HRESULT(WINAPI* D3DX_CREATE_TEX_A_T)(void*, LPCSTR, void**);
typedef HRESULT(WINAPI* D3DX_CREATE_TEX_W_T)(void*, LPCWSTR, void**);
static D3DX_CREATE_TEX_A_T g_origD3dxA = NULL;
static D3DX_CREATE_TEX_W_T g_origD3dxW = NULL;
static HMODULE g_hD3dx = NULL;
static volatile LONG g_d3dxLoads = 0;
static volatile LONG g_d3dxLogged = 0;
/////////////////////////////////////////////////////////////////////////////
// HookVtableSlot
// --------------------------------------------------------------------------
// Фаза 2.3: подменяем один слот vtable COM-объекта. vtable обычно лежит
// в read-only памяти, поэтому сначала VirtualProtect > PAGE_READWRITE.
/////////////////////////////////////////////////////////////////////////////
static bool HookVtableSlot(void* obj, unsigned index, void* detour, void** orig)
{
    if (obj == NULL || detour == NULL) return false;
    void** vtbl = *((void***)obj);
    if (vtbl == NULL) return false;
    DWORD oldProt = 0;
    if (!VirtualProtect(&vtbl[index], sizeof(void*), PAGE_READWRITE, &oldProt)) return false;
    *orig = vtbl[index];
    vtbl[index] = detour;
    DWORD unused = 0;
    VirtualProtect(&vtbl[index], sizeof(void*), oldProt, &unused);
    return true;
}
/////////////////////////////////////////////////////////////////////////////
// Вспомогательные: размер текстуры в байтах, сайты, разрешение адресов.
/////////////////////////////////////////////////////////////////////////////
static unsigned GfxFormatBpp(D3DFORMAT f)
{
    switch (f)
    {
    case D3DFMT_R8G8B8: return 3;
    case D3DFMT_A8R8G8B8: case D3DFMT_X8R8G8B8:
    case D3DFMT_A2B10G10R10: case D3DFMT_A2W10V10U10: return 4;
    case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5: case D3DFMT_A1R5G5B5:
    case D3DFMT_A4R4G4B4: case D3DFMT_A8R3G3B2: case D3DFMT_X4R4G4B4:
    case D3DFMT_A8P8: case D3DFMT_A8L8: return 2;
    case D3DFMT_R3G3B2: case D3DFMT_A8: case D3DFMT_P8: case D3DFMT_L8:
    case D3DFMT_A4L4: return 1;
    default: return 2;
    }
}
static LONG64 GfxTexBytes(UINT w, UINT h, UINT levels, D3DFORMAT f)
{
    if (w == 0) w = 1; if (h == 0) h = 1;
    if (f == D3DFMT_DXT1 || f == D3DFMT_DXT2 || f == D3DFMT_DXT3 || f == D3DFMT_DXT4 || f == D3DFMT_DXT5)
    {
        unsigned blockBytes = (f == D3DFMT_DXT1) ? 8 : 16;
        LONG64 total = 0;
        unsigned steps = (levels == 0) ? 16 : levels;
        for (unsigned i = 0; i < steps; ++i)
        {
            unsigned bw = (w + 3) / 4; if (bw == 0) bw = 1;
            unsigned bh = (h + 3) / 4; if (bh == 0) bh = 1;
            total += (LONG64)bw * bh * blockBytes;
            if (w == 1 && h == 1) break;
            w = (w > 1) ? w / 2 : 1; h = (h > 1) ? h / 2 : 1;
        }
        return total;
    }
    unsigned bpp = GfxFormatBpp(f);
    LONG64 total = 0;
    unsigned steps = (levels == 0) ? 16 : levels;
    for (unsigned i = 0; i < steps; ++i)
    {
        total += (LONG64)w * h * bpp;
        if (w == 1 && h == 1) break;
        w = (w > 1) ? w / 2 : 1; h = (h > 1) ? h / 2 : 1;
    }
    return total;
}
static void InsertSite(ResSite* t, volatile LONG* cnt, LONG cap, DWORD addr)
{
    if (addr == 0) return;
    LONG n = *cnt;
    for (LONG i = 0; i < n && i < cap; ++i)
    {
        if (t[i].addr == addr) { InterlockedIncrement(&t[i].count); return; }
    }
    if (n < cap)
    {
        // простая неатомарная вставка (гонки безвредны для статистики)
        t[n].addr = addr; t[n].count = 1;
        InterlockedIncrement(cnt);
        return;
    }
    // выбор минимума: заменить самый редкий сайт
    LONG worst = 0;
    for (LONG i = 1; i < cap; ++i) if (t[i].count < t[worst].count) worst = i;
    t[worst].addr = addr; t[worst].count = 1;
}
static void ResolveSite(DWORD addr, char* out, int outSize)
{
    out[0] = 0;
    HMODULE h = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)addr, &h) && h != NULL)
    {
        char modPath[MAX_PATH];
        if (GetModuleFileNameA(h, modPath, MAX_PATH) > 0)
        {
            const char* base = modPath;
            for (const char* p = modPath; *p; ++p) if (*p == '\\' || *p == '/') base = p + 1;
            wsprintfA(out, "%s+0x%X", base, addr - (DWORD)(DWORD_PTR)h);
        }
    }
    if (out[0] == 0) wsprintfA(out, "0x%08X", addr);
}
static void TrackTexture(IDirect3DTexture8* pTex, LONG64 bytes)
{
    if (pTex == NULL) return;
    LONG idx = InterlockedIncrement(&g_trackCount) - 1;
    if (idx >= 1024) { InterlockedIncrement(&g_trackLost); return; }
    g_texTrack[idx].ptr = pTex;
    g_texTrack[idx].bytes = bytes;
    g_texTrack[idx].released = 0;
    InterlockedExchangeAdd64(&g_vramCreatedBytes, bytes);
}
static void UntrackTexture(IDirect3DTexture8* pTex)
{
    if (pTex == NULL) return;
    LONG n = g_trackCount; if (n > 1024) n = 1024;
    for (LONG i = 0; i < n; ++i)
    {
        TexTrack* t = &g_texTrack[i];
        if (t->ptr == pTex && InterlockedCompareExchange(&t->released, 1, 0) == 0)
        {
            InterlockedExchangeAdd64(&g_vramReleasedBytes, t->bytes);
            return;
        }
    }
}
/////////////////////////////////////////////////////////////////////////////
// Detour_TexRelease: ловим освобождение VRAM.
// Внимание: vtable у IDirect3DTexture8 ОБЩИЙ на класс, поэтому детур
// вызывается для ВСЕХ текстур - ищем self в таблице отслеживаемых.
/////////////////////////////////////////////////////////////////////////////
static ULONG STDMETHODCALLTYPE Detour_TexRelease(IDirect3DTexture8* self)
{
    if (self != NULL) UntrackTexture(self);
    return g_origTexRelease(self);
}
static void InstallReleaseHook(IDirect3DTexture8* pTex)
{
    if (g_releaseHooked || pTex == NULL) return;
    if (HookVtableSlot(pTex, V_TEX_RELEASE, (void*)&Detour_TexRelease, (void**)&g_origTexRelease))
    {
        g_releaseHooked = true;
        g_firstTexForVtable = pTex;
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DTexture8::Release установлен (учёт освобождения VRAM).", "  -> Hook on IDirect3DTexture8::Release installed (VRAM release tracking)."));
    }
}
/////////////////////////////////////////////////////////////////////////////
// D3DX-детуры: имена файлов текстур (MGE XE / d3dx9, d3dx8).
/////////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_D3dxCreateTexA(void* dev, LPCSTR pSrcFile, void** ppTexture)
{
    if (pSrcFile != NULL && InterlockedIncrement(&g_d3dxLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("D3DX-загрузка текстуры: \"%s\"", "D3DX texture load: \"%s\""), pSrcFile);
    }
    InterlockedIncrement(&g_d3dxLoads);
    return g_origD3dxA(dev, pSrcFile, ppTexture);
}
static HRESULT WINAPI Detour_D3dxCreateTexW(void* dev, LPCWSTR pSrcFile, void** ppTexture)
{
    if (InterlockedIncrement(&g_d3dxLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("D3DX-загрузка текстуры (W-имя): вызов #%d", "D3DX texture load (W name): call #%d"), (int)g_d3dxLoads);
    }
    InterlockedIncrement(&g_d3dxLoads);
    return g_origD3dxW(dev, pSrcFile, ppTexture);
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Dev_CreateTexture / CreateVertexBuffer / CreateIndexBuffer
// --------------------------------------------------------------------------
// Фаза 2.3 + G.2: счётчики ресурсов, VRAM-учёт, сайты создания.
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateTexture(IDirect3DDevice8* self, UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture8** ppTexture)
{
    InterlockedIncrement(&g_texturesCreated);
    DWORD ret = (DWORD)_ReturnAddress();
    InsertSite(g_texSites, &g_texSiteCount, 64, ret);
    LONG64 bytes = GfxTexBytes(Width, Height, Levels, Format);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Создание текстуры: %ux%u, уровней=%u, формат=%u (~%I64u б, ret=0x%08X)", "Creating texture: %ux%u, levels=%u, format=%u (~%I64u bytes, ret=0x%08X)"), Width, Height, Levels, (unsigned)Format, bytes, ret);
    }
    HRESULT hr = pOrigDev_CreateTexture(self, Width, Height, Levels, Usage, Format, Pool, ppTexture);
    if (SUCCEEDED(hr) && ppTexture != NULL && *ppTexture != NULL)
    {
        TrackTexture(*ppTexture, bytes);
        InstallReleaseHook(*ppTexture);
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateVertexBuffer(IDirect3DDevice8* self, UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** ppVertexBuffer)
{
    InterlockedIncrement(&g_vbsCreated);
    DWORD ret = (DWORD)_ReturnAddress();
    InsertSite(g_vbSites, &g_vbSiteCount, 16, ret);
    InterlockedExchangeAdd64(&g_vbBytes, (LONG64)Length);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Создание VertexBuffer: длина=%u, FVF=0x%X (ret=0x%08X)", "Creating VertexBuffer: length=%u, FVF=0x%X (ret=0x%08X)"), Length, FVF, ret);
    }
    return pOrigDev_CreateVertexBuffer(self, Length, Usage, FVF, Pool, ppVertexBuffer);
}
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateIndexBuffer(IDirect3DDevice8* self, UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DIndexBuffer8** ppIndexBuffer)
{
    InterlockedIncrement(&g_ibsCreated);
    DWORD ret = (DWORD)_ReturnAddress();
    InsertSite(g_ibSites, &g_ibSiteCount, 16, ret);
    InterlockedExchangeAdd64(&g_ibBytes, (LONG64)Length);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Создание IndexBuffer: длина=%u (ret=0x%08X)", "Creating IndexBuffer: length=%u (ret=0x%08X)"), Length, ret);
    }
    return pOrigDev_CreateIndexBuffer(self, Length, Usage, Format, Pool, ppIndexBuffer);
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Dev_Reset
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_Reset(IDirect3DDevice8* self, D3DPRESENT_PARAMETERS* pPresentationParameters)
{
    InterlockedIncrement(&g_deviceResets);
    DEEP_SCAN_LOG(TEXT_RUEN("Устройство сбрасывается (Reset) - восстановление после потери/смены режима.", "Device resetting (Reset) - recovery after loss/mode change."));
    return pOrigDev_Reset(self, pPresentationParameters);
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Dev_Present
// --------------------------------------------------------------------------
// Горячий путь! Только счётчик Interlocked; лог раз в 600 кадров.
// G.2: D3DERR_DEVICELOST -> счётчик + детект ШТОРМА (>=3 потерь за 10 с).
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_Present(IDirect3DDevice8* self, CONST RECT* pSourceRect, CONST RECT* pDestRect, HWND hDestWindowOverride, CONST RGNDATA* pDirtyRegion)
{
    LONG frame = InterlockedIncrement(&g_framesPresented);
    if ((frame % 600) == 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("Кадр N %d: графический конвейер работает.", "Frame N %d: graphics pipeline running."), (int)frame);
    }
    HRESULT hr = pOrigDev_Present(self, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
    if (hr == D3DERR_DEVICELOST)
    {
        InterlockedIncrement(&g_deviceLostEvents);
        DWORD now = GetTickCount();
        LONG idx = InterlockedIncrement(&g_lostIdx) - 1;
        g_lostTimes[idx & 15] = now;
        LONG within = 0;
        for (LONG i = 0; i < 16; ++i)
        {
            DWORD t = g_lostTimes[i];
            if (t != 0 && (now - t) <= 10000) ++within;
        }
        if (within >= 3 && (now - g_lastStormTick) > 5000)
        {
            g_lastStormTick = now;
            InterlockedIncrement(&g_storms);
            DEEP_SCAN_LOG(TEXT_RUEN("!!! ШТОРМ ПОТЕРИ УСТРОЙСТВА: %d потерь за 10 секунд !!!", "!!! DEVICE LOSS STORM: %d losses in 10 seconds !!!"), (int)within);
        }
        if (InterlockedExchange(&g_devLostLogged, 1) == 0)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ВНИМАНИЕ: УСТРОЙСТВО ПОТЕРЯНО (Present вернул D3DERR_DEVICELOST).", "WARNING: DEVICE LOST (Present returned D3DERR_DEVICELOST)."));
        }
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_D3D8_CreateDevice
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_D3D8_CreateDevice(
    IDirect3D8* self,
    UINT Adapter,
    D3DDEVTYPE DeviceType,
    HWND hFocusWindow,
    DWORD BehaviorFlags,
    D3DPRESENT_PARAMETERS* pPresentationParameters,
    IDirect3DDevice8** ppReturnedDeviceInterface)
{
    DEEP_SCAN_LOG(TEXT_RUEN("Перехвачен вызов CreateDevice: адаптер=%u, тип=%u, окно=0x%p, флаги=0x%X", "Intercepted CreateDevice call: adapter=%u, type=%u, window=0x%p, flags=0x%X"),
        Adapter, (unsigned)DeviceType, hFocusWindow, BehaviorFlags);
    HRESULT hr = pOrigD3D8_CreateDevice(self, Adapter, DeviceType, hFocusWindow,
        BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface != NULL && *ppReturnedDeviceInterface != NULL)
    {
        InterlockedIncrement(&g_devicesCreated);
        DEEP_SCAN_LOG(TEXT_RUEN("  -> УСПЕХ. Устройство IDirect3DDevice8: 0x%p", "  -> SUCCESS. IDirect3DDevice8 device: 0x%p"), *ppReturnedDeviceInterface);
        IDirect3DDevice8* pDev = *ppReturnedDeviceInterface;
        if (HookVtableSlot(pDev, V_DEV_RESET, &Detour_Dev_Reset, (void**)&pOrigDev_Reset))
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DDevice8::Reset установлен.", "  -> Hook on IDirect3DDevice8::Reset installed."));
        if (HookVtableSlot(pDev, V_DEV_PRESENT, &Detour_Dev_Present, (void**)&pOrigDev_Present))
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DDevice8::Present установлен (счётчик кадров).", "  -> Hook on IDirect3DDevice8::Present installed (frame counter)."));
        if (HookVtableSlot(pDev, V_DEV_CREATETEXTURE, &Detour_Dev_CreateTexture, (void**)&pOrigDev_CreateTexture))
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DDevice8::CreateTexture установлен.", "  -> Hook on IDirect3DDevice8::CreateTexture installed."));
        if (HookVtableSlot(pDev, V_DEV_CREATEVB, &Detour_Dev_CreateVertexBuffer, (void**)&pOrigDev_CreateVertexBuffer))
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DDevice8::CreateVertexBuffer установлен.", "  -> Hook on IDirect3DDevice8::CreateVertexBuffer installed."));
        if (HookVtableSlot(pDev, V_DEV_CREATEIB, &Detour_Dev_CreateIndexBuffer, (void**)&pOrigDev_CreateIndexBuffer))
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3DDevice8::CreateIndexBuffer установлен.", "  -> Hook on IDirect3DDevice8::CreateIndexBuffer installed."));
        g_pDevice = pDev;
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. HRESULT=0x%08X", "  -> RESULT: FAILURE. HRESULT=0x%08X"), (unsigned)hr);
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Direct3DCreate8
/////////////////////////////////////////////////////////////////////////////
static IDirect3D8* WINAPI Detour_Direct3DCreate8(UINT SDKVersion)
{
    DEEP_SCAN_LOG(TEXT_RUEN("Перехвачен вызов Direct3DCreate8. SDK Version: %u", "Intercepted Direct3DCreate8 call. SDK Version: %u"), SDKVersion);
    IDirect3D8* pD3D = pOriginal_Direct3DCreate8(SDKVersion);
    if (pD3D == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Не удалось создать объект IDirect3D8.%s", "  -> RESULT: FAILURE. Failed to create IDirect3D8 object.%s"), GetLastErrorString());
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: УСПЕХ. Объект IDirect3D8 создан по адресу: 0x%p", "  -> RESULT: SUCCESS. IDirect3D8 object created at address: 0x%p"), pD3D);
        if (HookVtableSlot(pD3D, V_D3D8_CREATEDEVICE, &Detour_D3D8_CreateDevice, (void**)&pOrigD3D8_CreateDevice))
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> Хук на IDirect3D8::CreateDevice установлен (vtable слот 15).", "  -> Hook on IDirect3D8::CreateDevice installed (vtable slot 15)."));
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ПРЕДУПРЕЖДЕНИЕ: не удалось подменить CreateDevice в vtable.", "  -> WARNING: failed to replace CreateDevice in vtable."));
        }
        g_pD3D = pD3D;
    }
    return pD3D;
}
/////////////////////////////////////////////////////////////////////////////
// InitGraphicsMonitor
/////////////////////////////////////////////////////////////////////////////
void InitGraphicsMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Графического Монитора...", "Initializing Graphics Monitor..."));
    // Сброс счётчиков сессии.
    InterlockedExchange(&g_devicesCreated, 0);
    InterlockedExchange(&g_framesPresented, 0);
    InterlockedExchange(&g_deviceLostEvents, 0);
    InterlockedExchange(&g_deviceResets, 0);
    InterlockedExchange(&g_texturesCreated, 0);
    InterlockedExchange(&g_vbsCreated, 0);
    InterlockedExchange(&g_ibsCreated, 0);
    InterlockedExchange(&g_devLostLogged, 0);
    InterlockedExchange(&g_resLogged, 0);
    // G.2: сброс новых счётчиков.
    InterlockedExchange(&g_trackCount, 0);
    InterlockedExchange(&g_trackLost, 0);
    InterlockedExchange64(&g_vramCreatedBytes, 0);
    InterlockedExchange64(&g_vramReleasedBytes, 0);
    InterlockedExchange(&g_texSiteCount, 0);
    InterlockedExchange(&g_vbSiteCount, 0);
    InterlockedExchange(&g_ibSiteCount, 0);
    InterlockedExchange64(&g_vbBytes, 0);
    InterlockedExchange64(&g_ibBytes, 0);
    InterlockedExchange(&g_lostIdx, 0);
    InterlockedExchange(&g_storms, 0);
    g_lastStormTick = 0;
    InterlockedExchange(&g_d3dxLoads, 0);
    InterlockedExchange(&g_d3dxLogged, 0);
    for (LONG i = 0; i < 16; ++i) g_lostTimes[i] = 0;
    for (LONG i = 0; i < 64; ++i) { g_texSites[i].addr = 0; g_texSites[i].count = 0; }
    for (LONG i = 0; i < 16; ++i) { g_vbSites[i].addr = 0; g_vbSites[i].count = 0; g_ibSites[i].addr = 0; g_ibSites[i].count = 0; }
    for (LONG i = 0; i < 1024; ++i) { g_texTrack[i].ptr = NULL; g_texTrack[i].bytes = 0; g_texTrack[i].released = 0; }
    g_sessionStartTick = GetTickCount();
    // Основной хук: Direct3DCreate8.
    HMODULE hD3D8 = GetModuleHandleA("d3d8.dll");
    LPVOID pTarget = (LPVOID)GetProcAddress(hD3D8, "Direct3DCreate8");
    if (pTarget == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось найти адрес функции Direct3DCreate8 в d3d8.dll!", "ERROR: Failed to find address of Direct3DCreate8 in d3d8.dll!"));
        return;
    }
    if (MH_CreateHook(pTarget, &Detour_Direct3DCreate8, reinterpret_cast<LPVOID*>(&pOriginal_Direct3DCreate8)) != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать хук для Direct3DCreate8!", "ERROR: Failed to create hook for Direct3DCreate8!"));
        return;
    }
    if (MH_EnableHook(pTarget) != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось включить хук для Direct3DCreate8!", "ERROR: Failed to enable hook for Direct3DCreate8!"));
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Графический Монитор активирован. Хук на Direct3DCreate8 установлен.", "Graphics Monitor activated. Hook on Direct3DCreate8 installed."));
    // G.2: D3DX-хуки (имена файлов текстур). Ищем любой загруженный d3dx.
    const char* d3dxNames[] = {
        "d3dx9_43.dll", "d3dx9_42.dll", "d3dx9_41.dll", "d3dx9_40.dll", "d3dx9_39.dll",
        "d3dx9_38.dll", "d3dx9_37.dll", "d3dx9_36.dll", "d3dx9_35.dll", "d3dx9_34.dll",
        "d3dx9_33.dll", "d3dx9_32.dll", "d3dx9_31.dll", "d3dx9_30.dll", "d3dx9_29.dll",
        "d3dx9_28.dll", "d3dx9_27.dll", "d3dx9_26.dll", "d3dx9_25.dll", "d3dx9_24.dll",
        "d3dx8.dll"
    };
    for (unsigned i = 0; i < sizeof(d3dxNames) / sizeof(d3dxNames[0]); ++i)
    {
        HMODULE h = GetModuleHandleA(d3dxNames[i]);
        if (h != NULL) { g_hD3dx = h; break; }
    }
    if (g_hD3dx != NULL)
    {
        LPVOID pa = (LPVOID)GetProcAddress(g_hD3dx, "D3DXCreateTextureFromFileA");
        LPVOID pw = (LPVOID)GetProcAddress(g_hD3dx, "D3DXCreateTextureFromFileW");
        if (pa != NULL && MH_CreateHook(pa, &Detour_D3dxCreateTexA, reinterpret_cast<LPVOID*>(&g_origD3dxA)) == MH_OK)
            MH_EnableHook(pa);
        if (pw != NULL && MH_CreateHook(pw, &Detour_D3dxCreateTexW, reinterpret_cast<LPVOID*>(&g_origD3dxW)) == MH_OK)
            MH_EnableHook(pw);
        DEEP_SCAN_LOG(TEXT_RUEN("D3DX-хуки загрузки текстур: A=%s, W=%s.", "D3DX texture load hooks: A=%s, W=%s."),
            (g_origD3dxA != NULL) ? TEXT_RUEN("установлен", "installed") : TEXT_RUEN("нет", "none"),
            (g_origD3dxW != NULL) ? TEXT_RUEN("установлен", "installed") : TEXT_RUEN("нет", "none"));
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("D3DX-модули не найдены - хуки имён D3DX пропущены.", "D3DX modules not found - D3DX name hooks skipped."));
    }
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownGraphicsMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownGraphicsMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Графического Монитора...", "Shutting down Graphics Monitor..."));
    // G.2: восстановить Release-хук текстур (общий vtable).
    if (g_releaseHooked && g_firstTexForVtable != NULL && g_origTexRelease != NULL)
    {
        __try
        {
            void** vtbl = *((void***)g_firstTexForVtable);
            if (vtbl != NULL && vtbl[V_TEX_RELEASE] == (void*)&Detour_TexRelease)
            {
                DWORD oldProt = 0;
                if (VirtualProtect(&vtbl[V_TEX_RELEASE], sizeof(void*), PAGE_READWRITE, &oldProt))
                {
                    vtbl[V_TEX_RELEASE] = (void*)g_origTexRelease;
                    DWORD unused = 0;
                    VirtualProtect(&vtbl[V_TEX_RELEASE], sizeof(void*), oldProt, &unused);
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Предупреждение: текстуры D3D уже уничтожены движком - Release-хук не восстановлен.", "Warning: D3D textures already destroyed by the engine - Release hook not restored."));
        }
    }
    // Фаза 2.3: восстанавливаем vtable-слоты, если объекты ещё живы.
    // HealthEngine3: к моменту нашего шатдауна движок мог УЖЕ УНИЧТОЖИТЬ
    // объекты D3D (краш при выходе, text.dll offset 0x12d1f, mov esi,[esi]).
    if (g_pD3D != NULL && pOrigD3D8_CreateDevice != NULL)
    {
        __try
        {
            void** vtbl = *((void***)g_pD3D);
            if (vtbl != NULL && vtbl[V_D3D8_CREATEDEVICE] == (void*)&Detour_D3D8_CreateDevice)
            {
                DWORD oldProt = 0;
                if (VirtualProtect(&vtbl[V_D3D8_CREATEDEVICE], sizeof(void*), PAGE_READWRITE, &oldProt))
                {
                    vtbl[V_D3D8_CREATEDEVICE] = pOrigD3D8_CreateDevice;
                    DWORD unused = 0;
                    VirtualProtect(&vtbl[V_D3D8_CREATEDEVICE], sizeof(void*), oldProt, &unused);
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Предупреждение: объект IDirect3D8 уже уничтожен движком - восстановление слота CreateDevice пропущено.", "Warning: IDirect3D8 object already destroyed by the engine - CreateDevice slot restore skipped."));
        }
    }
    if (g_pDevice != NULL)
    {
        __try
        {
            void** vtbl = *((void***)g_pDevice);
            if (vtbl != NULL && vtbl[V_DEV_RESET] == (void*)&Detour_Dev_Reset)
            {
                DWORD oldProt = 0;
                if (VirtualProtect(&vtbl[V_DEV_RESET], (V_DEV_CREATEIB - V_DEV_RESET + 1) * sizeof(void*), PAGE_READWRITE, &oldProt))
                {
                    vtbl[V_DEV_RESET] = pOrigDev_Reset;
                    vtbl[V_DEV_PRESENT] = pOrigDev_Present;
                    vtbl[V_DEV_CREATETEXTURE] = pOrigDev_CreateTexture;
                    vtbl[V_DEV_CREATEVB] = pOrigDev_CreateVertexBuffer;
                    vtbl[V_DEV_CREATEIB] = pOrigDev_CreateIndexBuffer;
                    DWORD unused = 0;
                    VirtualProtect(&vtbl[V_DEV_RESET], (V_DEV_CREATEIB - V_DEV_RESET + 1) * sizeof(void*), oldProt, &unused);
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Предупреждение: устройство IDirect3DDevice8 уже уничтожено движком - восстановление слотов пропущено.", "Warning: IDirect3DDevice8 device already destroyed by the engine - slot restore skipped."));
        }
    }
    HMODULE hD3D8 = GetModuleHandleA("d3d8.dll");
    LPVOID pTarget = (LPVOID)GetProcAddress(hD3D8, "Direct3DCreate8");
    if (pTarget)
    {
        MH_DisableHook(pTarget);
        MH_RemoveHook(pTarget);
    }
    // G.2: снять D3DX-хуки.
    if (g_hD3dx != NULL)
    {
        LPVOID pa = (LPVOID)GetProcAddress(g_hD3dx, "D3DXCreateTextureFromFileA");
        LPVOID pw = (LPVOID)GetProcAddress(g_hD3dx, "D3DXCreateTextureFromFileW");
        if (pa != NULL && g_origD3dxA != NULL) { MH_DisableHook(pa); MH_RemoveHook(pa); }
        if (pw != NULL && g_origD3dxW != NULL) { MH_DisableHook(pw); MH_RemoveHook(pw); }
    }
    // Итоговая сводка графической сессии.
    DWORD seconds = (GetTickCount() - g_sessionStartTick) / 1000;
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ ГРАФИЧЕСКОЙ СЕССИИ:", "GRAPHICS SESSION SUMMARY:"));
    DEEP_SCAN_LOG(TEXT_RUEN("  Устройств создано: %d", "  Devices created: %d"), (int)g_devicesCreated);
    DEEP_SCAN_LOG(TEXT_RUEN("  Кадров показано (Present): %d за ~%u сек (средний FPS: %d)", "  Frames presented (Present): %d in ~%u sec (average FPS: %d)"),
        (int)g_framesPresented, seconds, (seconds > 0) ? (int)(g_framesPresented / (LONG)seconds) : 0);
    DEEP_SCAN_LOG(TEXT_RUEN("  Потерь устройства: %d, сбросов (Reset): %d, штормов потери: %d", "  Device losses: %d, resets (Reset): %d, loss storms: %d"),
        (int)g_deviceLostEvents, (int)g_deviceResets, (int)g_storms);
    DEEP_SCAN_LOG(TEXT_RUEN("  Ресурсов создано: текстур=%d, VertexBuffer=%d, IndexBuffer=%d", "  Resources created: textures=%d, VertexBuffer=%d, IndexBuffer=%d"),
        (int)g_texturesCreated, (int)g_vbsCreated, (int)g_ibsCreated);
    DEEP_SCAN_LOG(TEXT_RUEN("  VRAM: создано %I64u КБ, освобождено %I64u КБ, ОСТАЛОСЬ %I64u КБ (%d текстур не влезли в трекинг)", "  VRAM: created %I64u KB, released %I64u KB, LEFT %I64u KB (%d textures did not fit the tracking)"),
        (LONG64)(g_vramCreatedBytes / 1024), (LONG64)(g_vramReleasedBytes / 1024),
        (LONG64)((g_vramCreatedBytes - g_vramReleasedBytes) / 1024), (int)g_trackLost);
    DEEP_SCAN_LOG(TEXT_RUEN("  Память буферов: VB = %I64u КБ, IB = %I64u КБ", "  Buffer memory: VB = %I64u KB, IB = %I64u KB"), (LONG64)(g_vbBytes / 1024), (LONG64)(g_ibBytes / 1024));
    DEEP_SCAN_LOG(TEXT_RUEN("  D3DX-загрузок текстур: %d", "  D3DX texture loads: %d"), (int)g_d3dxLoads);
    DEEP_SCAN_LOG(TEXT_RUEN("  ТОП сайтов создания текстур:", "  TOP texture creation sites:"));
    {
        LONG n = g_texSiteCount; if (n > 64) n = 64;
        for (LONG i = 0; i < n; ++i)
        {
            char site[160];
            ResolveSite(g_texSites[i].addr, site, 160);
            DEEP_SCAN_LOG(TEXT_RUEN("    %s — %d раз", "    %s — %d times"), site, (int)g_texSites[i].count);
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  ТОП сайтов создания VertexBuffer:", "  TOP VertexBuffer creation sites:"));
    {
        LONG n = g_vbSiteCount; if (n > 16) n = 16;
        for (LONG i = 0; i < n; ++i)
        {
            char site[160];
            ResolveSite(g_vbSites[i].addr, site, 160);
            DEEP_SCAN_LOG(TEXT_RUEN("    %s — %d раз", "    %s — %d times"), site, (int)g_vbSites[i].count);
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  ТОП сайтов создания IndexBuffer:", "  TOP IndexBuffer creation sites:"));
    {
        LONG n = g_ibSiteCount; if (n > 16) n = 16;
        for (LONG i = 0; i < n; ++i)
        {
            char site[160];
            ResolveSite(g_ibSites[i].addr, site, 160);
            DEEP_SCAN_LOG(TEXT_RUEN("    %s — %d раз", "    %s — %d times"), site, (int)g_ibSites[i].count);
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Графический Монитор отключен.", "Graphics Monitor shut down."));
}
/////////////////////////////////////////////////////////////////////////////