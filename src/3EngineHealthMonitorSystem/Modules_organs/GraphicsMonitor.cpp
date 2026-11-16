// src/3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/GraphicsMonitor.h"
#include "MinHook.h"
#include <d3d8.h> // Подключаем заголовочный файл DirectX 8
#include "Headers_2HelperFunctions/ErrorUtils.h"
// --- 1. Память для хранения оригинальной функции ---
// Morrowind использует DirectX 8, поэтому мы перехватываем его функцию создания.
typedef IDirect3D8* (WINAPI* DIRECT3DCREATE8_T)(UINT);
DIRECT3DCREATE8_T pOriginal_Direct3DCreate8 = NULL;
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
        DEEP_SCAN_LOG("  -> Мы успешно внедрились в графический конвейер!");
        // В будущем, именно здесь мы будем "цепляться" к этому объекту pD3D,
        // чтобы перехватывать его дочерние функции, такие как CreateDevice.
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
    HMODULE hD3D8 = GetModuleHandleA("d3d8.dll");
    LPVOID pTarget = (LPVOID)GetProcAddress(hD3D8, "Direct3DCreate8");
    if (pTarget)
    {
        MH_DisableHook(pTarget);
        MH_RemoveHook(pTarget);
    }
    DEEP_SCAN_LOG("Графический Монитор отключен.");
}
/////////////////////////////////////////////////////////////////////////////