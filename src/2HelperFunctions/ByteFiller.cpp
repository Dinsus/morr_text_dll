// src/2HelperFunctions/ByteFiller.cpp - «аполнение пам€ти байтами
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MemorySafeOps.h"
/////////////////////////////////////////////////////////////////////////////
// FillBytes
// --------------------------------------------------------------------------
// Ѕезопасное заполнение пам€ти указанным байтом.
// ¬озвращает NULL, если сн€ть защиту не удалось.
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE FillBytes(DWORD lpDest, BYTE ch, int len) {
    if (!lpDest || len <= 0) return NULL;

    DWORD oldDestProt = 0;
    DWORD tmp = 0;

    if (!VirtualProtect((void*)lpDest, len, PAGE_EXECUTE_READWRITE, &oldDestProt)) {
        ANGEL_LOG(TEXT_RUEN("FillBytes: не удалось сн€ть защиту по адресу 0x%08X (%s)", "FillBytes: failed to unprotect address 0x%08X (%s)"), lpDest, GetLastErrorString());
        return NULL;
    }

    memset((void*)lpDest, ch, (size_t)len);

    VirtualProtect((void*)lpDest, len, oldDestProt, &tmp);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////
