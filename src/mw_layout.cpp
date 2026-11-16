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
// src/mw_layout.cpp
//--------------------------------------------------------------------
// $Id: mw_layout.cpp,v 1.3 2005-11-15 03:32:24 AngelD Exp $
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include <windows.h>
mw_version_t mw_version = MW_UNKNOWN;
DWORD exe_crc = 0;
DWORD* gamedatap;
DWORD con_hook_error_exit;
DWORD con_hook_normal_exit;
DWORD hook_addr_console;

void (*game_con_printf) (DWORD,char*,...);
void (*game_popup_print) (char*,DWORD ,DWORD );

//Движок диалогов
DWORD hook_addr_dictstr;
DWORD hook_addr_travel_printf;
DWORD hook_addr_alphavit_prn1;
DWORD hook_addr_alphavit_prn2;
DWORD hook_addr_alphavit_cmp;
DWORD hook_addr_checktopic;
DWORD hook_addr_mark_topic;
DWORD addr_char_convert_tbl1;
DWORD addr_char_convert_tbl2;
DWORD addr_page_break_str;

//конвертация журнала: только Tribunal и Bloodmoon
DWORD hook_addr_QuestsParse; 
DWORD addr_journal_parse;

//клавиатура
DWORD hook_addr_EnterChar;
DWORD hook_addr_EnterCharMultiString;
DWORD hook_addr_GetKeyData;

//информация о предметах
DWORD hook_addr_item_info;
DWORD addr_item_info_normal_exit;
DWORD addr_item_info_my_exit;
DWORD unarmored_fix_addr;
DWORD hook_addr_enter_menu;
DWORD hook_addr_leave_menu;
DWORD hook_addr_gameframe;
DWORD addr_update_ac;

static void setup_mw_layout()
{
}

static void setup_tribunal_layout()
{
    gamedatap = (DWORD*)0x7BE11C;
        con_hook_error_exit = 0x4FA09E;
        con_hook_normal_exit = 0x4F9F86;
        hook_addr_console = 0x4F9F80;

        game_con_printf     =   (void (__cdecl *)(DWORD,char *,...))0x40F990;
        game_popup_print    =   (void (__cdecl *)(char *,DWORD ,DWORD ))0x5F30E0;

        //Движок диалогов
        hook_addr_dictstr			= 0x5768fe;
        hook_addr_travel_printf		= 0x613476;
        hook_addr_alphavit_prn1		= 0x5D1B3C;
        hook_addr_alphavit_prn2		= 0x5D1C8E;
        hook_addr_alphavit_cmp		= 0x5D18A8;
        hook_addr_checktopic		= 0x40b8d2;
        hook_addr_mark_topic		= 0x4afc85;
        addr_char_convert_tbl1		= 0x76eafc;
        addr_char_convert_tbl2		= 0x78bb88;
        addr_page_break_str		    = 0x76fc48;

        //конвертация журнала: только Tribunal и Bloodmoon
        hook_addr_QuestsParse		= 0x431d91; 
        addr_journal_parse			= 0x4b0910;

        //клавиатура
        hook_addr_EnterChar			    = 0x645119;
        hook_addr_EnterCharMultiString  = 0x63eb72;
        hook_addr_GetKeyData			= 0x406754;
        unarmored_fix_addr			    = 0x549B4D;
        hook_addr_enter_menu            = 0x58f4d0;
        hook_addr_leave_menu            = 0x58F660;
        addr_update_ac                  = 0x5C7F30;

        //информация о предметах
        hook_addr_item_info			= 0x58B676;
        addr_item_info_normal_exit	= 0x58B67B;
        addr_item_info_my_exit		= 0x58B90A;
        hook_addr_gameframe         = 0x0416FE7;
}

static void setup_bloodmoon_layout()
{
    gamedatap = (DWORD*)0x7C67dC;
        con_hook_error_exit     = 0x4FCE3E;
        con_hook_normal_exit    = 0x4FCD26;
        hook_addr_console       = 0x4fcd20;

        game_con_printf = (void (__cdecl *)(DWORD,char *,...))0x40f970;
        game_popup_print = (void (__cdecl *)(char *,DWORD ,DWORD ))0x5F90C0;

        //Движок диалогов
        hook_addr_dictstr			= 0x57c6de;
        hook_addr_travel_printf		= 0x6194b1;
        hook_addr_alphavit_prn1		= 0x5d783c;
        hook_addr_alphavit_prn2		= 0x5d798e;
        hook_addr_alphavit_cmp		= 0x5d75a8;
        hook_addr_checktopic		= 0x40b872;
        hook_addr_mark_topic		= 0x4b1ff5;
        addr_char_convert_tbl1		= 0x775afc;
        addr_char_convert_tbl2		= 0x7934b8;
        addr_page_break_str			= 0x776cd0;

        //конвертация журнала: только Tribunal и Bloodmoon
        hook_addr_QuestsParse		= 0x432561; 
        addr_journal_parse			= 0x4b2c50;

        //клавиатура
        hook_addr_EnterChar			    = 0x64b319;
        hook_addr_EnterCharMultiString  = 0x644d72;
        hook_addr_GetKeyData			= 0x4066b4;
        unarmored_fix_addr			    = 0x0054d87d;
        hook_addr_enter_menu            = 0x595020;
        hook_addr_leave_menu            = 0x5951b0;
        addr_update_ac                  = 0x5CDC30;

        //информация о предметах
        hook_addr_item_info			= 0x591219;
        addr_item_info_normal_exit	= 0x59121E;
        addr_item_info_my_exit		= 0x59146B;
        hook_addr_gameframe         = 0x417227;
}

