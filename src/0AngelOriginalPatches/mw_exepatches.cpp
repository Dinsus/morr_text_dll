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
// $Id: mw_exepatches.cpp,v 1.1 2005-09-06 19:02:30 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
// src/0AngelOriginalPatches/mw_exepatches.cpp
// -------------------------------------------------------------------
// $Id: mw_exepatches.cpp,v 1.1 2005-09-15 17:20:13 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include "Headers_2HelperFunctions/CodeVerifier.h"

// Снятие проверки диска и фильмов с CD в Morrowind 1.2.0722 (ваниль 1С).
// A) В _WinMain@16 (0x416B30) ДВА каскада проверок:
//  1) скан приводов: если диск с AutoRunMorrowind.exe не найден (или приводов
//     нет вообще), игра показывает "Unable to find a CD-ROM/DVD drive..." и выходит;
//  2) проверка флага byte_7B6D4C: MessageBox "Morrowind CD Not Found" + повторный скан.
// Каждый узел заменяем так, чтобы результат всегда считался успешным:
//  - 0x416B8B: jz loc_416BEA -> NOP (пустой список приводов не ведёт к ошибке);
//  - 0x416BE2: mov al,[esp+13h] -> mov al,1 (флаг "диск найден" = истина);
//  - 0x416C5B: mov al,byte_7B6D4C -> mov al,1 (вторая проверка пройдена).
// B) Видеоплеер sub_424500 ищет .bik ТОЛЬКО на CD ("%c:\Video\%s") и при
//    неудаче зовёт sub_4720A0 (MessageBox + ExitProcess). Фильмы в ванильной
//    установке 1С на диске отсутствуют, поэтому провал BinkOpen должен молча
//    пропускать ролик, а не убивать игру:
//  - 0x424578: call sub_4720A0 -> NOP (путь состояния 1: после него код сам
//    пишет [esi+4Ch]=1 и выходит - ролик просто не запускается);
//  - 0x424581: [esi+4Ch]=1 -> [esi+4Ch]=5 (состояние "готово", чтобы плеер
//    не зациклился на повторной загрузке того же фильма);
//  - 0x4246F9: call sub_4720A0 -> NOP (путь состояний 2/3: ролик не ставится
//    в очередь, плеер продолжает с уже играющим).
// Байты сверяются перед записью.
static void NoCDPatchVanilla()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x00416B8B, (BYTE*)"\x74\x5D", 2, (BYTE*)"\x90\x90" },                    // jz -> nop
		{ 0x00416BE2, (BYTE*)"\x8A\x44\x24\x13", 4, (BYTE*)"\xB0\x01\x90\x90" },    // mov al,1
		{ 0x00416C5B, (BYTE*)"\xA0\x4C\x6D\x7B\x00", 5, (BYTE*)"\xB0\x01\x90\x90\x90" },
		{ 0x00424578, (BYTE*)"\xE8\x23\xDB\x04\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_4720A0 -> nop
		{ 0x00424581, (BYTE*)"\xC7\x46\x4C\x01\x00\x00\x00", 7, (BYTE*)"\xC7\x46\x4C\x05\x00\x00\x00" }, // state 1 -> 5
		{ 0x004246F9, (BYTE*)"\xE8\xA2\xD9\x04\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_4720A0 -> nop
	};
	for (int i = 0; i < 6; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("NoCDPatchVanilla: байты по 0x%08X не совпали - узел пропущен.", "NoCDPatchVanilla: bytes at 0x%08X did not match - node skipped."), p[i].addr);
	}
}

// Отключение проверки диска и пропуск роликов с CD в Morrowind+Tribunal 1.3.1029 (1С).
// Найдено через IDA (структурно то же, что в ванили 1.2.0722, но адреса свои):
// A) _WinMain (функция проверки CD, начинается с FindWindowA "Morrowind"):
//   - 0x416BAB: jz loc_416C0A -> NOP (пустой список дисков: пропускаем ветку ошибки);
//   - 0x416C02: mov al,[esp+13h] -> mov al,1 (var_59: "диск найден" = истина);
//   - 0x416C7B: mov al,byte_7BD3CC -> mov al,1 (пропуск каскада "Insert the Morrowind CD.").
// B) Видеоплеер sub_424540 ищет .bik только на CD ("%c:\Video\%s", byte_7BD3CC)
//    и при неудаче зовёт sub_4725E0 (сообщение об ошибке); после NOP вызова
//    плеер молча пропускает ролик:
//   - 0x4245B8: call sub_4725E0 -> NOP (ветка состояния 1);
//   - 0x4245C1: mov [esi+4Ch],1 -> mov [esi+4Ch],5 (состояние 1->5, без ретрая);
//   - 0x424739: call sub_4725E0 -> NOP (ветка состояний 2/3: ролик не ставится в очередь).
static void NoCDPatchTribunal()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x00416BAB, (BYTE*)"\x74\x5D", 2, (BYTE*)"\x90\x90" },                        // jz -> nop
		{ 0x00416C02, (BYTE*)"\x8A\x44\x24\x13", 4, (BYTE*)"\xB0\x01\x90\x90" },    // mov al,1
		{ 0x00416C7B, (BYTE*)"\xA0\xCC\xD3\x7B\x00", 5, (BYTE*)"\xB0\x01\x90\x90\x90" },
		{ 0x004245B8, (BYTE*)"\xE8\x23\xE0\x04\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_4725E0 -> nop
		{ 0x004245C1, (BYTE*)"\xC7\x46\x4C\x01\x00\x00\x00", 7, (BYTE*)"\xC7\x46\x4C\x05\x00\x00\x00" }, // state 1 -> 5
		{ 0x00424739, (BYTE*)"\xE8\xA2\xDE\x04\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_4725E0 -> nop
	};
	for (int i = 0; i < 6; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("NoCDPatchTribunal: байты по 0x%08X не совпали - патч пропущен.", "NoCDPatchTribunal: bytes at 0x%08X did not match - patch skipped."), p[i].addr);
	}
}

