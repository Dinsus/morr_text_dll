// src/2HelperFunctions/DWordWriter.cpp - «апись DWORD в пам€ть
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
/////////////////////////////////////////////////////////////////////////////
// PutDWord
// --------------------------------------------------------------------------
// Ѕезопасна€ запись DWORD (32-битного значени€) в пам€ть
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE PutDWord(DWORD lpDest, DWORD ch) {
    if (!lpDest) return NULL;

    DWORD oldDestProt = 0;
    DWORD tmp = 0;

    if (!VirtualProtect((void*)lpDest, 4, PAGE_EXECUTE_READWRITE, &oldDestProt)) {
        ANGEL_LOG(TEXT_RUEN("PutDWord: не удалось сн€ть защиту по адресу 0x%08X (%s)", "PutDWord: failed to unprotect address 0x%08X (%s)"), lpDest, GetLastErrorString());
        return NULL;
    }

    *(DWORD*)(lpDest) = ch;

    VirtualProtect((void*)lpDest, 4, oldDestProt, &tmp);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////
