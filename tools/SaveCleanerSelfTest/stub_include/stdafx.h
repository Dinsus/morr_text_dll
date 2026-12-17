// stub stdafx.h для savecleaner_selftest.
// НЕ подключает include\stdafx.h ядра text.dll (тесту не нужны диалоги/сканер).
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#define EXPORT __declspec(dllexport) __cdecl
#define PRIVATE __cdecl
#include "AngelLocalization.h"  // TEXT_RUEN + extern bool g_EnableRussianLocalization (include-каталог Headers_2HelperFunctions)
