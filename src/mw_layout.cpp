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
#ifdef AngelPROTECT
UCHAR drive = 0;   // G.10.20: определение для extern UCHAR drive (mw_layout.h)
#endif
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
	// Фаза B (HealthEngine2 B.1/B.2): LAlt-хуки для ванильного 1.2.0722.
	// Адреса подтверждены IDA (docs/health-engine2/01-feature-map.md §7):
	// EnterChar-сайт 0x638589 — strlen-блок, байты идентичны 1.3-сайту 0x642629;
	// GetKeyData-сайт 0x406664 — байты идентичны 1.3-сайту 0x406724;
	// EnterCharMultiString — аналога в 1.2 нет (0 = хук пропускается с логом).
	hook_addr_EnterChar			= 0x638589;
	hook_addr_GetKeyData		= 0x406664;
	hook_addr_EnterCharMultiString = 0;
	game_popup_print		= (void (*)(char*, DWORD, DWORD))0x5E7880; // B.5-фикс: попап «Русский»/«English» (LAlt); без него KeyboardInput зовёт NULL

	// Фаза D (HealthEngine2 D.1): консоль 1.2.0722 — комплект адресов (IDA, A.2).
	// hook 0x4F3F10 (jz 0F 84 18 01 00 00, 6 б), normal_exit 0x4F3F16,
	// error_exit 0x4F402E (эпилог: 5F 5E 5D B8 FF FF 00 00), game_con_printf 0x40F940,
	// gamedatap 0x7B679C (тот же глобал, что в тике sub_40F5E0 и update_ac 0x5BEC20).
	hook_addr_console		= 0x4F3F10;
	con_hook_normal_exit	= 0x4F3F16;
	con_hook_error_exit	= 0x4F402E;
	game_con_printf			= (void (__cdecl *)(DWORD, char*, ...))0x40F940;
	gamedatap				= (DWORD*)0x7B679C;

	// Фаза E (HealthEngine2 E.1): unarmored-фикс и menu-хуки для M.
	// unarmored_fix_addr 0x54157D (je 0F 84 6B 02 00 00 — баг есть, A.2),
	// enter_menu 0x586E60 / leave_menu 0x586C19 / update_ac 0x5BEC20.
	unarmored_fix_addr		= 0x54157D;
	hook_addr_enter_menu	= 0x586E60;
	hook_addr_leave_menu	= 0x586C19;
	addr_update_ac		= 0x5BEC20;

	// Фаза F (VanillaMarkTopic): хук mark_topic для ванили 1.2.0722.
	// Адрес подтверждён IDA (docs/VanillaMarkTopic.md): 0x4ABD85 в
	// sub_4ABD50 — полный аналог Bloodmoon-сайта 0x4B1FF5 (sub_4B1FC0);
	// байты те же: 83 C9 FF 8B FE F2 (SIG_HOOK_ADDR_MARK_TOPIC).
	hook_addr_mark_topic	= 0x4ABD85;
}

static void setup_tribunal_layout()
{
    // Раскладка Morrowind+Tribunal 1.3.1029 (1С). Адреса сняты из exe
    // D:\Games\Morrowind_versions\2Morrowind+Tribunal\Morrowind.exe
    // (CRC .text = 0x84938628) и сверены с таблицей хуков оригинальной
    // 1С-DLL (Text.dll Tribunal, FileVer 2.050). См. docs/phase-mt/.
    //
    // Старая таблица (CRC 0x6E8390C1) — РАСШИФРОВАНА: это Morrowind+Tribunal
    // 1.4.1313 (официальный патч Bethesda 1.4). Эталонный exe найден (стенд 5),
    // таблица реализована в setup_tribunal14_layout() ниже:
    //   gamedatap=0x7BE11C, console=0x4F9F80 (exit 0x4FA09E/normal 0x4F9F86),
    //   game_con_printf=0x40F990, game_popup_print=0x5F30E0,
    //   dictstr=0x5768fe, travel_printf=0x613476, prn1=0x5D1B3C,
    //   prn2=0x5D1C8E, cmp=0x5D18A8, checktopic=0x40b8d2,
    //   mark_topic=0x4afc85, tbl1=0x76eafc, tbl2=0x78bb88,
    //   page_break=0x76fc48, QuestsParse=0x431d91, journal_parse=0x4b0910,
    //   EnterChar=0x645119, EnterCharMultiString=0x63eb72,
    //   GetKeyData=0x406754, unarmored=0x549B4D, enter_menu=0x58f4d0,
    //   leave_menu=0x58F660, update_ac=0x5C7F30, item_info=0x58B676,
    //   normal_exit=0x58B67B, my_exit=0x58B90A, gameframe=0x0416FE7.

    gamedatap = (DWORD*)0x7BCE1C;
        con_hook_error_exit = 0x4F79CE;
        con_hook_normal_exit = 0x4F78B6;
        hook_addr_console = 0x4F78B0;

        game_con_printf     =   (void (__cdecl *)(DWORD,char *,...))0x40F950;
        game_popup_print    =   (void (__cdecl *)(char *,DWORD ,DWORD ))0x5F05E0;

        //Движок диалогов
        hook_addr_dictstr			= 0x573EBE;
        hook_addr_travel_printf		= 0x610976;
        hook_addr_alphavit_prn1		= 0x5CF06C;
        hook_addr_alphavit_prn2		= 0x5CF1BE;
        hook_addr_alphavit_cmp		= 0x5CEDD8;
        hook_addr_checktopic		= 0x40B892;
        hook_addr_mark_topic		= 0x4AD6E3;
        addr_char_convert_tbl1		= 0x76DA3C;
        addr_char_convert_tbl2		= 0x78AA78;
        addr_page_break_str		    = 0x76EB88;

        //конвертация журнала: только Tribunal и Bloodmoon
        hook_addr_QuestsParse		= 0x431D31; 
        addr_journal_parse			= 0x4AE380;

        //клавиатура
        hook_addr_EnterChar			    = 0x642629;
        hook_addr_EnterCharMultiString  = 0x63C072;
        hook_addr_GetKeyData			= 0x406724;
        unarmored_fix_addr			    = 0x5470ED;
        hook_addr_enter_menu            = 0x58C830;
        hook_addr_leave_menu            = 0x58C9C0;
        addr_update_ac                  = 0x5C5460;

        //информация о предметах
        hook_addr_item_info			= 0x5889D6;
        addr_item_info_normal_exit	= 0x5889DB;
        addr_item_info_my_exit		= 0x588C6A;
        hook_addr_gameframe         = 0x416F67;
}

