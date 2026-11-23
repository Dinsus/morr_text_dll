// src/3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.h"

// HealthEngine3 G.4 шаг 4 (слепа€ зона ЂMGE d3d8 обЄрткаї): MGE XE Ч это shim-обЄртка
// d3d8.dll, котора€ переводит Direct3D 8 в D3D9 (а на MFR поверх ещЄ DXVK в Vulkan).
// MGE сама пишет лог mgeXE.log с четырьм€ пулами пам€ти дальнего ландшафта.
// «десь мы: (1) определ€ем, что d3d8.dll = MGE (а не системна€ DX8), и что d3d9.dll
// подменена (DXVK); (2) читаем mgeXE.log и печатаем отпечаток пам€ти MGE.

static volatile bool g_mgeFootprintInitialized = false;

// ƒиректори€ игры (куда MGE пишет mgeXE.log) Ч из пути к exe.
static void GetGameDir(char* out, size_t outLen)
{
    char exePath[MAX_PATH];
    out[0] = 0;
    DWORD n = GetModuleFileNameA(NULL, exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    char* slash = strrchr(exePath, '\\');
    if (slash == NULL) return;
    slash[1] = 0;
    size_t len = strlen(exePath);
    if (len >= outLen) len = outLen - 1;
    memcpy(out, exePath, len);
    out[len] = 0;
}

// (1) ќпредел€ем d3d8.dll (MGE-обЄртка или системна€ DX8) и d3d9.dll (DXVK?).
static void DetectMgeModules(void)
{
    HMODULE h8 = GetModuleHandleA("d3d8.dll");
    if (h8 == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("[MGE] d3d8.dll не загружена Ч MGE XE отсутствует.", "[MGE] d3d8.dll not loaded Ч MGE XE is absent."));
    }
    else
    {
        char path[MAX_PATH];
        DWORD n = GetModuleFileNameA(h8, path, MAX_PATH);
        DWORD size = 0;
        if (n != 0)
        {
            HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
            if (f != INVALID_HANDLE_VALUE)
            {
                size = GetFileSize(f, NULL);
                CloseHandle(f);
            }
        }
        if (size > 0 && size < 512 * 1024)
            DEEP_SCAN_LOG(TEXT_RUEN("[MGE] d3d8.dll = обЄртка MGE XE (%lu байт): \"%s\"", "[MGE] d3d8.dll = MGE XE wrapper (%lu bytes): \"%s\""), (unsigned long)size, path);
        else
            DEEP_SCAN_LOG(TEXT_RUEN("[MGE] d3d8.dll = системна€ DirectX 8 (%lu байт): \"%s\"", "[MGE] d3d8.dll = system DirectX 8 (%lu bytes): \"%s\""), (unsigned long)size, path);
    }

    HMODULE h9 = GetModuleHandleA("d3d9.dll");
    if (h9 != NULL)
    {
        char path9[MAX_PATH];
        if (GetModuleFileNameA(h9, path9, MAX_PATH) != 0)
            DEEP_SCAN_LOG(TEXT_RUEN("[MGE] d3d9.dll = \"%s\" (если это DXVK Ч трансл€тор D3D9->Vulkan)", "[MGE] d3d9.dll = \"%s\" (if it is DXVK Ч a D3D9->Vulkan translator)"), path9);
    }
}

// (2) „итаем mgeXE.log и печатаем отпечаток 4 пулов пам€ти MGE.
static void ReadMgeLog(void)
{
    char path[MAX_PATH];
    GetGameDir(path, MAX_PATH);
    size_t dlen = strlen(path);
    if (dlen + 10 < MAX_PATH)
        memcpy(path + dlen, "mgeXE.log", 10); // + null

    HANDLE f = INVALID_HANDLE_VALUE;
    DWORD err = ERROR_SUCCESS;
    for (int attempt = 0; attempt < 5; ++attempt)
    {
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) break;
        err = GetLastError();
        Sleep(100);
    }
    if (f == INVALID_HANDLE_VALUE)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("[MGE] mgeXE.log не удалось открыть (%s), GetLastError=%lu Ч MGE не писала лог или файл зан€т.", "[MGE] failed to open mgeXE.log (%s), GetLastError=%lu Ч MGE did not write the log or the file is locked."), path, (unsigned long)err);
        return;
    }
    DWORD size = GetFileSize(f, NULL);
    if (size == 0 || size == INVALID_FILE_SIZE) { CloseHandle(f); return; }
    if (size > 64 * 1024) size = 64 * 1024;
    char* buf = (char*)malloc((size_t)size + 1);
    if (buf == NULL) { CloseHandle(f); return; }
    DWORD read = 0;
    ReadFile(f, buf, size, &read, NULL);
    buf[read] = 0;
    CloseHandle(f);

    long long totalMb = 0;
    int pools = 0;
    long long landscape = -1, geometry = -1, texture = -1, worldspaces = -1;

    char* line = buf;
    while (*line != 0)
    {
        char* nl = strchr(line, '\n');
        if (nl != NULL) *nl = 0;
        char* p = strstr(line, "memory use");
        if (p != NULL)
        {
            p += 10; // "memory use" = 10 символов, дальше ": N MB"
            while (*p == ':' || *p == ' ') p++;
            int mb = atoi(p);
            totalMb += mb;
            ++pools;
            if      (strstr(line, "landscape")      != NULL) landscape   = mb;
            else if (strstr(line, "static geometry") != NULL) geometry    = mb;
            else if (strstr(line, "texture")         != NULL) texture     = mb;
            else if (strstr(line, "worldspaces")     != NULL) worldspaces = mb;
        }
        if (nl == NULL) break;
        line = nl + 1;
    }
    free(buf);

    DEEP_SCAN_LOG(TEXT_RUEN("[MGE] ќ“ѕ≈„ј“ќ  MGE (mgeXE.log): пулов %d | ландшафт %lld ћЅ, геометри€ %lld ћЅ, текстуры %lld ћЅ, worldspaces %lld ћЅ | »“ќ√ќ ~%lld ћЅ", "[MGE] MGE FOOTPRINT (mgeXE.log): pools %d | landscape %lld MB, geometry %lld MB, textures %lld MB, worldspaces %lld MB | TOTAL ~%lld MB"),
        pools, landscape, geometry, texture, worldspaces, totalMb);
}

void InitMgeFootprintMonitor()
{
    if (g_mgeFootprintInitialized) return;
    g_mgeFootprintInitialized = true;
    DetectMgeModules();
}

void ShutdownMgeFootprintMonitor()
{
    if (!g_mgeFootprintInitialized) return;
    ReadMgeLog();
    g_mgeFootprintInitialized = false;
}
