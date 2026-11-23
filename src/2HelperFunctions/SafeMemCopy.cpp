// src/2HelperFunctions/SafeMemCopy.cpp - Ѕезопасное копирование пам€ти
#include "stdafx.h"
#include <windows.h>
#include "Headers_2HelperFunctions/MemorySafeOps.h"
/////////////////////////////////////////////////////////////////////////////
// newmemcpy
// --------------------------------------------------------------------------
// Ѕезопасное копирование пам€ти с управлением защитой.
// ¬озвращает NULL, если сн€ть защиту не удалось (раньше результат
// VirtualProtect не провер€лс€ и пам€ть портилась молча).
/////////////////////////////////////////////////////////////////////////////
VOID* PRIVATE newmemcpy(DWORD lpDest, DWORD lpSource, int len) {
    if (!lpDest || !lpSource || len <= 0) return NULL;

    DWORD oldSourceProt = 0;
    DWORD oldDestProt = 0;
    DWORD tmp = 0;

    if (!VirtualProtect((void*)lpSource, len, PAGE_EXECUTE_READWRITE, &oldSourceProt)) {
        ANGEL_LOG(TEXT_RUEN("newmemcpy: не удалось сн€ть защиту источника 0x%08X (%s)", "newmemcpy: failed to unprotect source 0x%08X (%s)"), lpSource, GetLastErrorString());
        return NULL;
    }
    if (!VirtualProtect((void*)lpDest, len, PAGE_EXECUTE_READWRITE, &oldDestProt)) {
        VirtualProtect((void*)lpSource, len, oldSourceProt, &tmp);
        ANGEL_LOG(TEXT_RUEN("newmemcpy: не удалось сн€ть защиту приЄмника 0x%08X (%s)", "newmemcpy: failed to unprotect destination 0x%08X (%s)"), lpDest, GetLastErrorString());
        return NULL;
    }

    memcpy((void*)lpDest, (void*)lpSource, (size_t)len);

    VirtualProtect((void*)lpDest, len, oldDestProt, &tmp);
    VirtualProtect((void*)lpSource, len, oldSourceProt, &tmp);
    return (void*)lpDest;
}
/////////////////////////////////////////////////////////////////////////////
