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
// src/0AngelOriginalPatches/mw_input.cpp
// -------------------------------------------------------------------
// $Id: mw_input.cpp,v 1.1 2005-09-06 19:02:30 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <stdio.h>
#include <assert.h>
#include <dinput.h>
// "Нервный узел", который мы "протягиваем" из DialogEngineMaster.h для отключения русской локализации
extern bool g_EnableRussianLocalization;

int     outch;
int     eng_input = 1;
int     toggle_key_code = DIK_LALT; // <-- Создаём "память" для клавиши. Новая строка (значение по умолчанию - LAlT).
int     TBL_KEY[] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
	0x00, 0x00, 0xdd, 0x00, 0x3B, 0x00, 0x3F, 0xfd, 0x00, 0x00, 0x00, 0x00, 0xe1, 0x00, 0xfe, 0x2E, //Shift+4, Shift+7 Это пятый и седьмой элементы третьей строки таблицы.
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC6, 0xE6, 0xc1, 0x00, 0xde, 0x2C, 
	0x22, 0xd4, 0xc8, 0xd1, 0xc2, 0xd3, 0xc0, 0xcf, 0xd0, 0xd8, 0xce, 0xcb, 0xc4, 0xdc, 0xd2, 0xd9, //Shift+2  это самый первый элемент пятой строки таблицы.
	0xc7, 0xc9, 0xca, 0xdb, 0xc5, 0xc3, 0xcc, 0xd6, 0xd7, 0xcd, 0xdf, 0xf5, 0x00, 0xfa, 0x3A, 0x00, //Shift+6 Это пятнадцатый элемент шестой строки таблицы.
	0x00, 0xf4, 0xe8, 0xf1, 0xe2, 0xf3, 0xe0, 0xef, 0xf0, 0xf8, 0xee, 0xeb, 0xe4, 0xfc, 0xf2, 0xf9,
	0xe7, 0xe9, 0xea, 0xfb, 0xe5, 0xe3, 0xec, 0xf6, 0xf7, 0xed, 0xff, 0xd5, 0x00, 0xda, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static void PRIVATE EnterChar( int ch )
{
	if ( eng_input )
	{
		outch = ch;
		return;
	}
	if ( ch >= 0x100 )
		outch = ch;
	else
	{
		if ( TBL_KEY[ch] )
		{
			outch = TBL_KEY[ch];
		} else
			outch = ch;
	}
	return;
}
///////////////////////////////////////////////////
// ebx - string
///////////////////////////////////////////////////
void __declspec(naked) EnterCharSTUB()
{
	__asm {
		nop									// Освободить место для оригинального кода
		nop
		nop
		nop
		nop
		nop
		nop
		pushad
		push ebx
		call EnterChar
		add esp,4
		//test eax,eax
		popad
		//jz done
		mov ebx, outch
//done:
		ret
	}
}
///////////////////////////////////////////////////
// ebx - char
///////////////////////////////////////////////////
void __declspec(naked) EnterCharMultiStringSTUB()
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
		pushad
		push ebx
		call EnterChar
		add esp,4
		popad
		mov ebx, outch
		ret
	}
}
////////////////////////////////////////////
int     state = 0;
static void KeyboardInput( BYTE * data )
{
	 // Заменяем фиксированную клавишу на нашу переменную в памяти
	int     newstate = data[toggle_key_code] & 0x80;
	if ( ( state == 0 ) & ( newstate != 0 ) )
	{
		if ( eng_input )
		{
			game_popup_print( "Русский", 0, 1 );
			eng_input = 0;
		} else
		{
			game_popup_print( "English", 0, 1 );
			eng_input = 1;
		}
	}
	state = newstate;
}
///////////////////////////////////////////////////
// ebp - data
///////////////////////////////////////////////////
void __declspec(naked) GetKeyDataSTUB()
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
		nop
		pushad
		push ebp
		call KeyboardInput
		add esp,4
		popad
		//jz done
//done:
		ret
	}
};
////////////////////////////////////////////
void InitMWKeyboard()
{
	// НЕЙТРАЛИЗАЦИЯ ДРАЙВЕРА
    // Это наш "Главный Переключатель". Если русская локализация
    // "отключена" в angel.ini, мы немедленно выходим и НЕ устанавливаем
    // НИКАКИХ хуков клавиатуры.
    if (!g_EnableRussianLocalization)
        return; 

    // Читаем из Angel.ini, секция [Hotkeys], ключ "ToggleLayout". Если не найдено, используем 56 (левый Alt).
    toggle_key_code = GetPrivateProfileInt("Hotkeys","ToggleLayout", 56, ".\\Angel.ini");
	eng_input	=	GetPrivateProfileInt("General","EnglishInput",1,".\\Angel.ini");
// Фаза B (HealthEngine2 B.3): в режиме M (ванильный 1.2.0722) ставим только
// EnterChar и GetKeyData — адреса подтверждены IDA (docs/health-engine2/01-feature-map.md §7).
// EnterCharMultiString (EMS) в 1.2 аналога НЕ имеет (код вставки символа другой),
// поэтому пропускаем его с предупреждением.
if (mw_version == MW_MORROWIND)
{
	const BYTE enterCharSig[5]    = { 0x83, 0xC9, 0xFF, 0x33, 0xC0 };
	const BYTE getKeyDataSig[10]  = { 0x55, 0x68, 0x00, 0x01, 0x00, 0x00, 0x50, 0xFF, 0x51, 0x24 };
	if (hook_addr_EnterChar && VerifyBytes(hook_addr_EnterChar, enterCharSig, 5))
	{
		Intercept( INST_CALL, hook_addr_EnterChar, ( DWORD ) &EnterCharSTUB, 5);
	}
	else
	{
		WarningPrn(TEXT_RUEN("M: EnterChar-хук пропущен (адрес/сигнатура не совпали: 0x%08X).", "M: EnterChar hook skipped (address/signature mismatch: 0x%08X)."), hook_addr_EnterChar);
	}
	if (hook_addr_GetKeyData && VerifyBytes(hook_addr_GetKeyData, getKeyDataSig, 10))
	{
		Intercept( INST_CALL, hook_addr_GetKeyData, ( DWORD ) &GetKeyDataSTUB, 10);
	}
	else
	{
		WarningPrn(TEXT_RUEN("M: GetKeyData-хук пропущен (адрес/сигнатура не совпали: 0x%08X).", "M: GetKeyData hook skipped (address/signature mismatch: 0x%08X)."), hook_addr_GetKeyData);
	}
	WarningPrn(TEXT_RUEN("M: EnterCharMultiString-хук пропущен (в 1.2.0722 аналога сайта нет).", "M: EnterCharMultiString hook skipped (no counterpart in 1.2.0722)."));
	return;
}

	Intercept	( INST_CALL, hook_addr_EnterChar	, ( DWORD ) &EnterCharSTUB, 5);
	Intercept	( INST_CALL, hook_addr_EnterCharMultiString, ( DWORD ) &EnterCharMultiStringSTUB, 5);
	Intercept	( INST_CALL, hook_addr_GetKeyData, ( DWORD ) &GetKeyDataSTUB, 10);
}
////////////////////////////////////////////
