/*
 * Copyright (C) 2004-2005 Angel Death
 *
 * Эта программа является свободным программным обеспечением; вы можете распространять ее и/или
 * изменять на условиях Стандартной общественной лицензии GNU, опубликованной Фондом
 * свободного программного обеспечения; либо версии 2 лицензии, либо (по вашему выбору)
 * любой более поздней версии.
 *
 * Эта программа распространяется в надежде, что она будет полезной,
 * но БЕЗ КАКИХ-ЛИБО ГАРАНТИЙ; даже без подразумеваемой гарантии
 * ТОВАРНОЙ ПРИГОДНОСТИ или ПРИГОДНОСТИ ДЛЯ ОПРЕДЕЛЕННЫХ ЦЕЛЕЙ.
 *
 * Более подробную информацию о Стандартной общественной лицензии GNU смотрите
 * во включенном файле (LICENSE.txt).
 *
 * Вы должны были получить копию Стандартной общественной лицензии GNU
 * вместе с этой программой; если нет, напишите в Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
//////////////////////////////////////////////////////////////////////
// src/0AngelOriginalPatches/levelup_fix.cpp
// -------------------------------------------------------------------
// $Id: levelup_fix.cpp,v 1.0 2025-10-04 17:20:13 Ksteel 
//////////////////////////////////////////////////////////////////////
void FixLevelUpMessages(void)
{
    // Проверка включен ли фикс в настройках
    char iniPath[MAX_PATH];
    GetModuleFileNameA(NULL, iniPath, MAX_PATH);
    strcpy(strrchr(iniPath, '\\') + 1, "Angel.ini");
    
    int enableFix = GetPrivateProfileIntA("Rules", "FixLevelUpMessages", 1, iniPath);
    if (enableFix == 0) return;

    // ВРЕМЕННО: применяем Bloodmoon патч для ВСЕХ версий
    // (рискуем сломать интерфейс в не-Bloodmoon версиях)
    FillBytes(0x5d9281, 0xb8, 1);
    FillBytes(0x5d9282, 0x38, 1);
    FillBytes(0x5d9283, 0x0e, 1);
    FillBytes(0x5d9284, 0x7a, 1);
    FillBytes(0x5d9285, 0x00, 1);
    FillBytes(0x5d9286, 0x90, 1);
    FillBytes(0x5d9287, 0x90, 1);
    FillBytes(0x5d9288, 0x90, 1);
    FillBytes(0x5d9289, 0x90, 1);
    FillBytes(0x5d928a, 0x90, 1);
    
    FillBytes(0x5d929d, 0xb8, 1);
    FillBytes(0x5d929e, 0x7c, 1);
    FillBytes(0x5d929f, 0x35, 1);
    FillBytes(0x5d92a0, 0x79, 1);
    FillBytes(0x5d92a1, 0x00, 1);
    FillBytes(0x5d92a2, 0x90, 1);
    FillBytes(0x5d92a3, 0x90, 1);
    FillBytes(0x5d92a4, 0x90, 1);
    FillBytes(0x5d92a5, 0x90, 1);
    FillBytes(0x5d92a6, 0x90, 1);
}
//////////////////////////////////////////////////////////////////////