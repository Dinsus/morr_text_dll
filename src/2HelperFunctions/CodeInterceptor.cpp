// src/2HelperFunctions/CodeInterceptor.cpp - Перехват кода
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// Intercept
// --------------------------------------------------------------------------
// Перехватывает код и перенаправляет его в другое место
/////////////////////////////////////////////////////////////////////////////
BOOL PRIVATE Intercept(int instruction, DWORD lpSource, DWORD lpDest, int len)
{
    if (!lpDest || !lpSource)
        return FALSE;
    BYTE* buffer = new BYTE[len];
    buffer[0] = instruction;
    *(DWORD*)(buffer + 1) = lpDest - (lpSource + 5);
    memset(buffer + 5, 0x90, len - 5);  // nops
    
    // Используем newmemcpy из SafeMemCopy.cpp
    extern VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len);
    newmemcpy(lpDest, lpSource, len);  // Копируем оригинальный код в новое место
    newmemcpy(lpSource, (DWORD)buffer, len);  // Заменяем оригинал на прыжок
    
    delete[] buffer;
    return TRUE;
}
/////////////////////////////////////////////////////////////////////////////