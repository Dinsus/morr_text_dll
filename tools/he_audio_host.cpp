// tools/he_audio_host.cpp - Фаза 2.4: стендовый тест AudioMonitor без Morrowind.
// LoadLibrary(text.dll) [в DllMain при [Test] ScannerRun=1 стартует сканер] ->
// создаём DirectSound и буфер, играем, останавливаем -> FreeLibrary.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdio.h>

#pragma comment(lib, "dsound.lib")

typedef HRESULT(WINAPI* DIRECTSOUNDCREATE8_T)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2)
    {
        wprintf(L"usage: he_audio_host.exe <text.dll path>\n");
        return 1;
    }
    // Сначала грузим dsound.dll, чтобы к моменту DllMain(text.dll) модуль
    // уже был в процессе и InitAudioMonitor нашёл DirectSoundCreate8.
    HMODULE hDS = LoadLibraryA("dsound.dll");
    wprintf(L"dsound.dll preloaded: %p\n", hDS);

    HMODULE hDll = LoadLibraryW(argv[1]);
    if (hDll == NULL)
    {
        wprintf(L"FAIL LoadLibrary: %u\n", GetLastError());
        return 6;
    }
    wprintf(L"OK: DLL loaded.\n");
    if (hDS != NULL)
    {
        DIRECTSOUNDCREATE8_T pCreate = (DIRECTSOUNDCREATE8_T)GetProcAddress(hDS, "DirectSoundCreate8");
        if (pCreate != NULL)
        {
            IDirectSound8* pDS = NULL;
            HRESULT hr = pCreate(NULL, &pDS, NULL);
            wprintf(L"DirectSoundCreate8 -> 0x%08X, pDS=%p\n", (unsigned)hr, pDS);
            if (SUCCEEDED(hr) && pDS != NULL)
            {
                hr = pDS->SetCooperativeLevel(GetDesktopWindow(), DSSCL_NORMAL);
                wprintf(L"SetCooperativeLevel -> 0x%08X\n", (unsigned)hr);

                WAVEFORMATEX wf = { 0 };
                wf.wFormatTag = WAVE_FORMAT_PCM;
                wf.nChannels = 2;
                wf.nSamplesPerSec = 44100;
                wf.wBitsPerSample = 16;
                wf.nBlockAlign = wf.nChannels * wf.wBitsPerSample / 8;
                wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

                DSBUFFERDESC desc = { 0 };
                desc.dwSize = sizeof(desc);
                desc.dwFlags = DSBCAPS_CTRLVOLUME;
                desc.dwBufferBytes = wf.nAvgBytesPerSec * 2; // 2 секунды
                desc.lpwfxFormat = &wf;

                IDirectSoundBuffer* pBuf = NULL;
                hr = pDS->CreateSoundBuffer(&desc, &pBuf, NULL);
                wprintf(L"CreateSoundBuffer -> 0x%08X, pBuf=%p\n", (unsigned)hr, pBuf);
                if (SUCCEEDED(hr) && pBuf != NULL)
                {
                    pBuf->Play(0, 0, 0);
                    Sleep(700);
                    pBuf->Stop();
                    pBuf->Release();
                }
                pDS->Release();
            }
        }
        else
        {
            wprintf(L"FAIL: DirectSoundCreate8 not found in dsound.dll\n");
        }
    }
    else
    {
        wprintf(L"FAIL: dsound.dll not loaded\n");
    }

    Sleep(500);
    FreeLibrary(hDll);
    wprintf(L"OK: DLL unloaded cleanly.\n");
    return 0;
}