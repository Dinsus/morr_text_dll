// src/2HelperFunctions/SafeMemCopy.cpp - Ѕезопасное копирование пам€ти
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MemorySafeOps.h"  
/////////////////////////////////////////////////////////////////////////////
// newmemcpy
// --------------------------------------------------------------------------
// Ѕезопасное копирование пам€ти с управлением защитой
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len) {
    DWORD oldSourceProt, oldDestProt = 0;
    if (!lpDest || !lpSource) return NULL;
    VirtualProtect((void*)lpSource, len, PAGE_EXECUTE_READWRITE, &oldSourceProt);
    VirtualProtect((void*)lpDest, len, PAGE_EXECUTE_READWRITE, &oldDestProt);
    memcpy((void*)lpDest, (void*)lpSource, len);
    VirtualProtect((void*)lpDest, len, oldDestProt, &oldDestProt);
    VirtualProtect((void*)lpSource, len, oldSourceProt, &oldSourceProt);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////