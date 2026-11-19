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
	// ФИКС СООБЩЕНИЙ ПОВЫШЕНИЯ УРОВНЯ ДЛЯ РУССКИХ 1С-СБОРОК — 1.2.0722 / 1.3.1029 / 1.6.1820.
	// В русской GMST-таблице записи sLevelUp (ID 683) и sLevel (ID 925) заполнены русскими
	// строками (Повышение уровня / Уровень), поэтому окно повышения уровня не находит
	// секцию [Level Up] в Morrowind.ini (имя секции английское) и сообщения уровня
	// (Вы понимаете, что до этого момента... и т.д.) НЕ показываются — подтверждено
	// геймплейно на 1.2.0722 и 1.3.1029 (HealthEngine2, фаза E).
	// Патч заменяет получение GMST-строк (push ID; call загрузчика) на прямые указатели
	// на английские строки "Level Up" и "Level", лежащие в данных exe: имена секции и ключей
	// (Level2..Level20) снова совпадают с Morrowind.ini, русские сообщения появляются.
	// Байты сверяются перед записью; на чужих exe узел пропускается с логом.
	// В 1.2.0722 загрузчик sub_40F900 вызывается из общих хвостов (jmp-форма), поэтому
	// патчатся сами хвосты (у каждого единственный xref) и сайт 0x616C12 прыжком на 0x617457.
	struct { mw_version_t ver; DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		// 1.6.1820 (Bloodmoon): sub_5D90A0, push ID; call sub_40F930
		{ MW_BLOODMOON, 0x005D9281, (BYTE*)"\x68\xAB\x02\x00\x00\xE8\xA5\x66\xE3\xFF", 10, (BYTE*)"\xB8\x38\x0E\x7A\x00\x90\x90\x90\x90\x90" }, // push 2ABh; call sub_40F930 -> mov eax, "Level Up"
		{ MW_BLOODMOON, 0x005D929D, (BYTE*)"\x68\x9D\x03\x00\x00\xE8\x89\x66\xE3\xFF", 10, (BYTE*)"\xB8\x7C\x35\x79\x00\x90\x90\x90\x90\x90" }, // push 39Dh; call sub_40F930 -> mov eax, "Level"
		// 1.3.1029 (Tribunal): загрузчик sub_40F910, call-форма
		{ MW_TRIBUNAL, 0x00612865, (BYTE*)"\x68\xAB\x02\x00\x00\xE8\xA1\xD0\xDF\xFF", 10, (BYTE*)"\xB8\x58\x7A\x79\x00\x90\x90\x90\x90\x90" }, // push 2ABh; call sub_40F910 -> mov eax, "Level Up" (0x797A58)
		{ MW_TRIBUNAL, 0x00613DCC, (BYTE*)"\x68\xAB\x02\x00\x00\xE8\x3A\xBB\xDF\xFF", 10, (BYTE*)"\xB8\x58\x7A\x79\x00\x90\x90\x90\x90\x90" }, // то же
		{ MW_TRIBUNAL, 0x0061E502, (BYTE*)"\x68\x9D\x03\x00\x00\xE8\x04\x14\xDF\xFF", 10, (BYTE*)"\xB8\x57\xDC\x76\x00\x90\x90\x90\x90\x90" }, // push 39Dh; call sub_40F910 -> mov eax, "Level" (0x76DC57)
		// 1.2.0722 (ваниль): загрузчик sub_40F900; jmp-форма — патчим общие хвосты (xref единственный)
		{ MW_MORROWIND, 0x00584098, (BYTE*)"\x8B\x0D\x9C\x67\x7B\x00\xE8\x5D\xB8\xE8\xFF", 11, (BYTE*)"\xB8\xF8\x26\x79\x00\x90\x90\x90\x90\x90\x90" }, // mov ecx,dword_7B679C; call sub_40F900 -> mov eax, "Level Up" (0x7926F8)
		{ MW_MORROWIND, 0x0058447F, (BYTE*)"\x8B\x0D\x9C\x67\x7B\x00\xE8\x76\xB4\xE8\xFF", 11, (BYTE*)"\xB8\xF8\x26\x79\x00\x90\x90\x90\x90\x90\x90" }, // то же
		{ MW_MORROWIND, 0x00616C12, (BYTE*)"\x68\x9D\x03\x00\x00\xE9\x30\x08\x00\x00", 10, (BYTE*)"\xB8\x17\x8C\x76\x00\xE9\x3B\x08\x00\x00" }, // push 39Dh; jmp loc_61744C -> mov eax, "Level" (0x768C17); jmp 0x617457 (после call)
	};
	for (int i = 0; i < sizeof(p) / sizeof(p[0]); i++)
	{
		if (mw_version != p[i].ver)
			continue;
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG("FixLevelUpMessages: байты по 0x%08X не совпали - узел пропущен.", p[i].addr);
	}
}
//////////////////////////////////////////////////////////////////////
