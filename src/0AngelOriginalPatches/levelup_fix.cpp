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
	// Окно уровня собирает имя ini-секции и ключа из GMST-строк: секция = GMST("sLevelUp"),
	// ключ = sprintf("%s%d", GMST("sLevel"), уровень+1), затем GetPrivateProfileStringA по
	// ".\\Morrowind.ini". В русских esm эти GMST заполнены русскими строками
	// ("Повышение уровня" / "Уровень"), поэтому имя секции и ключи не совпадают с английскими
	// [Level Up] / Level2..Level20 в Morrowind.ini — сообщения не показываются
	// (подтверждено геймплейно на 1.2.0722 и 1.3.1029, HealthEngine2, фаза E).
	// Патч заменяет загрузку GMST-строк (mov ecx, gamedatap; push ID; call загрузчика) на
	// прямые указатели на английские строки "Level Up" и "Level" из данных exe — совпадение
	// восстанавливается, русские тексты сообщений показываются.
	// Точки патча — ТОЛЬКО внутри функции окна повышения уровня (1.2 sub_5C9880,
	// 1.3 sub_5D08D0, 1.6 sub_5D90A0); push ID в tooltip-функциях не трогаем (там это подписи
	// "Уровень <атрибут>"). Заголовок окна (GMST 672/674/678) остаётся русским.
	// Байты сверяются перед записью; на чужих exe узел пропускается с логом.
	struct { mw_version_t ver; DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		// 1.6.1820 (Bloodmoon): sub_5D90A0, push ID; call sub_40F930
		{ MW_BLOODMOON, 0x005D9281, (BYTE*)"\x68\xAB\x02\x00\x00\xE8\xA5\x66\xE3\xFF", 10, (BYTE*)"\xB8\x38\x0E\x7A\x00\x90\x90\x90\x90\x90" }, // push 2ABh; call sub_40F930 -> mov eax, "Level Up"
		{ MW_BLOODMOON, 0x005D929D, (BYTE*)"\x68\x9D\x03\x00\x00\xE8\x89\x66\xE3\xFF", 10, (BYTE*)"\xB8\x7C\x35\x79\x00\x90\x90\x90\x90\x90" }, // push 39Dh; call sub_40F930 -> mov eax, "Level"
		// 1.3.1029 (Tribunal): sub_5D08D0 (окно уровня), загрузчик sub_40F910
		{ MW_TRIBUNAL, 0x005D0AAB, (BYTE*)"\x8B\x0D\x1C\xCE\x7B\x00\x68\xA7\x02\x00\x00\xE8\x55\xEE\xE3\xFF", 16, (BYTE*)"\xB8\x58\x7A\x79\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // секция: GMST(679) -> mov eax, "Level Up" (0x797A58)
		{ MW_TRIBUNAL, 0x005D0AC7, (BYTE*)"\x8B\x0D\x1C\xCE\x7B\x00\x68\x98\x03\x00\x00\xE8\x39\xEE\xE3\xFF", 16, (BYTE*)"\xB8\x57\xDC\x76\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // ключ: GMST(920) -> mov eax, "Level" (0x76DC57)
		// 1.2.0722 (ваниль): sub_5C9880 (окно уровня), загрузчик sub_40F900
		{ MW_MORROWIND, 0x005C9A5B, (BYTE*)"\x8B\x0D\x9C\x67\x7B\x00\x68\xA5\x02\x00\x00\xE8\x95\x5E\xE4\xFF", 16, (BYTE*)"\xB8\xF8\x26\x79\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // секция: GMST(677) -> mov eax, "Level Up" (0x7926F8)
		{ MW_MORROWIND, 0x005C9A77, (BYTE*)"\x8B\x0D\x9C\x67\x7B\x00\x68\x8F\x03\x00\x00\xE8\x79\x5E\xE4\xFF", 16, (BYTE*)"\xB8\x17\x8C\x76\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // ключ: GMST(911) -> mov eax, "Level" (0x768C17)
		// WIDTH FIX (HealthEngine2): attr columns 150->185 AND window 400->470, so "Привлекательность 40" fits without pushing right column off-screen.
		{ MW_BLOODMOON, 0x005D92C9, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // maxWidth window 400 -> 470
		{ MW_BLOODMOON, 0x005D92DD, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth window
		{ MW_BLOODMOON, 0x005D954F, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth multiplier row
		{ MW_BLOODMOON, 0x005D9890, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" }, // attr col mov eax,96h -> B9h
		{ MW_BLOODMOON, 0x005D991F, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_BLOODMOON, 0x005D9D66, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_BLOODMOON, 0x005D9D9E, (BYTE*)"\xC7\x44\x24\x18\x96\x00\x00\x00", 8, (BYTE*)"\xC7\x44\x24\x18\xB9\x00\x00\x00" }, // attr col mov [esp+18h],96h -> B9h
		{ MW_TRIBUNAL, 0x005D0AF9, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // maxWidth window 400 -> 470
		{ MW_TRIBUNAL, 0x005D0B0D, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth window
		{ MW_TRIBUNAL, 0x005D0D7F, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth multiplier row
		{ MW_TRIBUNAL, 0x005D10C0, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" }, // attr col mov eax,96h -> B9h
		{ MW_TRIBUNAL, 0x005D114F, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_TRIBUNAL, 0x005D1596, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_TRIBUNAL, 0x005D15CE, (BYTE*)"\xC7\x44\x24\x18\x96\x00\x00\x00", 8, (BYTE*)"\xC7\x44\x24\x18\xB9\x00\x00\x00" }, // attr col mov [esp+18h],96h -> B9h
		// 1.4.1313 (Tribunal, патч 1.4): sub_5D33B0 (окно уровня, +0x2AE0 от 1.3), загрузчик sub_40F950
		{ MW_TRIBUNAL14, 0x005D358B, (BYTE*)"\x8B\x0D\x1C\xE1\x7B\x00\x68\xA7\x02\x00\x00\xE8\xB5\xC3\xE3\xFF", 16, (BYTE*)"\xB8\x68\x8B\x79\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // секция: GMST(679) -> mov eax, "Level Up" (0x798B68)
		{ MW_TRIBUNAL14, 0x005D35A7, (BYTE*)"\x8B\x0D\x1C\xE1\x7B\x00\x68\x98\x03\x00\x00\xE8\x99\xC3\xE3\xFF", 16, (BYTE*)"\xB8\x17\xED\x76\x00\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90\x90" }, // ключ: GMST(920) -> mov eax, "Level" (0x76ED17)
		{ MW_TRIBUNAL14, 0x005D35D9, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // maxWidth window 400 -> 470
		{ MW_TRIBUNAL14, 0x005D35ED, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth window
		{ MW_TRIBUNAL14, 0x005D385F, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth multiplier row
		{ MW_TRIBUNAL14, 0x005D3BA0, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" }, // attr col mov eax,96h -> B9h
		{ MW_TRIBUNAL14, 0x005D3C2F, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_TRIBUNAL14, 0x005D4076, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_TRIBUNAL14, 0x005D40AE, (BYTE*)"\xC7\x44\x24\x18\x96\x00\x00\x00", 8, (BYTE*)"\xC7\x44\x24\x18\xB9\x00\x00\x00" }, // attr col mov [esp+18h],96h -> B9h
		{ MW_MORROWIND, 0x005C9AA9, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // maxWidth window 400 -> 470
		{ MW_MORROWIND, 0x005C9ABD, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth window
		{ MW_MORROWIND, 0x005C9D2F, (BYTE*)"\xB8\x90\x01\x00\x00", 5, (BYTE*)"\xB8\xD6\x01\x00\x00" }, // autoWidth multiplier row
		{ MW_MORROWIND, 0x005CA070, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" }, // attr col mov eax,96h -> B9h
		{ MW_MORROWIND, 0x005CA0FF, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_MORROWIND, 0x005CA541, (BYTE*)"\xB8\x96\x00\x00\x00", 5, (BYTE*)"\xB8\xB9\x00\x00\x00" },
		{ MW_MORROWIND, 0x005CA579, (BYTE*)"\xC7\x44\x24\x18\x96\x00\x00\x00", 8, (BYTE*)"\xC7\x44\x24\x18\xB9\x00\x00\x00" }, // attr col mov [esp+18h],96h -> B9h
	};
	for (int i = 0; i < sizeof(p) / sizeof(p[0]); i++)
	{
		if (mw_version != p[i].ver)
			continue;
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("FixLevelUpMessages: байты по 0x%08X не совпали - узел пропущен.", "FixLevelUpMessages: bytes at 0x%08X did not match - node skipped."), p[i].addr);
	}
}
//////////////////////////////////////////////////////////////////////
