// include/Version.h
#pragma once
///////////////////////////////////////////////////////
// Глобальный плагин TEXT.DLL - 3.02 в финальном тестировании!
// MAKELONG(low, high) где low = 2, high = 3 | версия 3.02
// MAKELONG(low, high) склеит DWORD из пары WORD,
// high = 3 старшая часть версии (3.xx), low = 2 младшая часть версии (xx.02),
// логика: MAKELONG(minor, major) для minor = 2, major = 3 версии 3.02
///////////////////////////////////////////////////////
const DWORD TEXT_DLL_VERSION = MAKELONG(0x0203, 03);  // 3.02.3 (major 3, minor 2, patch 3)
///////////////////////////////////////////////////////
