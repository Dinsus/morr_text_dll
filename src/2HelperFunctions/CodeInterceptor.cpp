// src/2HelperFunctions/CodeInterceptor.cpp - Перехват кода
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
#include <new>
/////////////////////////////////////////////////////////////////////////////
// Intercept
// --------------------------------------------------------------------------
// Ставит inline-хук:
//   1) байты сайта (len штук) копируются в начало стаба;
//   2) на сайте остаётся call на стаб;
//   3) стаб выполняет скопированные инструкции, затем свои и ret.
// Проверяем длину (минимум 5 байт под call) и результат записи.
/////////////////////////////////////////////////////////////////////////////
BOOL PRIVATE Intercept(int instruction, DWORD lpSource, DWORD lpDest, int len)
{
    if (!lpDest || !lpSource)
        return FALSE;
    if (len < 5) {
        ANGEL_LOG(TEXT_RUEN("Intercept: длина %d меньше 5 байт — хук в 0x%08X невозможен", "Intercept: length %d is less than 5 bytes — hook at 0x%08X impossible"), len, lpSource);
        return FALSE;
    }

    BYTE* buffer = new (std::nothrow) BYTE[len];
    if (!buffer) {
        ANGEL_LOG(TEXT_RUEN("Intercept: не хватило памяти под буфер хука 0x%08X", "Intercept: not enough memory for hook buffer 0x%08X"), lpSource);
        return FALSE;
    }
    buffer[0] = (BYTE)instruction;
    *(DWORD*)(buffer + 1) = lpDest - (lpSource + 5);
    memset(buffer + 5, 0x90, len - 5);  // nops

    // Используем newmemcpy из SafeMemCopy.cpp
    extern VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len);

    VOID* copied = newmemcpy(lpDest, lpSource, len);   // оригинальный код -> стаб
    VOID* hooked = copied ? newmemcpy(lpSource, (DWORD)buffer, len) : NULL;

    delete[] buffer;

    if (!hooked) {
        ANGEL_LOG(TEXT_RUEN("Intercept: не удалось установить хук в 0x%08X", "Intercept: failed to install hook at 0x%08X"), lpSource);
        return FALSE;
    }
    return TRUE;
}
/////////////////////////////////////////////////////////////////////////////
