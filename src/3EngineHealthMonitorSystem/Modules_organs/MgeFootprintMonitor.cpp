// src/3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MgeFootprintMonitor.h"

// HealthEngine3 G.4 шаг 4 (слепая зона «MGE d3d8 обёртка»): MGE XE — это shim-обёртка
// d3d8.dll, которая переводит Direct3D 8 в D3D9 (а на MFR поверх ещё DXVK в Vulkan).
// MGE сама пишет лог mgeXE.log с четырьмя пулами памяти дальнего ландшафта.
// Здесь мы: (1) определяем, что d3d8.dll = MGE (а не системная DX8), и что d3d9.dll
// подменена (DXVK); (2) читаем mgeXE.log и печатаем отпечаток памяти MGE.

static volatile bool g_mgeFootprintInitialized = false;

// Директория игры (куда MGE пишет mgeXE.log) — из пути к exe.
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

// (1) Определяем d3d8.dll (MGE-обёртка или системная DX8) и d3d9.dll (DXVK?).
static void DetectMgeModules(void)
{
    HMODULE h8 = GetModuleHandleA("d3d8.dll");
    if (h8 == NULL)
    {
        DEEP_SCAN_LOG("[MGE] d3d8.dll не загружена — MGE XE отсутствует.");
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
            DEEP_SCAN_LOG("[MGE] d3d8.dll = обёртка MGE XE (%lu байт): \"%s\"", (unsigned long)size, path);
        else
            DEEP_SCAN_LOG("[MGE] d3d8.dll = системная DirectX 8 (%lu байт): \"%s\"", (unsigned long)size, path);
    }

    HMODULE h9 = GetModuleHandleA("d3d9.dll");
    if (h9 != NULL)
    {
        char path9[MAX_PATH];
        if (GetModuleFileNameA(h9, path9, MAX_PATH) != 0)
            DEEP_SCAN_LOG("[MGE] d3d9.dll = \"%s\" (если это DXVK — транслятор D3D9->Vulkan)", path9);
    }
}

// (2) Читаем mgeXE.log и печатаем отпечаток 4 пулов памяти MGE.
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
        DEEP_SCAN_LOG("[MGE] mgeXE.log не удалось открыть (%s), GetLastError=%lu — MGE не писала лог или файл занят.", path, (unsigned long)err);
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

    DEEP_SCAN_LOG("[MGE] ОТПЕЧАТОК MGE (mgeXE.log): пулов %d | ландшафт %lld МБ, геометрия %lld МБ, текстуры %lld МБ, worldspaces %lld МБ | ИТОГО ~%lld МБ",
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
