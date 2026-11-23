// src/2HelperFunctions/WordWriter.cpp - «апись WORD в пам€ть
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MemorySafeOps.h"
/////////////////////////////////////////////////////////////////////////////
// PutWord
// --------------------------------------------------------------------------
// Ѕезопасна€ запись WORD (16-битного значени€) в пам€ть
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE PutWord(DWORD lpDest, WORD ch) {
    if (!lpDest) return NULL;

    DWORD oldDestProt = 0;
    DWORD tmp = 0;

    if (!VirtualProtect((void*)lpDest, 2, PAGE_EXECUTE_READWRITE, &oldDestProt)) {
        ANGEL_LOG(TEXT_RUEN("PutWord: не удалось сн€ть защиту по адресу 0x%08X (%s)", "PutWord: failed to unprotect address 0x%08X (%s)"), lpDest, GetLastErrorString());
        return NULL;
    }

    *(WORD*)(lpDest) = ch;

    VirtualProtect((void*)lpDest, 2, oldDestProt, &tmp);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////