struct section_head {
	char    name[8];
	DWORD   VirtSize, RVA, PhysSize, FileOffset;
};
DWORD   crc32( DWORD crc, PBYTE buf, int len );
static DWORD CalcExeCRC()
{
	section_head morr_text_head;
	newmemcpy( ( DWORD ) & morr_text_head, 0x400228, sizeof( section_head ) );
	if( strcmp(morr_text_head.name,".text") || morr_text_head.RVA != 0x1000 )
		return 0;
	PBYTE   section_code = new BYTE[morr_text_head.VirtSize];
	newmemcpy( ( DWORD ) section_code, 0x400000 + morr_text_head.RVA, morr_text_head.VirtSize );
	exe_crc = crc32( 0, section_code, morr_text_head.VirtSize );
#ifndef AngelPROTECT
	if( GetPrivateProfileInt("General","ShowCRC",0,".\\Angel.ini"))
	{
		FILE*f=fopen("crc.txt","wt");
		fprintf(f,"%8.8x",exe_crc);
		fclose(f);
	}
#endif
	delete[]section_code;
	return exe_crc;
}

// Функция для проверки валидности критических адресов после выбора layout
static BOOL ValidateLayout() {
    // Проверяем, что критические указатели инициализированы
    if (hook_addr_EnterChar == 0 || hook_addr_GetKeyData == 0 || gamedatap == NULL) {
        return FALSE; // Обнаружена ошибка инициализации
    }
    return TRUE; // Layout валиден
}

// Резервная функция на случай, если выбранный layout окажется невалидным
static BOOL FallbackToCRC() {
    DWORD crc = CalcExeCRC();
    if (crc == TRIBUNAL_CRC) {
        setup_tribunal_layout();
        mw_version = MW_TRIBUNAL;
    }
    else if (crc == MORROWIND_CRC) {
        setup_mw_layout();
        mw_version = MW_MORROWIND;
    }
    else {
        // Если даже CRC не распознан, используем Bloodmoon как самый стабильный вариант
        setup_bloodmoon_layout();
        mw_version = MW_BLOODMOON;
    }
    return ValidateLayout(); // Проверяем, что fallback сработал
}

// ОСНОВНАЯ ФУНКЦИЯ ОПРЕДЕЛЕНИЯ ВЕРСИИ
BOOL DetectVersion()
{
    char configVersion[10] = ""; // Буфер для хранения значения из Angel.ini
    BOOL bResult = FALSE;
    // ШАГ 1: Пытаемся прочитать настройку пользователя из Angel.ini
    GetPrivateProfileString("General", "Version", "", configVersion, sizeof(configVersion), ".\\Angel.ini");
    // ШАГ 2: Если настройка есть и не пуста - используем её
    if (strlen(configVersion) > 0) {
        if (strcmp(configVersion, "M") == 0) {
            setup_mw_layout();
            mw_version = MW_MORROWIND;
            bResult = TRUE;
        }
        else if (strcmp(configVersion, "MT") == 0) {
            setup_tribunal_layout();
            mw_version = MW_TRIBUNAL;
            bResult = TRUE;
        }
        else if (strcmp(configVersion, "MB") == 0 || strcmp(configVersion, "MTB") == 0) {
            // Для MB и MTB используем настройки Bloodmoon как наиболее полные
            setup_bloodmoon_layout();
            mw_version = MW_BLOODMOON;
            bResult = TRUE;
        }

        // ШАГ 2a: ДОПОЛНИТЕЛЬНАЯ ЗАЩИТКА - проверяем валидность выбранного layout
        if (bResult && !ValidateLayout()) {
            // Если выбранный layout невалиден - переходим к резервному варианту
            bResult = FallbackToCRC();
        }
    }

    // ШАГ 3: Если настройки нет или она не распознана - используем автоопределение (старая логика с CRC)
    if (!bResult) {
        bResult = FallbackToCRC();
    }
    return bResult;
}
//////////////////////////////////////////////////////////////////////