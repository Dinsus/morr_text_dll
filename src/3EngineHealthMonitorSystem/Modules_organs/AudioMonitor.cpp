// src/3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.cpp
#define WIN32_LEAN_AND_MEAN
#include "stdafx.h"
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h> // Подключаем заголовочный файл DirectSound
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/AudioMonitor.h"
#include "MinHook.h"
// --- 1. Память для хранения оригинальной функции ---
// Morrowind использует DirectSound из DirectX 8, поэтому мы перехватываем его функцию создания.
typedef HRESULT(WINAPI* DIRECTSOUNDCREATE8_T)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);
DIRECTSOUNDCREATE8_T pOriginal_DirectSoundCreate8 = NULL;
/////////////////////////////////////////////////////////////////////////////
// Detour_DirectSoundCreate8
// --------------------------------------------------------------------------
// НАШ ШПИОН. Перехватывает создание главного объекта DirectSound.
/////////////////////////////////////////////////////////////////////////////
static HRESULT WINAPI Detour_DirectSoundCreate8(LPCGUID pcGuidDevice, LPDIRECTSOUND8* ppDS8, LPUNKNOWN pUnkOuter)
{
    DEEP_SCAN_LOG(
        "Перехвачен вызов DirectSoundCreate8.",
        "Intercepted call to DirectSoundCreate8."
    );
    // Вызываем оригинальную функцию, чтобы получить настоящий объект DirectSound
    HRESULT hr = pOriginal_DirectSoundCreate8(pcGuidDevice, ppDS8, pUnkOuter);
    if (FAILED(hr))
    {
        DEEP_SCAN_LOG(
            "  -> РЕЗУЛЬТАТ: НЕУДАЧА. Не удалось создать объект IDirectSound8. Код ошибки: 0x%X",
            "  -> RESULT: FAILED. Failed to create IDirectSound8 object. Error code: 0x%X",
            hr
        );
    }
    else
    {
        DEEP_SCAN_LOG(
            "  -> РЕЗУЛЬТАТ: УСПЕХ. Объект IDirectSound8 создан.",
            "  -> RESULT: SUCCESS. IDirectSound8 object created."
        );
        DEEP_SCAN_LOG(
            "  -> Мы успешно внедрились в аудиосистему!",
            "  -> Successfully injected into audio system!"
        );
        // В будущем, именно здесь мы будем "цепляться" к этому объекту,
        // чтобы перехватывать его дочерние функции, такие как создание буферов и воспроизведение звука.
    }
    // Возвращаем игре оригинальный результат
    return hr;
}
/////////////////////////////////////////////////////////////////////////////
// InitAudioMonitor
// --------------------------------------------------------------------------
// Активирует "шпиона" за аудио.
/////////////////////////////////////////////////////////////////////////////
void InitAudioMonitor()
{
    DEEP_SCAN_LOG(
        "Инициализация Аудио Монитора...",
        "Initializing Audio Monitor..."
    );
    // Нам нужно найти адрес функции внутри dsound.dll.
    LPVOID pTarget = (LPVOID)GetProcAddress(GetModuleHandleA("dsound.dll"), "DirectSoundCreate8");
    if (pTarget == NULL)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось найти адрес функции DirectSoundCreate8 в dsound.dll! Модуль не будет загружен.",
            "ERROR: Failed to find DirectSoundCreate8 function address in dsound.dll! Module will not be loaded."
        );
        return;
    }
    if (MH_CreateHook(pTarget, &Detour_DirectSoundCreate8, reinterpret_cast<LPVOID*>(&pOriginal_DirectSoundCreate8)) != MH_OK)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось создать хук для DirectSoundCreate8!",
            "ERROR: Failed to create hook for DirectSoundCreate8!"
        );
        return;
    }
    if (MH_EnableHook(pTarget) != MH_OK)
    {
        DEEP_SCAN_LOG(
            "ОШИБКА: Не удалось включить хук для DirectSoundCreate8!",
            "ERROR: Failed to enable hook for DirectSoundCreate8!"
        );
        return;
    }
    DEEP_SCAN_LOG(
        "Аудио Монитор активирован. Хук на DirectSoundCreate8 установлен.",
        "Audio Monitor activated. Hook on DirectSoundCreate8 established."
    );
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownAudioMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownAudioMonitor()
{
    DEEP_SCAN_LOG(
        "Отключение Аудио Монитора...",
        "Shutting down Audio Monitor..."
    );
    LPVOID pTarget = (LPVOID)GetProcAddress(GetModuleHandleA("dsound.dll"), "DirectSoundCreate8");
    if (pTarget)
    {
        MH_DisableHook(pTarget);
        MH_RemoveHook(pTarget);
    }
    DEEP_SCAN_LOG(
        "Аудио Монитор отключен.",
        "Audio Monitor shut down."
    );
}
/////////////////////////////////////////////////////////////////////////////