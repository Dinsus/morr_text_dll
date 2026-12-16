// include/Version.h
#pragma once
///////////////////////////////////////////////////////
// Глобальная версия Text.dll.
// Кодировка: HIWORD = major, HIBYTE(LOWORD) = minor, LOBYTE(LOWORD) = patch.
// MAKELONG(low, high) = low | (high << 16): low = 0x0203 (minor 2, patch 3),
// high = 0x03 (major 3). Итог: 3.02.3.
///////////////////////////////////////////////////////
const DWORD TEXT_DLL_VERSION = MAKELONG(0x0203, 03);  // 3.02.3 (major 3, minor 2, patch 3)
///////////////////////////////////////////////////////