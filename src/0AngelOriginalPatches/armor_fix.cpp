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
    if( fix_unarmored != 0 )
    {
        // Оригинальный код на этом месте: 0F 84 6B 02 00 00 (jz ...).
        // Morrowind Code Patch штатно правит тот же участок (например, EB 04 CC...).
        // Если байты не совпали — патч уже применён кем-то другим, не трогаем.
        static const BYTE ORIGINAL_UNARMORED[] = { 0x0F, 0x84, 0x6B, 0x02, 0x00, 0x00 };
        BYTE actual[6];
        memset( actual, 0, sizeof( actual ) );
        ReadProcessBytes( unarmored_fix_addr, actual, sizeof( actual ) );

        if( VerifyBytes( unarmored_fix_addr, ORIGINAL_UNARMORED, sizeof( ORIGINAL_UNARMORED ) ) )
        {
            if( !FillBytes( unarmored_fix_addr, 0x90, 6 ) )
                ANGEL_LOG( TEXT_RUEN( "ARMOR: не удалось отключить баг бездоспешного боя (FillBytes).", "ARMOR: failed to disable the unarmored combat bug (FillBytes)." ) );
            else
                ANGEL_LOG( TEXT_RUEN( "ARMOR: баг бездоспешного боя отключён (NOP по 0x%08X).", "ARMOR: unarmored combat bug disabled (NOP at 0x%08X)." ), unarmored_fix_addr );
        }
        else if( actual[0] == 0xEB || actual[0] == 0x90 || actual[0] == 0xCC )
        {
            ANGEL_LOG( TEXT_RUEN( "ARMOR: патч бездоспешного боя уже применён (байты %02X %02X ... по 0x%08X), пропускаю.", "ARMOR: unarmored combat patch already applied (bytes %02X %02X ... at 0x%08X), skipping." ),
                       actual[0], actual[1], unarmored_fix_addr );
        }
        else
        {
            ANGEL_LOG( TEXT_RUEN( "ARMOR: неизвестные байты по 0x%08X (%02X %02X %02X %02X %02X %02X), патч пропущен.", "ARMOR: unknown bytes at 0x%08X (%02X %02X %02X %02X %02X %02X), patch skipped." ),
                       unarmored_fix_addr, actual[0], actual[1], actual[2], actual[3], actual[4], actual[5] );
            QueueUserMessage( TEXT_RUEN( "Патч бездоспешного боя (fix_unarmored_bug) пропущен: код Morrowind.exe не совпал с ожидаемым.\nВозможен конфликт с другим патчем.", "Unarmored combat patch (fix_unarmored_bug) skipped: Morrowind.exe code did not match the expected bytes.\nPossible conflict with another patch." ) );
        }
    }
    Intercept(INST_CALL, hook_addr_enter_menu , (DWORD)&EnterMenu_STUB , 6);
    Intercept(INST_CALL, hook_addr_leave_menu , (DWORD)&LeaveMenu_STUB , 6);
}
///////////////////////////////////////////////////