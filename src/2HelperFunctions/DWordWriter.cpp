// src/2HelperFunctions/DWordWriter.cpp - Запись DWORD в память
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// PutDWord
// --------------------------------------------------------------------------
// Безопасная запись DWORD (32-битного значения) в память
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE PutDWord(DWORD lpDest, DWORD ch) {
    DWORD oldDestProt = 0;
    if (!lpDest) return NULL;
    VirtualProtect((void*)lpDest, 4, PAGE_EXECUTE_READWRITE, &oldDestProt);
    *(DWORD*)(lpDest) = ch;
    VirtualProtect((void*)lpDest, 4, oldDestProt, &oldDestProt);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////