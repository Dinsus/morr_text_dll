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
//////////////////////////////////////////////////////////////////////
// src/0AngelOriginalPatches/armor_fix.cpp
// -------------------------------------------------------------------
// $Id: armor_fix.cpp,v 1.1 2005-09-15 17:20:13 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"

BOOL inmenu = TRUE;
static void EnterMenu()
{
    inmenu = TRUE;
}

static void LeaveMenu()
{
    inmenu = FALSE;
}
///////////////////////////////////////////////////
void __declspec(naked) EnterMenu_STUB()
{
	__asm {
		nop									// Освободить место для оригинального кода
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		pushad
		call EnterMenu
		call [addr_update_ac]
                popad
		ret
	}
};
///////////////////////////////////////////////////
void __declspec(naked) LeaveMenu_STUB()
{
	__asm {
		nop									// Освободить место для оригинального кода
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		nop
		pushad
		call LeaveMenu
                popad
		ret
	}
};
///////////////////////////////////////////////////
/*void ApplyACHook(float dmg, float ar)
{

}
void __declspec(naked) ApplyAC_STUB()
{
/	__asm {
/		nop									// Освободить место для оригинального кода
/		nop
/		nop
/		nop
/		nop
/		nop
/		nop
/		nop
/		nop
/		nop
//		pushad
//                popad
/		ret
/	}
}*/
//////////////////////////////////////////////////////////////////////
// ItemInfo_Init()
// -------------------------------------------------------------------
// Инициализация патча брони.
//////////////////////////////////////////////////////////////////////
void InitArmorFix()
{
        int fix_unarmored = GetPrivateProfileInt("Rules","fix_unarmored_bug",0,".\\Angel.ini");
	if(  fix_unarmored != 0 )
	{
/*			if( fix_unarmored == 2)
/			{
/			ReplaceCode(INST_CALL, unarmored_fix_addr , (DWORD)&ApplyAC_STUB , 6); 
/			}
/			else*/
		FillBytes(unarmored_fix_addr,0x90,6);
	}
        Intercept(INST_CALL, hook_addr_enter_menu , (DWORD)&EnterMenu_STUB , 6); 
        Intercept(INST_CALL, hook_addr_leave_menu , (DWORD)&LeaveMenu_STUB , 6); 
}
///////////////////////////////////////////////////