// Отключение проверки диска и пропуск роликов с CD в Morrowind+Tribunal 1.4.1313
// (официальный патч Bethesda 1.4). Найдено через IDA (те же узлы, что в 1.3.1029,
// сдвиги неравномерные: функция диска 0x416BD0 (+0x80 от 1.3 0x416B50), плеер
// sub_424580 (+0x40 от 1.3 sub_424540), буква CD byte_7BE6CC).
// См. docs/phase-mt/tribunal-1.4.1313-layout.md.
static void NoCDPatchTribunal14()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x00416C2B, (BYTE*)"\x74\x5D", 2, (BYTE*)"\x90\x90" },                        // jz -> nop
		{ 0x00416C82, (BYTE*)"\x8A\x44\x24\x13", 4, (BYTE*)"\xB0\x01\x90\x90" },    // mov al,1
		{ 0x00416CFB, (BYTE*)"\xA0\xCC\xE6\x7B\x00", 5, (BYTE*)"\xB0\x01\x90\x90\x90" },
		{ 0x004245F8, (BYTE*)"\xE8\x73\x02\x05\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_474870 -> nop
		{ 0x00424601, (BYTE*)"\xC7\x46\x4C\x01\x00\x00\x00", 7, (BYTE*)"\xC7\x46\x4C\x05\x00\x00\x00" }, // state 1 -> 5
		{ 0x00424779, (BYTE*)"\xE8\xF2\x00\x05\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_474870 -> nop
	};
	for (int i = 0; i < 6; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("NoCDPatchTribunal14: байты по 0x%08X не совпали - патч пропущен.", "NoCDPatchTribunal14: bytes at 0x%08X did not match - patch skipped."), p[i].addr);
	}
}

// Локальный путь роликов для ванили 1.2.0722 и Tribunal 1.3.1029.
// Плееры этих exe ищут .bik ТОЛЬКО на CD ("%c:\Video\%s", буква из
// byte_7B6D4C/byte_7BD3CC); локальную папку Data Files\Video умеет только
// плеер 1.6.1820. Порт: снимаем jz-пропуск при отсутствии буквы CD и
// подменяем call ds:sprintf хуком, который пишет локальный путь.
// При отсутствии ролика срабатывают уже существующие узлы NoCDPatch*:
// NOP диалога об ошибке и state 1 -> 5 (ролик молча пропускается).
static void PRIVATE MoviePathFill( char *buf, const char *name )
{
	// Буфер игры - объектный scratch (unk_7BB348/unk_7C1AB8 + 512), места достаточно.
	if ( buf && name )
		sprintf( buf, "Data Files\\Video\\%s", name );
}

void __declspec( naked ) MoviePathSTUB(  )
{
	__asm {
		nop
		nop
		nop
		nop
		nop
		nop                                 // 6 байт под оригинальный call ds:sprintf
		pushad
		mov eax, [esp + 36]                 // [esp+32+4] = буфер (1-й аргумент sprintf)
		mov ecx, [esp + 48]                 // [esp+32+16] = имя ролика (4-й аргумент)
		push ecx
		push eax
		call MoviePathFill
		add esp, 8
		popad
		ret
	}
}