static void setup_tribunal14_layout()
{
    // Раскладка Morrowind+Tribunal 1.4.1313 (официальный патч Bethesda 1.4, от 03.02.2003).
    // Адреса сняты из exe D:\Games\Morrowind_versions\5Morrowind+Tribunal v1.4\Morrowind.exe
    // (CRC .text = 0x6E8390C1) и верифицированы в IDA — это и есть "legacy-таблица"
    // Angel Death (ранее лежала в комментарии setup_tribunal_layout()).
    // См. docs/phase-mt/tribunal-1.4.1313-layout.md.
    gamedatap = (DWORD*)0x7BE11C;
        con_hook_error_exit = 0x4FA09E;
        con_hook_normal_exit = 0x4F9F86;
        hook_addr_console = 0x4F9F80;

        game_con_printf     =   (void (__cdecl *)(DWORD,char *,...))0x40F990;
        game_popup_print    =   (void (__cdecl *)(char *,DWORD ,DWORD ))0x5F30E0;

        //Движок диалогов
        hook_addr_dictstr			= 0x5768FE;
        hook_addr_travel_printf		= 0x613476;
        hook_addr_alphavit_prn1		= 0x5D1B3C;
        hook_addr_alphavit_prn2		= 0x5D1C8E;
        hook_addr_alphavit_cmp		= 0x5D18A8;
        hook_addr_checktopic		= 0x40B8D2;
        hook_addr_mark_topic		= 0x4AFC85;
        addr_char_convert_tbl1		= 0x76EAFC;
        addr_char_convert_tbl2		= 0x78BB88;
        addr_page_break_str		    = 0x76FC48;

        //конвертация журнала: только Tribunal и Bloodmoon
        hook_addr_QuestsParse		= 0x431D91; 
        addr_journal_parse			= 0x4B0910;

        //клавиатура
        hook_addr_EnterChar			    = 0x645119;
        hook_addr_EnterCharMultiString  = 0x63EB72;
        hook_addr_GetKeyData			= 0x406754;
        unarmored_fix_addr			    = 0x549B4D;
        hook_addr_enter_menu            = 0x58F4D0;
        hook_addr_leave_menu            = 0x58F660;
        addr_update_ac                  = 0x5C7F30;

        //информация о предметах
        hook_addr_item_info			= 0x58B676;
        addr_item_info_normal_exit	= 0x58B67B;
        addr_item_info_my_exit		= 0x58B90A;
        hook_addr_gameframe         = 0x416FE7;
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

//////////////////////////////////////////////////////////////////////////
// ЭТАЛОННЫЕ СИГНАТУРЫ MORROWIND.EXE (Bloodmoon, 1.6.1820)
// ---------------------------------------------------------------------
// Адреса хуков здесь абсолютные. Если Morrowind.exe окажется другой
// сборки (иная версия, сильный сторонний патч, "оптимизатор"), запись
// по старым адресам испортит чужой код. Поэтому перед патчингом
// сверяем реальные байты с эталоном.
//
// Таблица снята с оригинального (непатченного) Morrowind.exe 1.6.1820.
// unarmored_fix_addr в таблице отсутствует сознательно: Morrowind Code
// Patch штатно правит этот участок — это норма, а не поломка.
//
// Для Tribunal (1.3.1029) есть собственные байтовые сигнатуры ниже —
// они сняты с эталонного exe и таблицы хуков оригинальной 1С-DLL.
// CRC секции .text остаётся основной проверкой.
//////////////////////////////////////////////////////////////////////////
static const BYTE SIG_HOOK_ADDR_DICTSTR[] = { 0x83, 0xC9, 0xFF, 0x33, 0xC0, 0x8B, 0xFB };
static const BYTE SIG_HOOK_ADDR_TRAVEL_PRINTF[] = { 0xFF, 0x15, 0x74, 0x62, 0x74, 0x00 };
static const BYTE SIG_HOOK_ADDR_ALPHAVIT_PRN1[] = { 0xFF, 0x15, 0x74, 0x62, 0x74, 0x00 };
static const BYTE SIG_HOOK_ADDR_ALPHAVIT_PRN2[] = { 0xFF, 0x15, 0x74, 0x62, 0x74, 0x00 };
static const BYTE SIG_HOOK_ADDR_ALPHAVIT_CMP[] = { 0xFF, 0x15, 0xB0, 0x62, 0x74, 0x00 };
static const BYTE SIG_HOOK_ADDR_CHECKTOPIC[] = { 0x8A, 0x08, 0x80, 0xF9, 0x0A, 0x74 };
static const BYTE SIG_HOOK_ADDR_MARK_TOPIC[] = { 0x83, 0xC9, 0xFF, 0x8B, 0xFE, 0xF2 };
static const BYTE SIG_ADDR_CHAR_CONVERT_TBL1[] = { 0x41, 0x41, 0x41, 0x41, 0x8E, 0x8F, 0x92, 0x80 };
static const BYTE SIG_ADDR_CHAR_CONVERT_TBL2[] = { 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0xC6, 0xC7 };
static const BYTE SIG_ADDR_PAGE_BREAK_STR[] = { 0x3C, 0x50, 0x3E, 0x0A, 0x00, 0x00 };
static const BYTE SIG_HOOK_ADDR_QUESTSPARSE[] = { 0x8B, 0x54, 0x24, 0x10, 0x43, 0x89 };
static const BYTE SIG_ADDR_JOURNAL_PARSE[] = { 0x74, 0x04, 0x3C, 0x23, 0x75, 0x01 };
static const BYTE SIG_HOOK_ADDR_ENTERCHAR[] = { 0x83, 0xC9, 0xFF, 0x33, 0xC0, 0x8D, 0x7C };
static const BYTE SIG_HOOK_ADDR_ENTERCHAR_MULTISTRING[] = { 0xA1, 0x28, 0x7F, 0x7D, 0x00, 0x6A };
static const BYTE SIG_HOOK_ADDR_GETKEYDATA[] = { 0x55, 0x68, 0x00, 0x01, 0x00, 0x00 };
static const BYTE SIG_HOOK_ADDR_ENTER_MENU[] = { 0x8B, 0x15, 0xDC, 0x67, 0x7C, 0x00 };
static const BYTE SIG_HOOK_ADDR_LEAVE_MENU[] = { 0x8B, 0x0D, 0xDC, 0x67, 0x7C, 0x00 };
static const BYTE SIG_ADDR_UPDATE_AC[] = { 0x8B, 0x0D, 0xDC, 0x67, 0x7C, 0x00 };
static const BYTE SIG_HOOK_ADDR_ITEM_INFO[] = { 0x3D, 0x41, 0x52, 0x4D, 0x4F };
static const BYTE SIG_ADDR_ITEM_INFO_NORMAL_EXIT[] = { 0x0F, 0x8F, 0x02, 0x01, 0x00, 0x00 };
static const BYTE SIG_ADDR_ITEM_INFO_MY_EXIT[] = { 0x33, 0xC0, 0x8A, 0x46, 0x6B };
static const BYTE SIG_HOOK_ADDR_CONSOLE[] = { 0x0F, 0x84, 0x18, 0x01, 0x00, 0x00 };
static const BYTE SIG_GAME_CON_PRINTF[] = { 0x33, 0xC0, 0x66, 0xA1, 0xCC, 0x2E };
static const BYTE SIG_GAME_POPUP_PRINT[] = { 0x83, 0xEC, 0x08, 0x55, 0x56, 0x57 };
static const BYTE SIG_HOOK_ADDR_GAMEFRAME[] = { 0x8B, 0x0D, 0xDC, 0x6C, 0x7C, 0x00 };
// Универсальный перенос игрока (развилка интерьер/экстерьер внутри,
// docs/CellTransitionHookPlan.md §2.4, 24 байта)
static const BYTE SIG_HOOK_ADDR_CELL_TRANSITION[] = { 0x83, 0xEC, 0x7C, 0x8B, 0x0D, 0xDC, 0x67, 0x7C, 0x00, 0x56, 0x6A, 0x01, 0xE8, 0xEF, 0x48, 0xFB, 0xFF, 0xA1, 0xDC, 0x67, 0x7C, 0x00, 0x8B, 0x48 };
// Дверной перенос (активация дверей идёт мимо C: скрипт-тик/AI, 24 байта)
static const BYTE SIG_HOOK_ADDR_DOOR_TRANSFER[] = { 0x6A, 0xFF, 0x68, 0x7E, 0xB3, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00, 0x81, 0xEC, 0x4C };
// Перенос-близнец C (PPL-предзагрузка, >1 ядра, 24 байта)
static const BYTE SIG_HOOK_ADDR_TWIN_TRANSFER[] = { 0xA1, 0xDC, 0x67, 0x7C, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0xD9, 0x6F, 0x10, 0x00, 0x8B };


//////////////////////////////////////////////////////////////////////////
// ЭТАЛОННЫЕ СИГНАТУРЫ MORROWIND.EXE (Tribunal, 1.3.1029)
// ---------------------------------------------------------------------
// Сняты с exe 1.3.1029 (D:\Games\Morrowind_versions\2Morrowind+Tribunal)
// и с таблицы хуков оригинальной 1С-DLL. unarmored_fix_addr сознательно
// отсутствует (как и в таблице Bloodmoon).
//////////////////////////////////////////////////////////////////////////
static const BYTE SIG_MT_HOOK_ADDR_DICTSTR[] = { 0x83, 0xC9, 0xFF, 0x33, 0xC0, 0x8B, 0xFB };
static const BYTE SIG_MT_HOOK_ADDR_TRAVEL_PRINTF[] = { 0xFF, 0x15, 0x74, 0xE2, 0x73, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_ALPHAVIT_PRN1[] = { 0xFF, 0x15, 0x74, 0xE2, 0x73, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_ALPHAVIT_PRN2[] = { 0xFF, 0x15, 0x74, 0xE2, 0x73, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_ALPHAVIT_CMP[] = { 0xFF, 0x15, 0xB0, 0xE2, 0x73, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_CHECKTOPIC[] = { 0x8A, 0x08, 0x80, 0xF9, 0x0A, 0x74 };
static const BYTE SIG_MT_HOOK_ADDR_MARK_TOPIC[] = { 0x83, 0xC9, 0xFF, 0x33, 0xC0, 0x8B, 0xFE };
static const BYTE SIG_MT_ADDR_CHAR_CONVERT_TBL1[] = { 0x41, 0x41, 0x41, 0x41, 0x8E, 0x8F, 0x92, 0x80 };
static const BYTE SIG_MT_ADDR_CHAR_CONVERT_TBL2[] = { 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0xC6, 0xC7 };
static const BYTE SIG_MT_ADDR_PAGE_BREAK_STR[] = { 0x3C, 0x50, 0x3E, 0x0A, 0x00, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_QUESTSPARSE[] = { 0x8B, 0x54, 0x24, 0x10, 0x43, 0x89 };
static const BYTE SIG_MT_ADDR_JOURNAL_PARSE[] = { 0x74, 0x04, 0x3C, 0x23, 0x75, 0x01 };
static const BYTE SIG_MT_HOOK_ADDR_ENTERCHAR[] = { 0x83, 0xC9, 0xFF, 0x33, 0xC0, 0x8D, 0x7C };
static const BYTE SIG_MT_HOOK_ADDR_ENTERCHAR_MULTISTRING[] = { 0xA1, 0xE0, 0xE4, 0x7C, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_GETKEYDATA[] = { 0x55, 0x68, 0x00, 0x01, 0x00, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_ENTER_MENU[] = { 0x8B, 0x15, 0x1C, 0xCE, 0x7B, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_LEAVE_MENU[] = { 0x8B, 0x0D, 0x1C, 0xCE, 0x7B, 0x00 };
static const BYTE SIG_MT_ADDR_UPDATE_AC[] = { 0x8B, 0x0D, 0x1C, 0xCE, 0x7B, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_ITEM_INFO[] = { 0x3D, 0x41, 0x52, 0x4D, 0x4F };
static const BYTE SIG_MT_ADDR_ITEM_INFO_NORMAL_EXIT[] = { 0x0F, 0x8F, 0x48, 0x01, 0x00, 0x00 };
static const BYTE SIG_MT_ADDR_ITEM_INFO_MY_EXIT[] = { 0x33, 0xC0, 0x8A, 0x46, 0x6B };
static const BYTE SIG_MT_HOOK_ADDR_CONSOLE[] = { 0x0F, 0x84, 0x18, 0x01, 0x00, 0x00 };
static const BYTE SIG_MT_GAME_CON_PRINTF[] = { 0x33, 0xC0, 0x66, 0xA1, 0x84, 0x94, 0x7C };
static const BYTE SIG_MT_GAME_POPUP_PRINT[] = { 0x83, 0xEC, 0x08, 0x55, 0x56, 0x57 };
static const BYTE SIG_MT_HOOK_ADDR_GAMEFRAME[] = { 0x8B, 0x0D, 0x1C, 0xD3, 0x7B, 0x00 };
static const BYTE SIG_MT_HOOK_ADDR_CELL_TRANSITION[] = { 0x83, 0xEC, 0x7C, 0xA1, 0x1C, 0xCE, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x56, 0xE8, 0x6F, 0x3D, 0x10, 0x00, 0x8B, 0x0D, 0x1C, 0xCE, 0x7B, 0x00, 0xE8 };
static const BYTE SIG_MT_HOOK_ADDR_DOOR_TRANSFER[] = { 0x6A, 0xFF, 0x68, 0x2E, 0x1F, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00, 0x81, 0xEC, 0x4C };
static const BYTE SIG_MT_HOOK_ADDR_TWIN_TRANSFER[] = { 0xA1, 0x1C, 0xCE, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0x99, 0x42, 0x10, 0x00, 0x8B };

//////////////////////////////////////////////////////////////////////////
// ЭТАЛОННЫЕ СИГНАТУРЫ MORROWIND.EXE (Tribunal 1.4, 1.4.1313)
// ---------------------------------------------------------------------
// Сняты с exe стенда 5 (D:\Games\Morrowind_versions\5Morrowind+Tribunal v1.4,
// CRC .text = 0x6E8390C1) и верифицированы в IDA. Здесь только сигнатуры,
// ОТЛИЧАЮЩИЕСЯ от 1.3.1029; одинаковые переиспользуются из SIG_MT_*.
// mark_topic в 1.4.1313 имеет форму Bloodmoon (SIG_HOOK_ADDR_MARK_TOPIC).
//////////////////////////////////////////////////////////////////////////
static const BYTE SIG_MT14_HOOK_ADDR_TRAVEL_PRINTF[] = { 0xFF, 0x15, 0x74, 0xF2, 0x73, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_ALPHAVIT_PRN1[] = { 0xFF, 0x15, 0x74, 0xF2, 0x73, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_ALPHAVIT_PRN2[] = { 0xFF, 0x15, 0x74, 0xF2, 0x73, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_ALPHAVIT_CMP[] = { 0xFF, 0x15, 0xB0, 0xF2, 0x73, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_ENTERCHAR_MULTISTRING[] = { 0xA1, 0x70, 0xF8, 0x7C, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_ENTER_MENU[] = { 0x8B, 0x15, 0x1C, 0xE1, 0x7B, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_LEAVE_MENU[] = { 0x8B, 0x0D, 0x1C, 0xE1, 0x7B, 0x00 };
static const BYTE SIG_MT14_ADDR_UPDATE_AC[] = { 0x8B, 0x0D, 0x1C, 0xE1, 0x7B, 0x00 };
static const BYTE SIG_MT14_GAME_CON_PRINTF[] = { 0x33, 0xC0, 0x66, 0xA1, 0x14, 0xA8, 0x7C };
static const BYTE SIG_MT14_HOOK_ADDR_GAMEFRAME[] = { 0x8B, 0x0D, 0x1C, 0xE6, 0x7B, 0x00 };
static const BYTE SIG_MT14_HOOK_ADDR_CELL_TRANSITION[] = { 0x83, 0xEC, 0x7C, 0xA1, 0x1C, 0xE1, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x56, 0xE8, 0xFF, 0x44, 0x10, 0x00, 0x8B, 0x0D, 0x1C, 0xE1, 0x7B, 0x00, 0xE8 };
static const BYTE SIG_MT14_HOOK_ADDR_DOOR_TRANSFER[] = { 0x6A, 0xFF, 0x68, 0xAE, 0x4D, 0x72, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00, 0x81, 0xEC, 0x4C };
static const BYTE SIG_MT14_HOOK_ADDR_TWIN_TRANSFER[] = { 0xA1, 0x1C, 0xE1, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0x29, 0x4A, 0x10, 0x00, 0x8B };

// Таблица сигнатур Bloodmoon-раскладки (Version=MB/MTB)
static const CodeSignature BLOODMOON_SIGNATURES[] = {
	{ "hook_addr_dictstr", 0x0057C6DE, SIG_HOOK_ADDR_DICTSTR, 7 },
	{ "hook_addr_travel_printf", 0x006194B1, SIG_HOOK_ADDR_TRAVEL_PRINTF, 6 },
	{ "hook_addr_alphavit_prn1", 0x005D783C, SIG_HOOK_ADDR_ALPHAVIT_PRN1, 6 },
	{ "hook_addr_alphavit_prn2", 0x005D798E, SIG_HOOK_ADDR_ALPHAVIT_PRN2, 6 },
	{ "hook_addr_alphavit_cmp", 0x005D75A8, SIG_HOOK_ADDR_ALPHAVIT_CMP, 6 },
	{ "hook_addr_checktopic", 0x0040B872, SIG_HOOK_ADDR_CHECKTOPIC, 6 },
	{ "hook_addr_mark_topic", 0x004B1FF5, SIG_HOOK_ADDR_MARK_TOPIC, 6 },
	{ "addr_char_convert_tbl1", 0x00775AFC, SIG_ADDR_CHAR_CONVERT_TBL1, 8 },
	{ "addr_char_convert_tbl2", 0x007934B8, SIG_ADDR_CHAR_CONVERT_TBL2, 8 },
	{ "addr_page_break_str", 0x00776CD0, SIG_ADDR_PAGE_BREAK_STR, 6 },
	{ "hook_addr_questsparse", 0x00432561, SIG_HOOK_ADDR_QUESTSPARSE, 6 },
	{ "addr_journal_parse", 0x004B2C50, SIG_ADDR_JOURNAL_PARSE, 6 },
	{ "hook_addr_enterchar", 0x0064B319, SIG_HOOK_ADDR_ENTERCHAR, 7 },
	{ "hook_addr_enterchar_multistring", 0x00644D72, SIG_HOOK_ADDR_ENTERCHAR_MULTISTRING, 6 },
	{ "hook_addr_getkeydata", 0x004066B4, SIG_HOOK_ADDR_GETKEYDATA, 6 },
	{ "hook_addr_enter_menu", 0x00595020, SIG_HOOK_ADDR_ENTER_MENU, 6 },
	{ "hook_addr_leave_menu", 0x005951B0, SIG_HOOK_ADDR_LEAVE_MENU, 6 },
	{ "addr_update_ac", 0x005CDC30, SIG_ADDR_UPDATE_AC, 6 },
	{ "hook_addr_item_info", 0x00591219, SIG_HOOK_ADDR_ITEM_INFO, 5 },
	{ "addr_item_info_normal_exit", 0x0059121E, SIG_ADDR_ITEM_INFO_NORMAL_EXIT, 6 },
	{ "addr_item_info_my_exit", 0x0059146B, SIG_ADDR_ITEM_INFO_MY_EXIT, 5 },
	{ "hook_addr_console", 0x004FCD20, SIG_HOOK_ADDR_CONSOLE, 6 },
	{ "game_con_printf", 0x0040F970, SIG_GAME_CON_PRINTF, 6 },
	{ "game_popup_print", 0x005F90C0, SIG_GAME_POPUP_PRINT, 6 },
	{ "hook_addr_gameframe", 0x00417227, SIG_HOOK_ADDR_GAMEFRAME, 6 },
	{ "hook_addr_cell_transition", 0x0045CEF0, SIG_HOOK_ADDR_CELL_TRANSITION, 24 },
	{ "hook_addr_door_transfer", 0x0048CFB0, SIG_HOOK_ADDR_DOOR_TRANSFER, 24 },
	{ "hook_addr_twin_transfer", 0x0045C9B0, SIG_HOOK_ADDR_TWIN_TRANSFER, 24 },
};
static const int BLOODMOON_SIGNATURE_COUNT = ( int )( sizeof( BLOODMOON_SIGNATURES ) / sizeof( BLOODMOON_SIGNATURES[0] ) );


// Таблица сигнатур Tribunal-раскладки (Version=MT, 1.3.1029)
static const CodeSignature TRIBUNAL_SIGNATURES[] = {
	{ "hook_addr_dictstr", 0x00573EBE, SIG_MT_HOOK_ADDR_DICTSTR, 7 },
	{ "hook_addr_travel_printf", 0x00610976, SIG_MT_HOOK_ADDR_TRAVEL_PRINTF, 6 },
	{ "hook_addr_alphavit_prn1", 0x005CF06C, SIG_MT_HOOK_ADDR_ALPHAVIT_PRN1, 6 },
	{ "hook_addr_alphavit_prn2", 0x005CF1BE, SIG_MT_HOOK_ADDR_ALPHAVIT_PRN2, 6 },
	{ "hook_addr_alphavit_cmp", 0x005CEDD8, SIG_MT_HOOK_ADDR_ALPHAVIT_CMP, 6 },
	{ "hook_addr_checktopic", 0x0040B892, SIG_MT_HOOK_ADDR_CHECKTOPIC, 6 },
	{ "hook_addr_mark_topic", 0x004AD6E3, SIG_MT_HOOK_ADDR_MARK_TOPIC, 7 },
	{ "addr_char_convert_tbl1", 0x0076DA3C, SIG_MT_ADDR_CHAR_CONVERT_TBL1, 8 },
	{ "addr_char_convert_tbl2", 0x0078AA78, SIG_MT_ADDR_CHAR_CONVERT_TBL2, 8 },
	{ "addr_page_break_str", 0x0076EB88, SIG_MT_ADDR_PAGE_BREAK_STR, 6 },
	{ "hook_addr_questsparse", 0x00431D31, SIG_MT_HOOK_ADDR_QUESTSPARSE, 6 },
	{ "addr_journal_parse", 0x004AE380, SIG_MT_ADDR_JOURNAL_PARSE, 6 },
	{ "hook_addr_enterchar", 0x00642629, SIG_MT_HOOK_ADDR_ENTERCHAR, 7 },
	{ "hook_addr_enterchar_multistring", 0x0063C072, SIG_MT_HOOK_ADDR_ENTERCHAR_MULTISTRING, 5 },
	{ "hook_addr_getkeydata", 0x00406724, SIG_MT_HOOK_ADDR_GETKEYDATA, 6 },
	{ "hook_addr_enter_menu", 0x0058C830, SIG_MT_HOOK_ADDR_ENTER_MENU, 6 },
	{ "hook_addr_leave_menu", 0x0058C9C0, SIG_MT_HOOK_ADDR_LEAVE_MENU, 6 },
	{ "addr_update_ac", 0x005C5460, SIG_MT_ADDR_UPDATE_AC, 6 },
	{ "hook_addr_item_info", 0x005889D6, SIG_MT_HOOK_ADDR_ITEM_INFO, 5 },
	{ "addr_item_info_normal_exit", 0x005889DB, SIG_MT_ADDR_ITEM_INFO_NORMAL_EXIT, 6 },
	{ "addr_item_info_my_exit", 0x00588C6A, SIG_MT_ADDR_ITEM_INFO_MY_EXIT, 5 },
	{ "hook_addr_console", 0x004F78B0, SIG_MT_HOOK_ADDR_CONSOLE, 6 },
	{ "game_con_printf", 0x0040F950, SIG_MT_GAME_CON_PRINTF, 7 },
	{ "game_popup_print", 0x005F05E0, SIG_MT_GAME_POPUP_PRINT, 6 },
	{ "hook_addr_gameframe", 0x00416F67, SIG_MT_HOOK_ADDR_GAMEFRAME, 6 },
	{ "hook_addr_cell_transition", 0x00458F20, SIG_MT_HOOK_ADDR_CELL_TRANSITION, 24 },
	{ "hook_addr_door_transfer", 0x004886E0, SIG_MT_HOOK_ADDR_DOOR_TRANSFER, 24 },
	{ "hook_addr_twin_transfer", 0x004589F0, SIG_MT_HOOK_ADDR_TWIN_TRANSFER, 24 },
};
static const int TRIBUNAL_SIGNATURE_COUNT = ( int )( sizeof( TRIBUNAL_SIGNATURES ) / sizeof( TRIBUNAL_SIGNATURES[0] ) );

// Таблица сигнатур Tribunal-раскладки (Version=MT14, 1.4.1313)
static const CodeSignature TRIBUNAL14_SIGNATURES[] = {
	{ "hook_addr_dictstr", 0x005768FE, SIG_MT_HOOK_ADDR_DICTSTR, 7 },
	{ "hook_addr_travel_printf", 0x00613476, SIG_MT14_HOOK_ADDR_TRAVEL_PRINTF, 6 },
	{ "hook_addr_alphavit_prn1", 0x005D1B3C, SIG_MT14_HOOK_ADDR_ALPHAVIT_PRN1, 6 },
	{ "hook_addr_alphavit_prn2", 0x005D1C8E, SIG_MT14_HOOK_ADDR_ALPHAVIT_PRN2, 6 },
	{ "hook_addr_alphavit_cmp", 0x005D18A8, SIG_MT14_HOOK_ADDR_ALPHAVIT_CMP, 6 },
	{ "hook_addr_checktopic", 0x0040B8D2, SIG_MT_HOOK_ADDR_CHECKTOPIC, 6 },
	{ "hook_addr_mark_topic", 0x004AFC85, SIG_HOOK_ADDR_MARK_TOPIC, 6 },
	{ "addr_char_convert_tbl1", 0x0076EAFC, SIG_MT_ADDR_CHAR_CONVERT_TBL1, 8 },
	{ "addr_char_convert_tbl2", 0x0078BB88, SIG_MT_ADDR_CHAR_CONVERT_TBL2, 8 },
	{ "addr_page_break_str", 0x0076FC48, SIG_MT_ADDR_PAGE_BREAK_STR, 6 },
	{ "hook_addr_questsparse", 0x00431D91, SIG_MT_HOOK_ADDR_QUESTSPARSE, 6 },
	{ "addr_journal_parse", 0x004B0910, SIG_MT_ADDR_JOURNAL_PARSE, 6 },
	{ "hook_addr_enterchar", 0x00645119, SIG_MT_HOOK_ADDR_ENTERCHAR, 7 },
	{ "hook_addr_enterchar_multistring", 0x0063EB72, SIG_MT14_HOOK_ADDR_ENTERCHAR_MULTISTRING, 5 },
	{ "hook_addr_getkeydata", 0x00406754, SIG_MT_HOOK_ADDR_GETKEYDATA, 6 },
	{ "hook_addr_enter_menu", 0x0058F4D0, SIG_MT14_HOOK_ADDR_ENTER_MENU, 6 },
	{ "hook_addr_leave_menu", 0x0058F660, SIG_MT14_HOOK_ADDR_LEAVE_MENU, 6 },
	{ "addr_update_ac", 0x005C7F30, SIG_MT14_ADDR_UPDATE_AC, 6 },
	{ "hook_addr_item_info", 0x0058B676, SIG_MT_HOOK_ADDR_ITEM_INFO, 5 },
	{ "addr_item_info_normal_exit", 0x0058B67B, SIG_MT_ADDR_ITEM_INFO_NORMAL_EXIT, 6 },
	{ "addr_item_info_my_exit", 0x0058B90A, SIG_MT_ADDR_ITEM_INFO_MY_EXIT, 5 },
	{ "hook_addr_console", 0x004F9F80, SIG_MT_HOOK_ADDR_CONSOLE, 6 },
	{ "game_con_printf", 0x0040F990, SIG_MT14_GAME_CON_PRINTF, 7 },
	{ "game_popup_print", 0x005F30E0, SIG_MT_GAME_POPUP_PRINT, 6 },
	{ "hook_addr_gameframe", 0x00416FE7, SIG_MT14_HOOK_ADDR_GAMEFRAME, 6 },
	{ "hook_addr_cell_transition", 0x0045B150, SIG_MT14_HOOK_ADDR_CELL_TRANSITION, 24 },
	{ "hook_addr_door_transfer", 0x0048AAA0, SIG_MT14_HOOK_ADDR_DOOR_TRANSFER, 24 },
	{ "hook_addr_twin_transfer", 0x0045AC20, SIG_MT14_HOOK_ADDR_TWIN_TRANSFER, 24 },
};
static const int TRIBUNAL14_SIGNATURE_COUNT = ( int )( sizeof( TRIBUNAL14_SIGNATURES ) / sizeof( TRIBUNAL14_SIGNATURES[0] ) );

//////////////////////////////////////////////////////////////////////////
// Структурная проверка адресов
// ---------------------------------------------------------------------
// Даже там, где нет байтовых сигнатур (Tribunal), мы можем проверить,
// что все адреса действительно лежат внутри образа Morrowind.exe,
// а кодовые адреса — на исполняемых страницах. Это ловит несовпадение
// версий exe ещё до первой записи в память.
//////////////////////////////////////////////////////////////////////////
static BOOL ValidateCodeAddresses()
{
	struct LayoutAddress
	{
		const char*	name;
		DWORD		address;
		BOOL		executable;
	};

	const LayoutAddress addresses[] = {
		{ "hook_addr_console",				hook_addr_console,				TRUE  },
		{ "con_hook_error_exit",			con_hook_error_exit,			TRUE  },
		{ "con_hook_normal_exit",			con_hook_normal_exit,			TRUE  },
		{ "game_con_printf",				(DWORD)game_con_printf,			TRUE  },
		{ "game_popup_print",				(DWORD)game_popup_print,		TRUE  },
		{ "hook_addr_dictstr",				hook_addr_dictstr,				TRUE  },
		{ "hook_addr_travel_printf",		hook_addr_travel_printf,		TRUE  },
		{ "hook_addr_alphavit_prn1",		hook_addr_alphavit_prn1,		TRUE  },
		{ "hook_addr_alphavit_prn2",		hook_addr_alphavit_prn2,		TRUE  },
		{ "hook_addr_alphavit_cmp",			hook_addr_alphavit_cmp,			TRUE  },
		{ "hook_addr_checktopic",			hook_addr_checktopic,			TRUE  },
		{ "hook_addr_mark_topic",			hook_addr_mark_topic,			TRUE  },
		{ "addr_char_convert_tbl1",			addr_char_convert_tbl1,			FALSE },
		{ "addr_char_convert_tbl2",			addr_char_convert_tbl2,			FALSE },
		{ "addr_page_break_str",			addr_page_break_str,			FALSE },
		{ "hook_addr_QuestsParse",			hook_addr_QuestsParse,			TRUE  },
		{ "addr_journal_parse",				addr_journal_parse,				TRUE  },
		{ "hook_addr_EnterChar",			hook_addr_EnterChar,			TRUE  },
		{ "hook_addr_EnterCharMultiString",	hook_addr_EnterCharMultiString,	TRUE  },
		{ "hook_addr_GetKeyData",			hook_addr_GetKeyData,			TRUE  },
		{ "unarmored_fix_addr",				unarmored_fix_addr,				TRUE  },
		{ "hook_addr_enter_menu",			hook_addr_enter_menu,			TRUE  },
		{ "hook_addr_leave_menu",			hook_addr_leave_menu,			TRUE  },
		{ "addr_update_ac",					addr_update_ac,					TRUE  },
		{ "hook_addr_item_info",			hook_addr_item_info,			TRUE  },
		{ "addr_item_info_normal_exit",		addr_item_info_normal_exit,		TRUE  },
		{ "addr_item_info_my_exit",			addr_item_info_my_exit,			TRUE  },
		{ "hook_addr_gameframe",			hook_addr_gameframe,			TRUE  },
	};

	const int count = ( int )( sizeof( addresses ) / sizeof( addresses[0] ) );
	for ( int i = 0; i < count; i++ )
	{
		if ( !addresses[i].address )
		{
			ReportFatalError( TEXT_RUEN( "Адрес '%s' не задан (0). Раскладка Morrowind.exe неполная.\n"
				"Проверьте [General] Version в Angel.ini.",
				"Address '%s' is not set (0). Morrowind.exe layout is incomplete.\n"
				"Check [General] Version in Angel.ini." ), addresses[i].name );
			return FALSE;
		}
		if ( !IsAddressInsideMainImage( addresses[i].address ) )
		{
			ReportFatalError( TEXT_RUEN( "Адрес '%s' = 0x%08X не принадлежит образу Morrowind.exe.\n"
				"Похоже, в Angel.ini указана версия от другого exe (Version).",
				"Address '%s' = 0x%08X is not inside the Morrowind.exe image.\n"
				"Looks like Angel.ini specifies a version of a different exe (Version)." ),
				addresses[i].name, addresses[i].address );
			return FALSE;
		}
		if ( addresses[i].executable && !IsAddressExecutable( addresses[i].address ) )
		{
			ReportFatalError( TEXT_RUEN( "Адрес '%s' = 0x%08X не является исполняемой памятью.\n"
				"Похоже, в Angel.ini указана версия от другого exe (Version).",
				"Address '%s' = 0x%08X is not executable memory.\n"
				"Looks like Angel.ini specifies a version of a different exe (Version)." ),
				addresses[i].name, addresses[i].address );
			return FALSE;
		}
	}
	return TRUE;
}

//////////////////////////////////////////////////////////////////////////
// Сверка CRC секции .text с объявленной версией
// ---------------------------------------------------------------------
// Для Tribunal байтовых сигнатур нет, поэтому CRC — основная проверка:
// он считается по всем байтам секции .text и совпадает только с точной
// копией нужного exe. Если CRC неизвестен, продолжать нельзя.
//////////////////////////////////////////////////////////////////////////
static BOOL CheckCrcMatchesDeclaredVersion( DWORD crc )
{
	if ( mw_version == MW_TRIBUNAL )
	{
		if ( crc == TRIBUNAL_CRC )
		{
			ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC 0x%08X подтверждает раскладку Tribunal.", "LAYOUT: CRC 0x%08X confirms the Tribunal layout." ), crc );
			return TRUE;
		}
		if ( crc == BLOODMOON_CRC )
		{
			ReportFatalError( TEXT_RUEN( "CRC Morrowind.exe соответствует Bloodmoon, а в Angel.ini указано Version=MT.\n"
				"Исправьте на Version=MTB.",
				"CRC Morrowind.exe matches Bloodmoon, but Angel.ini says Version=MT.\n"
				"Change it to Version=MTB." ) );
			return FALSE;
		}
		ReportFatalError( TEXT_RUEN( "Не удалось подтвердить раскладку Tribunal: CRC секции .text = 0x%08X\n"
			"не совпал с ожидаемым 0x%08X (Morrowind+Tribunal 1.3.1029).\n"
			"Если у вас Bloodmoon — поставьте Version=MTB; если ванильная 1С-версия — Version=M.",
			"Failed to confirm the Tribunal layout: .text section CRC = 0x%08X\n"
			"does not match the expected 0x%08X (Morrowind+Tribunal 1.3.1029).\n"
			"If you have Bloodmoon — set Version=MTB; if the vanilla 1C version — Version=M." ),
			crc, (DWORD)TRIBUNAL_CRC );
		return FALSE;
	}

	if ( mw_version == MW_TRIBUNAL14 )
	{
		if ( crc == TRIBUNAL14_CRC )
		{
			ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC 0x%08X подтверждает раскладку Tribunal 1.4.1313.", "LAYOUT: CRC 0x%08X confirms the Tribunal 1.4.1313 layout." ), crc );
			return TRUE;
		}
		ReportFatalError( TEXT_RUEN( "Не удалось подтвердить раскладку Tribunal 1.4.1313: CRC секции .text = 0x%08X\n"
			"не совпал с ожидаемым 0x%08X (Morrowind+Tribunal 1.4.1313).\n"
			"Если у вас 1.3.1029 — поставьте Version=MT; если Bloodmoon — Version=MTB; если ванильная 1С-версия — Version=M.",
			"Failed to confirm the Tribunal 1.4.1313 layout: .text section CRC = 0x%08X\n"
			"does not match the expected 0x%08X (Morrowind+Tribunal 1.4.1313).\n"
			"If you have 1.3.1029 — set Version=MT; if Bloodmoon — Version=MTB; if the vanilla 1C version — Version=M." ),
			crc, (DWORD)TRIBUNAL14_CRC );
		return FALSE;
	}

	if ( mw_version == MW_BLOODMOON )
	{
		if ( crc == TRIBUNAL_CRC )
		{
			ReportFatalError( TEXT_RUEN( "CRC Morrowind.exe соответствует Tribunal, а в Angel.ini указано Version=MB/MTB.\n"
				"Исправьте на Version=MT.",
				"CRC Morrowind.exe matches Tribunal, but Angel.ini says Version=MB/MTB.\n"
				"Change it to Version=MT." ) );
			return FALSE;
		}
		// CRC Bloodmoon или неизвестен (патченный exe) — байтовые сигнатуры
		// проверяются ниже, в ValidateLayout().
		return TRUE;
	}

	if ( mw_version == MW_MORROWIND )
	{
		if ( crc == MORROWIND_1C_CRC )
		{
			ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC 0x%08X подтверждает ванильную 1С-версию 1.2.0722 (режим M).", "LAYOUT: CRC 0x%08X confirms the vanilla 1C version 1.2.0722 (mode M)." ), crc );
			return TRUE;
		}
		ReportFatalError( TEXT_RUEN( "Не удалось подтвердить ванильную версию Morrowind.exe: CRC секции .text = 0x%08X\n"
			"не совпал с ожидаемым 0x%08X (1С 1.2.0722).\n"
			"Если у вас Tribunal или Bloodmoon, укажите Version=MT или Version=MTB в Angel.ini.",
			"Failed to confirm the vanilla Morrowind.exe: .text section CRC = 0x%08X\n"
			"does not match the expected 0x%08X (1C 1.2.0722).\n"
			"If you have Tribunal or Bloodmoon, set Version=MT or Version=MTB in Angel.ini." ),
			crc, (DWORD)MORROWIND_1C_CRC );
		return FALSE;
	}

	return TRUE;
}

//////////////////////////////////////////////////////////////////////////
// Проверка валидности раскладки: указатели + адреса + реальные байты exe
// ---------------------------------------------------------------------
// Раньше эта функция проверяла только "указатели не NULL", а при
// неизвестном CRC молча включалась Bloodmoon-раскладка. Теперь любое
// сомнение — это ошибка с понятным сообщением, а не тихая порча памяти.
//////////////////////////////////////////////////////////////////////////
static BOOL ValidateLayout()
{
	if ( !hook_addr_EnterChar || !hook_addr_GetKeyData || !gamedatap )
	{
		ReportFatalError( TEXT_RUEN( "Раскладка Morrowind.exe не инициализирована (нет адресов EnterChar/GetKeyData/gamedatap).\n"
			"Проверьте [General] Version в Angel.ini. Допустимые значения: M, MT, MT14, MB, MTB.",
			"Morrowind.exe layout is not initialized (no EnterChar/GetKeyData/gamedatap addresses).\n"
			"Check [General] Version in Angel.ini. Allowed values: M, MT, MT14, MB, MTB." ) );
		return FALSE;
	}

	if ( !IsAddressInsideMainImage( (DWORD)gamedatap ) )
	{
		ReportFatalError( TEXT_RUEN( "Указатель gamedatap = 0x%08X не принадлежит образу Morrowind.exe.\n"
			"Похоже, в Angel.ini задана неверная версия (Version).",
			"Pointer gamedatap = 0x%08X is not inside the Morrowind.exe image.\n"
			"Looks like Angel.ini specifies a wrong version (Version)." ), (DWORD)gamedatap );
		return FALSE;
	}

	if ( mw_version == MW_MORROWIND )
	{
		ReportFatalError( TEXT_RUEN( "Раскладка Morrowind.exe: mw_version=M, но запрошена проверка адресов хуков.\n"
			"В режиме M хуки не используются — это означает внутренний сбой\n"
			"порядка проверок в DetectVersion().",
			"Morrowind.exe layout: mw_version=M, but hook address validation was requested.\n"
			"In mode M hooks are not used — this means an internal failure\n"
			"of the validation order in DetectVersion()." ) );
		return FALSE;
	}

	if ( !ValidateCodeAddresses() )
		return FALSE;

	if ( mw_version == MW_BLOODMOON )
	{
		int mismatches = 0;
		for ( int i = 0; i < BLOODMOON_SIGNATURE_COUNT; i++ )
		{
			if ( !VerifySignature( BLOODMOON_SIGNATURES[i] ) )
				mismatches++;
		}

		if ( mismatches > 0 )
		{
			ReportFatalError( TEXT_RUEN( "Не удалось подтвердить версию Morrowind.exe: из %d проверок не совпало %d.\n"
				"Похоже, установлен exe другой версии или его сильно правил сторонний патчер.\n"
				"Проверьте [General] Version в Angel.ini (MB или MTB).\n"
				"Подробности — в 00_text_dll_error.log.",
				"Failed to confirm the Morrowind.exe version: %d of %d checks mismatched.\n"
				"Looks like a different exe version is installed or a third-party patcher modified it heavily.\n"
				"Check [General] Version in Angel.ini (MB or MTB).\n"
				"Details — in 00_text_dll_error.log." ), BLOODMOON_SIGNATURE_COUNT, mismatches );
			return FALSE;
		}
		return TRUE;
	}

	if ( mw_version == MW_TRIBUNAL )
	{
		// CRC уже подтверждён в CheckCrcMatchesDeclaredVersion(). Дополнительно
		// сверяем байтовые сигнатуры Tribunal (сняты с 1.3.1029): они ловят
		// расхождения, невидимые для CRC (например, сторонний патч).
		int mismatches = 0;
		for ( int i = 0; i < TRIBUNAL_SIGNATURE_COUNT; i++ )
		{
			if ( !VerifySignature( TRIBUNAL_SIGNATURES[i] ) )
				mismatches++;
		}

		if ( mismatches > 0 )
		{
			ReportFatalError( TEXT_RUEN( "Не удалось подтвердить версию Morrowind.exe: из %d проверок Tribunal не совпало %d.\n"
				"Ожидается Morrowind+Tribunal 1.3.1029. Если у вас Bloodmoon — поставьте Version=MTB.\n"
				"Подробности — в 00_text_dll_error.log.",
				"Failed to confirm the Morrowind.exe version: %d of %d Tribunal checks mismatched.\n"
				"Morrowind+Tribunal 1.3.1029 is expected. If you have Bloodmoon — set Version=MTB.\n"
				"Details — in 00_text_dll_error.log." ), TRIBUNAL_SIGNATURE_COUNT, mismatches );
			return FALSE;
		}

		// Ловим грубую ошибку "MT на Bloodmoon-exe" по совпадению сигнатур Bloodmoon.
		int matched = CountMatchedSignatures( BLOODMOON_SIGNATURES, BLOODMOON_SIGNATURE_COUNT );
		if ( matched >= ( BLOODMOON_SIGNATURE_COUNT * 8 ) / 10 )
		{
			ReportFatalError( TEXT_RUEN( "Похоже, у вас Morrowind с Bloodmoon: совпало %d из %d сигнатур Bloodmoon,\n"
				"а в Angel.ini указано Version=MT. Исправьте на Version=MTB.",
				"Looks like you have Morrowind with Bloodmoon: %d of %d Bloodmoon signatures matched,\n"
				"but Angel.ini says Version=MT. Change it to Version=MTB." ), matched, BLOODMOON_SIGNATURE_COUNT );
			return FALSE;
		}
		return TRUE;
	}

	if ( mw_version == MW_TRIBUNAL14 )
	{
		// CRC уже подтверждён в CheckCrcMatchesDeclaredVersion(). Байтовые
		// сигнатуры 1.4.1313 (сняты с exe стенда 5) — дополнительная защита
		// от сторонних патчей, невидимых для CRC.
		int mismatches = 0;
		for ( int i = 0; i < TRIBUNAL14_SIGNATURE_COUNT; i++ )
		{
			if ( !VerifySignature( TRIBUNAL14_SIGNATURES[i] ) )
				mismatches++;
		}

		if ( mismatches > 0 )
		{
			ReportFatalError( TEXT_RUEN( "Не удалось подтвердить версию Morrowind.exe: из %d проверок Tribunal 1.4.1313 не совпало %d.\n"
				"Ожидается Morrowind+Tribunal 1.4.1313 (патч 1.4). Если у вас 1.3.1029 — поставьте Version=MT, Bloodmoon — Version=MTB.\n"
				"Подробности — в 00_text_dll_error.log.",
				"Failed to confirm the Morrowind.exe version: %d of %d Tribunal 1.4.1313 checks mismatched.\n"
				"Morrowind+Tribunal 1.4.1313 (patch 1.4) is expected. If you have 1.3.1029 — set Version=MT, Bloodmoon — Version=MTB.\n"
				"Details — in 00_text_dll_error.log." ), TRIBUNAL14_SIGNATURE_COUNT, mismatches );
			return FALSE;
		}

		// Ловим грубую ошибку "MT14 на Bloodmoon-exe" по совпадению сигнатур Bloodmoon.
		int matched = CountMatchedSignatures( BLOODMOON_SIGNATURES, BLOODMOON_SIGNATURE_COUNT );
		if ( matched >= ( BLOODMOON_SIGNATURE_COUNT * 8 ) / 10 )
		{
			ReportFatalError( TEXT_RUEN( "Похоже, у вас Morrowind с Bloodmoon: совпало %d из %d сигнатур Bloodmoon,\n"
				"а в Angel.ini указано Version=MT14. Исправьте на Version=MTB.",
				"Looks like you have Morrowind with Bloodmoon: %d of %d Bloodmoon signatures matched,\n"
				"but Angel.ini says Version=MT14. Change it to Version=MTB." ), matched, BLOODMOON_SIGNATURE_COUNT );
			return FALSE;
		}
		return TRUE;
	}

	ReportFatalError( TEXT_RUEN( "Неизвестная раскладка Morrowind.exe (mw_version=%d).", "Unknown Morrowind.exe layout (mw_version=%d)." ), (int)mw_version );
	return FALSE;
}

// Автоопределение версии по CRC секции .text.
// Если CRC неизвестен (например, exe пропатчен Morrowind Code Patch),
// Bloodmoon-раскладка включается ТОЛЬКО при совпадении всех сигнатур.
static BOOL TryAutoDetectLayout()
{
	DWORD crc = CalcExeCRC();
	ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC секции .text = 0x%08X.", "LAYOUT: .text section CRC = 0x%08X." ), crc );

	if ( crc == TRIBUNAL_CRC )
	{
		setup_tribunal_layout();
		mw_version = MW_TRIBUNAL;
		return ValidateLayout();
	}
	if ( crc == TRIBUNAL14_CRC )
	{
		setup_tribunal14_layout();
		mw_version = MW_TRIBUNAL14;
		return ValidateLayout();
	}
	if ( crc == BLOODMOON_CRC )
	{
		setup_bloodmoon_layout();
		mw_version = MW_BLOODMOON;
		return ValidateLayout();
	}
	if ( crc == MORROWIND_1C_CRC )
	{
		setup_mw_layout();
		mw_version = MW_MORROWIND;
		ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC 0x%08X соответствует ванильной 1С-версии 1.2.0722 — режим M (хуки не требуются).", "LAYOUT: CRC 0x%08X matches the vanilla 1C version 1.2.0722 — mode M (no hooks required)." ), crc );
		return TRUE;
	}
	if ( crc == (DWORD)MORROWIND_CRC )
	{
		setup_mw_layout();
		mw_version = MW_MORROWIND;
		return ValidateLayout();	// заведомо FALSE: без аддонов не поддерживается
	}

	// CRC не совпал ни с одним известным. Раньше здесь молча включалась
	// Bloodmoon-раскладка — отсюда и "Unknown morrowind.exe", и порча байтов.
	// Теперь сначала проверяем сигнатуры.
	setup_bloodmoon_layout();
	mw_version = MW_BLOODMOON;
	int matched = CountMatchedSignatures( BLOODMOON_SIGNATURES, BLOODMOON_SIGNATURE_COUNT );
	ANGEL_LOG( TEXT_RUEN( "LAYOUT: CRC неизвестен; сигнатуры Bloodmoon совпали: %d из %d.",
						  "LAYOUT: CRC unknown; Bloodmoon signatures matched: %d of %d." ),
			   matched, BLOODMOON_SIGNATURE_COUNT );

	if ( matched == BLOODMOON_SIGNATURE_COUNT )
		return ValidateLayout();

	ReportFatalError( TEXT_RUEN( "Не удалось определить версию Morrowind.exe: CRC не совпал ни с одной известной,\n"
		"а сигнатуры Bloodmoon совпали лишь частично (%d из %d).\n"
		"Задайте версию вручную в Angel.ini: [General] Version=M (ванильный 1.2.0722),\n"
		"Version=MT (Tribunal), Version=MT14 (Tribunal 1.4.1313) или Version=MTB (Bloodmoon).",
		"Failed to determine the Morrowind.exe version: CRC matched none of the known ones,\n"
		"and the Bloodmoon signatures matched only partially (%d of %d).\n"
		"Set the version manually in Angel.ini: [General] Version=M (vanilla 1.2.0722),\n"
		"Version=MT (Tribunal), Version=MT14 (Tribunal 1.4.1313) or Version=MTB (Bloodmoon)." ), matched, BLOODMOON_SIGNATURE_COUNT );
	return FALSE;
}

// ОСНОВНАЯ ФУНКЦИЯ ОПРЕДЕЛЕНИЯ ВЕРСИИ
BOOL DetectVersion()
{
	char configVersion[16] = "";
	GetPrivateProfileString( "General", "Version", "", configVersion, sizeof( configVersion ), ".\\Angel.ini" );

	if ( strlen( configVersion ) > 0 )
	{
		if ( !stricmp( configVersion, "M" ) )
		{
			setup_mw_layout();
			mw_version = MW_MORROWIND;
		}
		else if ( !stricmp( configVersion, "MT" ) )
		{
			setup_tribunal_layout();
			mw_version = MW_TRIBUNAL;
		}
		else if ( !stricmp( configVersion, "MT14" ) )
		{
			setup_tribunal14_layout();
			mw_version = MW_TRIBUNAL14;
		}
		else if ( !stricmp( configVersion, "MB" ) || !stricmp( configVersion, "MTB" ) )
		{
			setup_bloodmoon_layout();
			mw_version = MW_BLOODMOON;
		}
		else
		{
			ReportFatalError( TEXT_RUEN( "Angel.ini: неизвестное значение [General] Version=\"%s\".\n"
				"Допустимые значения: M, MT, MT14, MB, MTB.",
				"Angel.ini: unknown value [General] Version=\"%s\".\n"
				"Allowed values: M, MT, MT14, MB, MTB." ), configVersion );
			return FALSE;
		}

		ANGEL_LOG( TEXT_RUEN( "LAYOUT: из Angel.ini выбран Version=%s.", "LAYOUT: Version=%s selected from Angel.ini." ), configVersion );

		// CRC считаем один раз: он нужен и для лога, и для проверки Tribunal.
		exe_crc = CalcExeCRC();
		if ( !CheckCrcMatchesDeclaredVersion( exe_crc ) )
			return FALSE;

		if ( mw_version == MW_MORROWIND )
		{
			// Режим M: адресов-хуков нет, структурная проверка не требуется —
			// версию уже подтвердил CRC в CheckCrcMatchesDeclaredVersion().
			ANGEL_LOG( TEXT_RUEN( "LAYOUT: режим M (ванильный 1.2.0722) подтверждён по CRC; хуки не требуются.", "LAYOUT: mode M (vanilla 1.2.0722) confirmed by CRC; no hooks required." ) );
			return TRUE;
		}

		if ( !ValidateLayout() )
			return FALSE;

		ANGEL_LOG( TEXT_RUEN( "LAYOUT: раскладка Version=%s подтверждена по байтам Morrowind.exe.", "LAYOUT: Version=%s layout confirmed by Morrowind.exe bytes." ), configVersion );
		return TRUE;
	}

	ANGEL_LOG( TEXT_RUEN( "LAYOUT: [General] Version не задан — автоопределение по CRC.", "LAYOUT: [General] Version is not set — auto-detection by CRC." ) );
	if ( !TryAutoDetectLayout() )
		return FALSE;

	ANGEL_LOG( TEXT_RUEN( "LAYOUT: версия Morrowind.exe определена автоматически (mw_version=%d, exe_crc=0x%08X).",
						  "LAYOUT: Morrowind.exe version auto-detected (mw_version=%d, exe_crc=0x%08X)." ),
			   (int)mw_version, exe_crc );
	return TRUE;
}
//////////////////////////////////////////////////////////////////////
