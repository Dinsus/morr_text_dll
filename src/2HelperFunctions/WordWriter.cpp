// src/2HelperFunctions/WordWriter.cpp - Запись WORD в память
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MemorySafeOps.h"
/////////////////////////////////////////////////////////////////////////////
// PutWord
// --------------------------------------------------------------------------
// Безопасная запись WORD (16-битного значения) в память
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE PutWord(DWORD lpDest, WORD ch) {
    DWORD oldDestProt = 0;
    if (!lpDest) return NULL;
    VirtualProtect((void*)lpDest, 4, PAGE_EXECUTE_READWRITE, &oldDestProt);
    *(WORD*)(lpDest) = ch;
    VirtualProtect((void*)lpDest, 4, oldDestProt, &oldDestProt);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////