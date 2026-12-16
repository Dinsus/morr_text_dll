// src/2HelperFunctions/CodeReplacer.cpp - Замена кода
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
#include <new>
/////////////////////////////////////////////////////////////////////////////
// ReplaceCode
// --------------------------------------------------------------------------
// Заменяет код на прыжок в указанное место (оригинальные байты не переносит).
/////////////////////////////////////////////////////////////////////////////
BOOL PRIVATE ReplaceCode(int instruction, DWORD lpSource, DWORD lpDest, int len)
{
    if (!lpDest || !lpSource)
        return FALSE;
    if (len < 5) {
        ANGEL_LOG(TEXT_RUEN("ReplaceCode: длина %d меньше 5 байт — патч в 0x%08X невозможен", "ReplaceCode: length %d is less than 5 bytes — patch at 0x%08X impossible"), len, lpSource);
        return FALSE;
    }

    BYTE* buffer = new (std::nothrow) BYTE[len];
    if (!buffer) {
        ANGEL_LOG(TEXT_RUEN("ReplaceCode: не хватило памяти под буфер патча 0x%08X", "ReplaceCode: not enough memory for patch buffer 0x%08X"), lpSource);
        return FALSE;
    }
    buffer[0] = (BYTE)instruction;
    *(DWORD*)(buffer + 1) = lpDest - (lpSource + 5);
    memset(buffer + 5, 0x90, len - 5);  // nops

    // Используем newmemcpy из SafeMemCopy.cpp
    extern VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len);
    VOID* result = newmemcpy(lpSource, (DWORD)buffer, len);

    delete[] buffer;

    if (!result) {
        ANGEL_LOG(TEXT_RUEN("ReplaceCode: не удалось записать патч в 0x%08X", "ReplaceCode: failed to write patch at 0x%08X"), lpSource);
        return FALSE;
    }
    return TRUE;
}
/////////////////////////////////////////////////////////////////////////////
