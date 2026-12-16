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
// include/mw_layout
// -------------------------------------------------------------------
// $Id: mw_layout.h,v 1.2 2005-09-15 17:20:13 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////

#pragma once

#include "define.h"

typedef enum { MW_UNKNOWN = 0, MW_MORROWIND = 1, MW_TRIBUNAL, MW_TRIBUNAL14, MW_BLOODMOON }mw_version_t;
#define MORROWIND_CRC -1 // G.10.88: легаси-заглушка (не реальный CRC); ветка в TryAutoDetectLayout удалена
#define MORROWIND_1C_CRC 0x9FAE64F6
// CRC секции .text Morrowind.exe 1.3.1029 (Morrowind+Tribunal, 1С).
#define TRIBUNAL_CRC 0x84938628
// CRC секции .text Morrowind.exe 1.4.1313 (официальный патч Bethesda 1.4 для M+T, от 03.02.2003).
// Легаси-идентификатор из кода Angel Death (LEGACY_TRIBUNAL_CRC) оказался именно этим CRC —
// таблица адресов 1.4.1313 давно лежала в коде закомментированной (mw_layout.cpp, setup_tribunal_layout).
#define TRIBUNAL14_CRC 0x6E8390C1
// Старый CRC из кода Angel Death (0x6E8390C1) — теперь расшифрован: это 1.4.1313 (см. TRIBUNAL14_CRC).
#define LEGACY_TRIBUNAL_CRC 0x6E8390C1 // Morrowind+Tribunal exe 1.4.1313 (офиц. патч Bethesda); русская 1С-сборка 1.3.1029 = 0x84938628
#define BLOODMOON_CRC 0x385688af 
extern mw_version_t mw_version;
extern DWORD exe_crc;

extern DWORD* gamedatap;
extern DWORD con_hook_error_exit;
extern DWORD con_hook_normal_exit;
extern DWORD hook_addr_console;


extern void (*game_con_printf) (DWORD,char*,...);
extern void (*game_popup_print) (char*,DWORD ,DWORD );


//Движок диалогов
extern DWORD hook_addr_dictstr;
extern DWORD hook_addr_travel_printf;
extern DWORD hook_addr_alphavit_prn1;
extern DWORD hook_addr_alphavit_prn2;
extern DWORD hook_addr_alphavit_cmp;
extern DWORD hook_addr_checktopic;
extern DWORD hook_addr_mark_topic;
extern DWORD addr_char_convert_tbl1;
extern DWORD addr_char_convert_tbl2;
extern DWORD addr_page_break_str;

//конвертация журнала только для трибунала и бладмун
extern DWORD hook_addr_QuestsParse; 
extern DWORD addr_journal_parse;

//клавиатура
extern DWORD hook_addr_EnterChar;
extern DWORD hook_addr_EnterCharMultiString;
extern DWORD hook_addr_GetKeyData;

extern DWORD unarmored_fix_addr;
extern DWORD hook_addr_enter_menu;
extern DWORD hook_addr_leave_menu;
extern DWORD hook_addr_gameframe;
extern DWORD addr_update_ac;

//информация о предметах
extern DWORD hook_addr_item_info;
extern DWORD addr_item_info_normal_exit;
extern DWORD addr_item_info_my_exit;

extern UCHAR drive;
DWORD crc32( DWORD crc, PBYTE buf, int len );
BOOL DetectVersion();
//////////////////////////////////////////////////////////////////////