static void MoviePathPatchVanilla()
{
	// Включаем ветки плеера без CD: вместо byte_7B6D4C всегда буква 'C'.
	// jz-переходы НЕ трогаем: при al!=0 ветки исполняются штатно.
	if ( VerifyBytes( 0x00424545, (BYTE*)"\xA0\x4C\x6D\x7B\x00", 5 ) )
		newmemcpy( 0x00424545, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchVanilla: байты по 0x00424545 не совпали - узел пропущен.", "MoviePathPatchVanilla: bytes at 0x00424545 did not match - node skipped." ) );
	if ( VerifyBytes( 0x004246C6, (BYTE*)"\xA0\x4C\x6D\x7B\x00", 5 ) )
		newmemcpy( 0x004246C6, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchVanilla: байты по 0x004246C6 не совпали - узел пропущен.", "MoviePathPatchVanilla: bytes at 0x004246C6 did not match - node skipped." ) );
	// Хуки sprintf: оригинал НЕ исполняется (в ветке 2/3 буква передаётся как %s - опасно),
	// стаб сразу пишет "Data Files\Video\<имя>" в буфер.
	if ( VerifyBytes( 0x00424559, (BYTE*)"\xFF\x15\x6C\x82\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x00424559, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchVanilla: байты по 0x00424559 не совпали - узел пропущен.", "MoviePathPatchVanilla: bytes at 0x00424559 did not match - node skipped." ) );
	if ( VerifyBytes( 0x004246DC, (BYTE*)"\xFF\x15\x6C\x82\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x004246DC, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchVanilla: байты по 0x004246DC не совпали - узел пропущен.", "MoviePathPatchVanilla: bytes at 0x004246DC did not match - node skipped." ) );
}

static void MoviePathPatchTribunal()
{
	if ( VerifyBytes( 0x00424585, (BYTE*)"\xA0\xCC\xD3\x7B\x00", 5 ) )
		newmemcpy( 0x00424585, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal: байты по 0x00424585 не совпали - узел пропущен.", "MoviePathPatchTribunal: bytes at 0x00424585 did not match - node skipped." ) );
	if ( VerifyBytes( 0x00424706, (BYTE*)"\xA0\xCC\xD3\x7B\x00", 5 ) )
		newmemcpy( 0x00424706, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal: байты по 0x00424706 не совпали - узел пропущен.", "MoviePathPatchTribunal: bytes at 0x00424706 did not match - node skipped." ) );
	if ( VerifyBytes( 0x00424599, (BYTE*)"\xFF\x15\x74\xE2\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x00424599, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal: байты по 0x00424599 не совпали - узел пропущен.", "MoviePathPatchTribunal: bytes at 0x00424599 did not match - node skipped." ) );
	if ( VerifyBytes( 0x0042471C, (BYTE*)"\xFF\x15\x74\xE2\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x0042471C, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal: байты по 0x0042471C не совпали - узел пропущен.", "MoviePathPatchTribunal: bytes at 0x0042471C did not match - node skipped." ) );
}

// Локальный путь роликов для Morrowind+Tribunal 1.4.1313.
// Те же 4 узла, что в 1.3.1029, но буква CD byte_7BE6CC и sprintf IAT 0x73F274.
static void MoviePathPatchTribunal14()
{
	if ( VerifyBytes( 0x004245C5, (BYTE*)"\xA0\xCC\xE6\x7B\x00", 5 ) )
		newmemcpy( 0x004245C5, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal14: байты по 0x004245C5 не совпали - узел пропущен.", "MoviePathPatchTribunal14: bytes at 0x004245C5 did not match - node skipped." ) );
	if ( VerifyBytes( 0x00424746, (BYTE*)"\xA0\xCC\xE6\x7B\x00", 5 ) )
		newmemcpy( 0x00424746, (DWORD)"\xB0\x43\x90\x90\x90", 5 ); // mov al,'C'
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal14: байты по 0x00424746 не совпали - узел пропущен.", "MoviePathPatchTribunal14: bytes at 0x00424746 did not match - node skipped." ) );
	if ( VerifyBytes( 0x004245D9, (BYTE*)"\xFF\x15\x74\xF2\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x004245D9, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal14: байты по 0x004245D9 не совпали - узел пропущен.", "MoviePathPatchTribunal14: bytes at 0x004245D9 did not match - node skipped." ) );
	if ( VerifyBytes( 0x0042475C, (BYTE*)"\xFF\x15\x74\xF2\x73\x00", 6 ) )
		ReplaceCode( INST_CALL, 0x0042475C, ( DWORD ) &MoviePathSTUB, 6 );
	else
		ANGEL_LOG( TEXT_RUEN( "MoviePathPatchTribunal14: байты по 0x0042475C не совпали - узел пропущен.", "MoviePathPatchTribunal14: bytes at 0x0042475C did not match - node skipped." ) );
}


static void NoCDPatchBloodmoon()
{
	// Снятие проверки диска в Morrowind 1.6.1820 (1С, GOTY-exe; тот же exe у M+B и M+T+B).
	// В _WinMain (функция с FindWindowA "Morrowind", 0x416B80) ДВА каскада:
	//  1) скан приводов: если диск с AutoRunMorrowind.exe не найден, игра показывает
	//     "Unable to find a CD-ROM/DVD drive..." и выходит (var_59 на [esp+13h]);
	//  2) проверка byte_7C6D8C (буква CD): MessageBox "Insert the Morrowind CD." Retry/Cancel.
	// Узлы (байты сверяются перед записью):
	//  - 0x416E6B: jz loc_416ECA -> NOP (пустой список приводов не ведёт к ошибке);
	//  - 0x416EC2: mov al,[esp+13h] -> mov al,1 (флаг "диск найден" = истина);
	//  - 0x416F3B: mov al,byte_7C6D8C -> mov al,1 (каскад "Insert the Morrowind CD." пройден).
	// Дополнительно: видеоплеер sub_424CD0 при отсутствии ролика ставит [esi+4Ch]=1
	// (состояние "загрузка") и будет переспрашивать тот же ролик каждый кадр; меняем
	// состояние на 5 ("готово"), чтобы отсутствующий ролик молча пропускался:
	//  - 0x424D75: mov [esi+4Ch],1 -> mov [esi+4Ch],5.
	// Вызовы sub_477400 (движковый диалог "Could not find the movie file %s.\nContinue running executable?") в обеих
	// ветках плеера глушим NOP'ом: отсутствующий ролик пропускается молча, без окна предупреждения.
	// Фильмы в установке есть (Data Files\Video), поэтому локальный путь плеера работает.
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x00416E6B, (BYTE*)"\x74\x5D", 2, (BYTE*)"\x90\x90" },                    // jz -> nop
		{ 0x00416EC2, (BYTE*)"\x8A\x44\x24\x13", 4, (BYTE*)"\xB0\x01\x90\x90" },    // mov al,1
		{ 0x00416F3B, (BYTE*)"\xA0\x8C\x6D\x7C\x00", 5, (BYTE*)"\xB0\x01\x90\x90\x90" },
		{ 0x00424D75, (BYTE*)"\xC7\x46\x4C\x01\x00\x00\x00", 7, (BYTE*)"\xC7\x46\x4C\x05\x00\x00\x00" }, // state 1 -> 5
		{ 0x00424D6C, (BYTE*)"\xE8\x8F\x26\x05\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_477400 (диалог) -> nop, ветка state 1
		{ 0x00424F11, (BYTE*)"\xE8\xEA\x24\x05\x00", 5, (BYTE*)"\x90\x90\x90\x90\x90" }, // call sub_477400 -> nop, ветка state 2/3
	};
	for (int i = 0; i < 6; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("NoCDPatchBloodmoon: байты по 0x%08X не совпали - узел пропущен.", "NoCDPatchBloodmoon: bytes at 0x%08X did not match - node skipped."), p[i].addr);
	}
}

// Поддержка HD-роликов (например, mw_logo.bik 1280x720 из GOTY-набора 1С).
// Конвейер видео в exe 1.6.1820 жёстко рассчитан на 640x480:
//   - буфер кадра выделяется 0x12C000 байт (640*480*4) и обнуляется на 0x4B000 DWORD;
//   - BinkCopyToBuffer вызывается с destheight=480 и destpitch=2560 (640*4).
// Для ролика 1280x720 bink пишет 5120 байт на строку и переполняет буфер ->
// краш 0xC0000005 внутри binkw32.dll (проверено по WER: binkw32.dll+0x1D35E/0x20DF3).
// Morrowind Code Patch решает это теми же четырьмя узлами (сверено с MCP-exe):
//   - 0x64F748: malloc 0x12C000 -> 0x800000 (8 МБ);
//   - 0x64F75C: memset 0x4B000 -> 0x200000 DWORD;
//   - 0x64F7E8: destheight 0x1E0 -> 0x400 (1024);
//   - 0x64F7ED: destpitch 0xA00 -> 0x2000 (8192).
// Если байты уже изменены (например, MCP) - узлы пропускаются с логом.
static void VideoPatchBloodmoon()
{
	// Поддержка HD-роликов (mw_logo.bik 1280x720 из GOTY-набора 1С).
	// Конвейер видео exe 1.6.1820 рассчитан на мелкий кадр: буфер 0x12C000 байт
	// (640*480*4), BinkCopyToBuffer(destheight=480, destpitch=2560), цикл копирования
	// строк на 0x100 итераций с шагом 0x800, объект-текстура 256x512 (push 100h/200h).
	// Для 720p bink пишет 5120 б/строку -> переполнение буфера -> краш 0xC0000005
	// в binkw32.dll (WER: binkw32.dll+0x1D35E/0x20DF3). Morrowind Code Patch чинит
	// это 14 узлами (полный байтовый дифф региона 0x64F000-0x650000 чистый vs MCP exe):
	//  A) конструктор видеообъекта sub_64F5B0: размер текстуры 256x512 -> 1024x2048;
	//  B) буфер кадра: malloc 1.2МБ -> 8МБ, memset 0x4B000 -> 0x200000 DWORD,
	//     BinkCopyToBuffer: destheight 480 -> 1024, destpitch 2560 -> 8192;
	//  C) цикл копирования строк sub_64F7C0: 0x100 -> 0x400 итераций, шаг 0x800 -> 0x2000,
	//     второй копирующий блок (stride 512) выброшен (dec eax / jnz / jmp);
	//  D) [esi+8]==NULL: jz loc_64FA01 -> jmp loc_64FBFD (пропуск блока текстуры);
	//  E) вторая функция рендера (0x64FC30+): 256x512 -> 1024x2048, jnz -> nop+jmp.
	// Если байты уже изменены (MCP) - узлы пропускаются с логом.
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x0064F5DF, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" }, // A: ширина текстуры 0x100 -> 0x400
		{ 0x0064F5E4, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" }, // A: высота текстуры 0x200 -> 0x800
		{ 0x0064F748, (BYTE*)"\x68\x00\xC0\x12\x00", 5, (BYTE*)"\x68\x00\x00\x80\x00" }, // B: malloc 1.2МБ -> 8МБ
		{ 0x0064F75C, (BYTE*)"\xB9\x00\xB0\x04\x00", 5, (BYTE*)"\xB9\x00\x00\x20\x00" }, // B: memset 0x4B000 -> 0x200000 DWORD
		{ 0x0064F7E8, (BYTE*)"\x68\xE0\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" }, // B: destheight 480 -> 1024
		{ 0x0064F7ED, (BYTE*)"\x68\x00\x0A\x00\x00", 5, (BYTE*)"\x68\x00\x20\x00\x00" }, // B: destpitch 2560 -> 8192
		{ 0x0064F885, (BYTE*)"\xB8\x00\x01\x00\x00", 5, (BYTE*)"\xB8\x00\x04\x00\x00" }, // C: счётчик строк 0x100 -> 0x400
		{ 0x0064F8AA, (BYTE*)"\x81\xC6\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC6\x00\x20\x00\x00" }, // C: шаг esi 0x800 -> 0x2000
		{ 0x0064F8B2, (BYTE*)"\x81\xC3\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC3\x00\x20\x00\x00" }, // C: шаг ebx 0x800 -> 0x2000
		{ 0x0064F8BF, (BYTE*)"\x8B\xF3\x8B\xFD\xF3", 5, (BYTE*)"\x48\x75\xC8\xEB\x17" }, // C: второй копирующий блок -> dec eax / jnz / jmp
		{ 0x0064FC43, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" }, // E: ширина 0x100 -> 0x400
		{ 0x0064FC48, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" }, // E: высота 0x200 -> 0x800
		{ 0x0064FC71, (BYTE*)"\x0F\x85\x94\x01\x00\x00", 6, (BYTE*)"\x90\xE9\x94\x01\x00\x00" }, // E: jnz loc_64FE0B -> nop + jmp loc_64FE0B
	};
	for (int i = 0; i < 13; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("VideoPatchBloodmoon: байты по 0x%08X не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchBloodmoon: bytes at 0x%08X did not match (possibly already patched by MCP) - node skipped."), p[i].addr);
	}
	// Особый случай: jz с rel32=0xF5 (6 байт: 0F 84 F5 00 00 00) -> jmp с rel32=0x2F2
	// (5 байт: E9 F2 02 00 00); 6-й байт (00) остаётся, он и так был 00.
	if (VerifyBytes(0x0064F906, (BYTE*)"\x0F\x84\xF5\x00\x00\x00", 6))
		newmemcpy(0x0064F906, (DWORD)"\xE9\xF2\x02\x00\x00", 5);
	else
		ANGEL_LOG(TEXT_RUEN("VideoPatchBloodmoon: байты по 0x0064F906 не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchBloodmoon: bytes at 0x0064F906 did not match (possibly already patched by MCP) - node skipped."));
}

// Поддержка HD-роликов (mw_logo.bik 1280x720 из GOTY-набора 1С) в 1.2.0722.
// Конвейер видео идентичен 1.6.1820 (те же 14 узлов Morrowind Code Patch,
// только адреса другие). Без патча bink переполняет буфер 640x480 и игра
// падает (0xC0000005). Если байты уже изменены (MCP) - узлы пропускаются с логом.
static void VideoPatchVanilla()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x0063C84F, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x0063C854, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x0063C9B8, (BYTE*)"\x68\x00\xC0\x12\x00", 5, (BYTE*)"\x68\x00\x00\x80\x00" },
		{ 0x0063C9CC, (BYTE*)"\xB9\x00\xB0\x04\x00", 5, (BYTE*)"\xB9\x00\x00\x20\x00" },
		{ 0x0063CA58, (BYTE*)"\x68\xE0\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x0063CA5D, (BYTE*)"\x68\x00\x0A\x00\x00", 5, (BYTE*)"\x68\x00\x20\x00\x00" },
		{ 0x0063CAF5, (BYTE*)"\xB8\x00\x01\x00\x00", 5, (BYTE*)"\xB8\x00\x04\x00\x00" },
		{ 0x0063CB1A, (BYTE*)"\x81\xC6\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC6\x00\x20\x00\x00" },
		{ 0x0063CB22, (BYTE*)"\x81\xC3\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC3\x00\x20\x00\x00" },
		{ 0x0063CB2F, (BYTE*)"\x8B\xF3\x8B\xFD\xF3", 5, (BYTE*)"\x48\x75\xC8\xEB\x17" },
		{ 0x0063CEB3, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x0063CEB8, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x0063CEE1, (BYTE*)"\x0F\x85\x94\x01\x00\x00", 6, (BYTE*)"\x90\xE9\x94\x01\x00\x00" },
	};
	for (int i = 0; i < 13; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("VideoPatchVanilla: байты по 0x%08X не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchVanilla: bytes at 0x%08X did not match (possibly already patched by MCP) - node skipped."), p[i].addr);
	}
	// Особый случай: jz с rel32=0xF5 (6 байт: 0F 84 F5 00 00 00) -> jmp с rel32=0x2F2
	// (5 байт: E9 F2 02 00 00); 6-й байт (00) остаётся, он и так был 00.
	if (VerifyBytes(0x0063CB76, (BYTE*)"\x0F\x84\xF5\x00\x00\x00", 6))
		newmemcpy(0x0063CB76, (DWORD)"\xE9\xF2\x02\x00\x00", 5);
	else
		ANGEL_LOG(TEXT_RUEN("VideoPatchVanilla: байты по 0x0063CB76 не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchVanilla: bytes at 0x0063CB76 did not match (possibly already patched by MCP) - node skipped."));
}
// Поддержка HD-роликов (mw_logo.bik 1280x720 из GOTY-набора 1С) в 1.3.1029.
// Конвейер видео идентичен 1.6.1820 (те же 14 узлов Morrowind Code Patch,
// только адреса другие). Без патча bink переполняет буфер 640x480 и игра
// падает (0xC0000005). Если байты уже изменены (MCP) - узлы пропускаются с логом.
static void VideoPatchTribunal()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x006468EF, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x006468F4, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x00646A58, (BYTE*)"\x68\x00\xC0\x12\x00", 5, (BYTE*)"\x68\x00\x00\x80\x00" },
		{ 0x00646A6C, (BYTE*)"\xB9\x00\xB0\x04\x00", 5, (BYTE*)"\xB9\x00\x00\x20\x00" },
		{ 0x00646AF8, (BYTE*)"\x68\xE0\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x00646AFD, (BYTE*)"\x68\x00\x0A\x00\x00", 5, (BYTE*)"\x68\x00\x20\x00\x00" },
		{ 0x00646B95, (BYTE*)"\xB8\x00\x01\x00\x00", 5, (BYTE*)"\xB8\x00\x04\x00\x00" },
		{ 0x00646BBA, (BYTE*)"\x81\xC6\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC6\x00\x20\x00\x00" },
		{ 0x00646BC2, (BYTE*)"\x81\xC3\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC3\x00\x20\x00\x00" },
		{ 0x00646BCF, (BYTE*)"\x8B\xF3\x8B\xFD\xF3", 5, (BYTE*)"\x48\x75\xC8\xEB\x17" },
		{ 0x00646F53, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x00646F58, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x00646F81, (BYTE*)"\x0F\x85\x94\x01\x00\x00", 6, (BYTE*)"\x90\xE9\x94\x01\x00\x00" },
	};
	for (int i = 0; i < 13; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("VideoPatchTribunal: байты по 0x%08X не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchTribunal: bytes at 0x%08X did not match (possibly already patched by MCP) - node skipped."), p[i].addr);
	}
	// Особый случай: jz с rel32=0xF5 (6 байт: 0F 84 F5 00 00 00) -> jmp с rel32=0x2F2
	// (5 байт: E9 F2 02 00 00); 6-й байт (00) остаётся, он и так был 00.
	if (VerifyBytes(0x00646C16, (BYTE*)"\x0F\x84\xF5\x00\x00\x00", 6))
		newmemcpy(0x00646C16, (DWORD)"\xE9\xF2\x02\x00\x00", 5);
	else
		ANGEL_LOG(TEXT_RUEN("VideoPatchTribunal: байты по 0x00646C16 не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchTribunal: bytes at 0x00646C16 did not match (possibly already patched by MCP) - node skipped."));
}

