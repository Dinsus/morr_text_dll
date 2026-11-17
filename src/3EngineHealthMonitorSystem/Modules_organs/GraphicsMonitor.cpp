// src/3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.h"
#include "MinHook.h"
#include <d3d8.h> // Подключаем заголовочный файл DirectX 8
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
// Detour_Dev_CreateTexture / CreateVertexBuffer / CreateIndexBuffer
// --------------------------------------------------------------------------
// Фаза 2.3: счётчики ресурсов (текстуры, VB, IB). Редкие вызовы - логируем
// первые kResLogLimit детально.
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateTexture(IDirect3DDevice8* self, UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture8** ppTexture)
{
    InterlockedIncrement(&g_texturesCreated);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG("Создание текстуры: %ux%u, уровней=%u, формат=%u", Width, Height, Levels, (unsigned)Format);
    }
    return pOrigDev_CreateTexture(self, Width, Height, Levels, Usage, Format, Pool, ppTexture);
}
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateVertexBuffer(IDirect3DDevice8* self, UINT Length, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer8** ppVertexBuffer)
{
    InterlockedIncrement(&g_vbsCreated);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG("Создание VertexBuffer: длина=%u, FVF=0x%X", Length, FVF);
    }
    return pOrigDev_CreateVertexBuffer(self, Length, Usage, FVF, Pool, ppVertexBuffer);
}
static HRESULT STDMETHODCALLTYPE Detour_Dev_CreateIndexBuffer(IDirect3DDevice8* self, UINT Length, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DIndexBuffer8** ppIndexBuffer)
{
    InterlockedIncrement(&g_ibsCreated);
    if (InterlockedIncrement(&g_resLogged) <= kResLogLimit)
    {
        DEEP_SCAN_LOG("Создание IndexBuffer: длина=%u", Length);
    }
    return pOrigDev_CreateIndexBuffer(self, Length, Usage, Format, Pool, ppIndexBuffer);
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Dev_Reset
// --------------------------------------------------------------------------
// Фаза 2.3: Reset вызывается при восстановлении потерянного устройства
// (device lost -> restored). Фиксируем этот момент.
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_Reset(IDirect3DDevice8* self, D3DPRESENT_PARAMETERS* pPresentationParameters)
{
    InterlockedIncrement(&g_deviceResets);
    DEEP_SCAN_LOG("Устройство сбрасывается (Reset) - восстановление после потери/смены режима.");
    return pOrigDev_Reset(self, pPresentationParameters);
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Dev_Present
// --------------------------------------------------------------------------
// Фаза 2.3: Present вызывается КАЖДЫЙ кадр (горячий путь!). Поэтому внутри -
// только счётчик Interlocked; лог раз в 600 кадров (примерно раз в 10 секунд
// при 60 FPS). D3DERR_DEVICELOST фиксируется отдельным счётчиком.
/////////////////////////////////////////////////////////////////////////////
static HRESULT STDMETHODCALLTYPE Detour_Dev_Present(IDirect3DDevice8* self, CONST RECT* pSourceRect, CONST RECT* pDestRect, HWND hDestWindowOverride, CONST RGNDATA* pDirtyRegion)
{
    LONG frame = InterlockedIncrement(&g_framesPresented);
    if ((frame % 600) == 0)
    {
        DEEP_SCAN_LOG("Кадр N %d: графический конвейер работает.", (int)frame);
    }
    HRESULT hr = pOrigDev_Present(self, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
    if (hr == D3DERR_DEVICELOST)
    {
        InterlockedIncrement(&g_deviceLostEvents);
        // Логируем только первый раз, чтобы не спамить (после потери Present
        // может возвращать D3DERR_DEVICELOST каждый кадр).
        if (InterlockedExchange(&g_devLostLogged, 1) == 0)
        {
            DEEP_SCAN_LOG("ВНИМАНИЕ: УСТРОЙСТВО ПОТЕРЯНО (Present вернул D3DERR_DEVICELOST).");
        }
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_D3D8_CreateDevice
// --------------------------------------------------------------------------
// Фаза 2.3: после создания устройства подменяем его vtable: Reset, Present,
// CreateTexture, CreateVertexBuffer, CreateIndexBuffer.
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
    DEEP_SCAN_LOG("Перехвачен вызов CreateDevice: адаптер=%u, тип=%u, окно=0x%p, флаги=0x%X",
        Adapter, (unsigned)DeviceType, hFocusWindow, BehaviorFlags);
    HRESULT hr = pOrigD3D8_CreateDevice(self, Adapter, DeviceType, hFocusWindow,
        BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface != NULL && *ppReturnedDeviceInterface != NULL)
    {
        InterlockedIncrement(&g_devicesCreated);
        DEEP_SCAN_LOG("  -> УСПЕХ. Устройство IDirect3DDevice8: 0x%p", *ppReturnedDeviceInterface);
        IDirect3DDevice8* pDev = *ppReturnedDeviceInterface;
        if (HookVtableSlot(pDev, V_DEV_RESET, &Detour_Dev_Reset, (void**)&pOrigDev_Reset))
            DEEP_SCAN_LOG("  -> Хук на IDirect3DDevice8::Reset установлен.");
        if (HookVtableSlot(pDev, V_DEV_PRESENT, &Detour_Dev_Present, (void**)&pOrigDev_Present))
            DEEP_SCAN_LOG("  -> Хук на IDirect3DDevice8::Present установлен (счётчик кадров).");
        if (HookVtableSlot(pDev, V_DEV_CREATETEXTURE, &Detour_Dev_CreateTexture, (void**)&pOrigDev_CreateTexture))
            DEEP_SCAN_LOG("  -> Хук на IDirect3DDevice8::CreateTexture установлен.");
        if (HookVtableSlot(pDev, V_DEV_CREATEVB, &Detour_Dev_CreateVertexBuffer, (void**)&pOrigDev_CreateVertexBuffer))
            DEEP_SCAN_LOG("  -> Хук на IDirect3DDevice8::CreateVertexBuffer установлен.");
        if (HookVtableSlot(pDev, V_DEV_CREATEIB, &Detour_Dev_CreateIndexBuffer, (void**)&pOrigDev_CreateIndexBuffer))
            DEEP_SCAN_LOG("  -> Хук на IDirect3DDevice8::CreateIndexBuffer установлен.");
        g_pDevice = pDev;
    }
    else
    {
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. HRESULT=0x%08X", (unsigned)hr);
    }
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_Direct3DCreate8
// --------------------------------------------------------------------------
// НАШ ШПИОН. Перехватывает создание главного объекта DirectX.
/////////////////////////////////////////////////////////////////////////////
static IDirect3D8* WINAPI Detour_Direct3DCreate8(UINT SDKVersion)
{
    DEEP_SCAN_LOG("Перехвачен вызов Direct3DCreate8. SDK Version: %u", SDKVersion);
    // Вызываем оригинальную функцию, чтобы получить настоящий объект DirectX
    IDirect3D8* pD3D = pOriginal_Direct3DCreate8(SDKVersion);
    if (pD3D == NULL)
    {
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Не удалось создать объект IDirect3D8.%s", GetLastErrorString());
    }
    else
    {
        DEEP_SCAN_LOG("  -> РЕЗУЛЬТАТ: УСПЕХ. Объект IDirect3D8 создан по адресу: 0x%p", pD3D);
        // Фаза 2.3: подменяем слот CreateDevice, чтобы перехватить создание устройства.
        if (HookVtableSlot(pD3D, V_D3D8_CREATEDEVICE, &Detour_D3D8_CreateDevice, (void**)&pOrigD3D8_CreateDevice))
        {
            DEEP_SCAN_LOG("  -> Хук на IDirect3D8::CreateDevice установлен (vtable слот 15).");
        }
        else
        {
            DEEP_SCAN_LOG("  -> ПРЕДУПРЕЖДЕНИЕ: не удалось подменить CreateDevice в vtable.");
        }
        g_pD3D = pD3D;
    }
    // Возвращаем игре оригинальный объект, чтобы она ничего не заподозрила
    return pD3D;
}
/////////////////////////////////////////////////////////////////////////////
// InitGraphicsMonitor
// --------------------------------------------------------------------------
// Активирует "шпиона" за графикой.
/////////////////////////////////////////////////////////////////////////////
void InitGraphicsMonitor()
{
    DEEP_SCAN_LOG("Инициализация Графического Монитора...");
    // Сброс счётчиков сессии (Фаза 2.3).
    InterlockedExchange(&g_devicesCreated, 0);
    InterlockedExchange(&g_framesPresented, 0);
    InterlockedExchange(&g_deviceLostEvents, 0);
    InterlockedExchange(&g_deviceResets, 0);
    InterlockedExchange(&g_texturesCreated, 0);
    InterlockedExchange(&g_vbsCreated, 0);
    InterlockedExchange(&g_ibsCreated, 0);
    InterlockedExchange(&g_devLostLogged, 0);
    InterlockedExchange(&g_resLogged, 0);
    g_sessionStartTick = GetTickCount();
    // DirectX 8 не экспортирует свои функции так же просто, как kernel32.
    // Нам нужно сначала найти адрес функции внутри d3d8.dll.
    HMODULE hD3D8 = GetModuleHandleA("d3d8.dll");
    LPVOID pTarget = (LPVOID)GetProcAddress(hD3D8, "Direct3DCreate8");
    if (pTarget == NULL)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось найти адрес функции Direct3DCreate8 в d3d8.dll!");
        return;
    }
    if (MH_CreateHook(pTarget, &Detour_Direct3DCreate8, reinterpret_cast<LPVOID*>(&pOriginal_Direct3DCreate8)) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось создать хук для Direct3DCreate8!");
        return;
    }
    if (MH_EnableHook(pTarget) != MH_OK)
    {
        DEEP_SCAN_LOG("ОШИБКА: Не удалось включить хук для Direct3DCreate8!");
        return;
    }
    DEEP_SCAN_LOG("Графический Монитор активирован. Хук на Direct3DCreate8 установлен.");
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownGraphicsMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownGraphicsMonitor()
{
    DEEP_SCAN_LOG("Отключение Графического Монитора...");
    // Фаза 2.3: восстанавливаем vtable-слоты, если объекты ещё живы.
    // VirtualProtect на мёртвой памяти просто вернёт FALSE - это безопасно.
    if (g_pD3D != NULL && pOrigD3D8_CreateDevice != NULL)
    {
        void** vtbl = *((void***)g_pD3D);
        if (vtbl != NULL)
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
    if (g_pDevice != NULL)
    {
        void** vtbl = *((void***)g_pDevice);
        if (vtbl != NULL)
        {
            DWORD oldProt = 0;
            if (VirtualProtect(&vtbl[V_DEV_RESET], 6 * sizeof(void*), PAGE_READWRITE, &oldProt))
            {
                vtbl[V_DEV_RESET] = pOrigDev_Reset;
                vtbl[V_DEV_PRESENT] = pOrigDev_Present;
                vtbl[V_DEV_CREATETEXTURE] = pOrigDev_CreateTexture;
                vtbl[V_DEV_CREATEVB] = pOrigDev_CreateVertexBuffer;
                vtbl[V_DEV_CREATEIB] = pOrigDev_CreateIndexBuffer;
                DWORD unused = 0;
                VirtualProtect(&vtbl[V_DEV_RESET], 6 * sizeof(void*), oldProt, &unused);
            }
        }
    }
    HMODULE hD3D8 = GetModuleHandleA("d3d8.dll");
    LPVOID pTarget = (LPVOID)GetProcAddress(hD3D8, "Direct3DCreate8");
    if (pTarget)
    {
        MH_DisableHook(pTarget);
        MH_RemoveHook(pTarget);
    }
    // Итоговая сводка графической сессии (Фаза 2.3).
    DWORD seconds = (GetTickCount() - g_sessionStartTick) / 1000;
    DEEP_SCAN_LOG("ИТОГИ ГРАФИЧЕСКОЙ СЕССИИ:");
    DEEP_SCAN_LOG("  Устройств создано: %d", (int)g_devicesCreated);
    DEEP_SCAN_LOG("  Кадров показано (Present): %d за ~%u сек (средний FPS: %d)",
        (int)g_framesPresented, seconds, (seconds > 0) ? (int)(g_framesPresented / (LONG)seconds) : 0);
    DEEP_SCAN_LOG("  Потерь устройства: %d, сбросов (Reset): %d", (int)g_deviceLostEvents, (int)g_deviceResets);
    DEEP_SCAN_LOG("  Ресурсов создано: текстур=%d, VertexBuffer=%d, IndexBuffer=%d",
        (int)g_texturesCreated, (int)g_vbsCreated, (int)g_ibsCreated);
    DEEP_SCAN_LOG("Графический Монитор отключен.");
}
/////////////////////////////////////////////////////////////////////////////