// Поддержка HD-роликов (mw_logo.bik 1280x720 из GOTY-набора 1С) в 1.4.1313.
// Конвейер видео идентичен 1.3.1029 (те же 14 узлов, все 13 расстояний между
// узлами совпали — перенос сдвигом +0x2AF0, байты from/to те же; проверены в IDA).
// Если байты уже изменены (MCP) - узлы пропускаются с логом.
static void VideoPatchTribunal14()
{
	struct { DWORD addr; const BYTE* from; int flen; const BYTE* to; } p[] = {
		{ 0x006493DF, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x006493E4, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x00649548, (BYTE*)"\x68\x00\xC0\x12\x00", 5, (BYTE*)"\x68\x00\x00\x80\x00" },
		{ 0x0064955C, (BYTE*)"\xB9\x00\xB0\x04\x00", 5, (BYTE*)"\xB9\x00\x00\x20\x00" },
		{ 0x006495E8, (BYTE*)"\x68\xE0\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x006495ED, (BYTE*)"\x68\x00\x0A\x00\x00", 5, (BYTE*)"\x68\x00\x20\x00\x00" },
		{ 0x00649685, (BYTE*)"\xB8\x00\x01\x00\x00", 5, (BYTE*)"\xB8\x00\x04\x00\x00" },
		{ 0x006496AA, (BYTE*)"\x81\xC6\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC6\x00\x20\x00\x00" },
		{ 0x006496B2, (BYTE*)"\x81\xC3\x00\x08\x00\x00", 6, (BYTE*)"\x81\xC3\x00\x20\x00\x00" },
		{ 0x006496BF, (BYTE*)"\x8B\xF3\x8B\xFD\xF3", 5, (BYTE*)"\x48\x75\xC8\xEB\x17" },
		{ 0x00649A43, (BYTE*)"\x68\x00\x01\x00\x00", 5, (BYTE*)"\x68\x00\x04\x00\x00" },
		{ 0x00649A48, (BYTE*)"\x68\x00\x02\x00\x00", 5, (BYTE*)"\x68\x00\x08\x00\x00" },
		{ 0x00649A71, (BYTE*)"\x0F\x85\x94\x01\x00\x00", 6, (BYTE*)"\x90\xE9\x94\x01\x00\x00" },
	};
	for (int i = 0; i < 13; i++)
	{
		if (VerifyBytes(p[i].addr, p[i].from, p[i].flen))
			newmemcpy(p[i].addr, (DWORD)p[i].to, p[i].flen);
		else
			ANGEL_LOG(TEXT_RUEN("VideoPatchTribunal14: байты по 0x%08X не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchTribunal14: bytes at 0x%08X did not match (possibly already patched by MCP) - node skipped."), p[i].addr);
	}
	// Особый случай: jz с rel32=0xF5 (6 байт: 0F 84 F5 00 00 00) -> jmp с rel32=0x2F2
	// (5 байт: E9 F2 02 00 00); 6-й байт (00) остаётся, он и так был 00.
	if (VerifyBytes(0x00649706, (BYTE*)"\x0F\x84\xF5\x00\x00\x00", 6))
		newmemcpy(0x00649706, (DWORD)"\xE9\xF2\x02\x00\x00", 5);
	else
		ANGEL_LOG(TEXT_RUEN("VideoPatchTribunal14: байты по 0x00649706 не совпали (возможно, уже пропатчено MCP) - узел пропущен.", "VideoPatchTribunal14: bytes at 0x00649706 did not match (possibly already patched by MCP) - node skipped."));
}
void NoCDPatch()
{
	if( mw_version == MW_MORROWIND )
	{
		NoCDPatchVanilla();
		MoviePathPatchVanilla();
		VideoPatchVanilla();
		return;
	}
	if( mw_version == MW_TRIBUNAL )
	{
		NoCDPatchTribunal();
		MoviePathPatchTribunal();
		VideoPatchTribunal();
		return;
	}
	if( mw_version == MW_TRIBUNAL14 )
	{
		NoCDPatchTribunal14();
		MoviePathPatchTribunal14();
		VideoPatchTribunal14();
		return;
	}
	if( mw_version == MW_BLOODMOON )
	{
		NoCDPatchBloodmoon();
		VideoPatchBloodmoon();
		return;
	}
}


static void FixLoadBsaBM();
static void FixLoadBsaTribunal();
static void ApplyFixLoadBsa(const struct FixLoadBsaNode* nodes, int count, const char* label);

// ---- Фикс загрузки BSA (порт Angel Death с проверкой байтов) ----
// В оригинальном движке (включая русскую 1С-сборку) файл ресурса ищется
// СНАЧАЛА в BSA-архивах (ключ Morrowind.ini [General] TryArchiveFirst) и только
// потом в Data Files - распакованный файл мода проигрывал файлу в архиве.
// Патч переворачивает порядок: Data Files -> BSA -> как есть -> повтор с
// исходным расширением (.dds -> .tga/.bmp). Узлы сняты с sub_47A960 (1.6.1820)
// и sub_476290 (1.3.1029) в IDA; старые слепые адреса tribunal (0x4785F7..)
// указывали на реестровый код и удалены.
struct FixLoadBsaNode
{
	DWORD addr;
	const char* original;
	int originalLen;
	const char* patched;
	int patchedLen;
};

static BOOL BytesMatch(DWORD addr, const char* bytes, int len)
{
	for (int i = 0; i < len; i++)
		if (*((BYTE*)(addr + i)) != (BYTE)bytes[i])
			return FALSE;
	return TRUE;
}

static const FixLoadBsaNode FIXLOADBSA_BM_NODES[] =
{
	{ 0x0047AA37, "\x1A", 1, "\x38", 1 },
	{ 0x0047AA5B, "\x14", 1, "\xDC", 1 },
	{ 0x0047AA5C, "\x6A\x00\x8D\x44\x24\x1C", 6, "\x90\x90\x90\x90\x6A\x00", 6 },
	{ 0x0047AA68, "\x84\xC0\x0F\x85\xAD\x00\x00\x00", 8, "\xE9\x80\x00\x00\x00", 5 },
	{ 0x0047AAE5, "\x4C", 1, "\x44", 1 },
	{ 0x0047AAE8, "\x6A\x00\x51\xFF\xD3\x83", 6, "\xE9\x65\xFF\xFF\xFF", 5 },
	{ 0x0047AAED, "\x83\xC4\x08\x83\xF8\xFF\x0F\x85\x8A\x00\x00\x00", 12, "\x84\xC0\x75\x2C\xE9\x42\xFF\xFF\xFF\x90\x90\x90", 12 },
};

static const FixLoadBsaNode FIXLOADBSA_TRIBUNAL_NODES[] =
{
	{ 0x00476367, "\x1A", 1, "\x38", 1 },
	{ 0x0047638B, "\x14", 1, "\xDC", 1 },
	{ 0x0047638C, "\x6A\x00\x8D\x44\x24\x1C", 6, "\x90\x90\x90\x90\x6A\x00", 6 },
	{ 0x00476398, "\x84\xC0\x0F\x85\xAD\x00\x00\x00", 8, "\xE9\x80\x00\x00\x00", 5 },
	{ 0x00476415, "\x4C", 1, "\x44", 1 },
	{ 0x00476418, "\x6A\x00\x51\xFF\xD3\x83", 6, "\xE9\x65\xFF\xFF\xFF", 5 },
	{ 0x0047641D, "\x83\xC4\x08\x83\xF8\xFF\x0F\x85\x8A\x00\x00\x00", 12, "\x84\xC0\x75\x2C\xE9\x42\xFF\xFF\xFF\x90\x90\x90", 12 },
};

static void ApplyFixLoadBsa(const FixLoadBsaNode* nodes, int count, const char* label)
{
	for (int i = 0; i < count; i++)
	{
		const FixLoadBsaNode& n = nodes[i];
		if (BytesMatch(n.addr, n.patched, n.patchedLen))
		{
			ANGEL_LOG(TEXT_RUEN("FixLoadBsa %s: узел 0x%08X уже применён.", "FixLoadBsa %s: node 0x%08X already applied."), label, n.addr);
			continue;
		}
		if (!VerifyBytes(n.addr, (const BYTE*)n.original, n.originalLen))
		{
			ANGEL_LOG(TEXT_RUEN("FixLoadBsa %s: НЕОЖИДАННЫЕ байты по 0x%08X - узел пропущен.", "FixLoadBsa %s: UNEXPECTED bytes at 0x%08X - node skipped."), label, n.addr);
			continue;
		}
		newmemcpy(n.addr, (DWORD)n.patched, n.patchedLen);
		ANGEL_LOG(TEXT_RUEN("FixLoadBsa %s: узел 0x%08X применён.", "FixLoadBsa %s: node 0x%08X applied."), label, n.addr);
	}
}

static void FixLoadBsaBM()
{
	ApplyFixLoadBsa(FIXLOADBSA_BM_NODES, 7, "1.6.1820");
}

static void FixLoadBsaTribunal()
{
	ApplyFixLoadBsa(FIXLOADBSA_TRIBUNAL_NODES, 7, "1.3.1029");
}

void FixLoadBsa()
{
	if( mw_version == MW_BLOODMOON )
		FixLoadBsaBM();
	if( mw_version == MW_TRIBUNAL )
		FixLoadBsaTribunal();
}

/////////////////////////////////////////////////////////////////////////////
