/*
 * Copyright (C) 2004-2005 Angel Death
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 */
//////////////////////////////////////////////////////////////////////
// src/0AngelOriginalPatches/0DialogSystem/DictStr.cpp
// -------------------------------------------------------------------
// $Id: DictStr.cpp,v 1.1 2005-09-06 19:02:30 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h" // Подключаем наш новый заголовок
#include <stdio.h>
#include <assert.h>
#include <algorithm>
#include <map>
#include <string>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <vector>

using namespace std;
/////////////////////////////////////////////////////////////////////////////////////
// Определение глобального словаря 'cells' остаётся здесь
map < string, string > cells;
/////////////////////////////////////////////////////////////////////////////////////
int PRIVATE travel_printf( char *str, char *fspec, char *s1, char *s2, int nn, char *s3 )
{
#ifdef AngelPROTECT
	if( exe_crc != BLOODMOON_CRC && exe_crc != TRIBUNAL_CRC && exe_crc != MORROWIND_CRC )
		mw_version = MW_UNKNOWN;
#endif
	if ( s1 == NULL )
		return sprintf( str, fspec, s1, s2, nn, s3 );
	if ( s1[0] == 0 )
		return sprintf( str, fspec, s1, s2, nn, s3 );
	if ( strlen( s1 ) > 990 )
		return sprintf( str, fspec, s1, s2, nn, s3 );
	if ( (unsigned char)s1[0] >= 0xc0 )
		return sprintf( str, fspec, s1, s2, nn, s3 );

	map < string, string >::iterator cur = cells.find( string( s1 ) );
	if ( cur == cells.end(  ) )
	{
		return sprintf( str, fspec, s1, s2, nn, s3 );
	} else
	{
		return sprintf( str, fspec, ( ( *cur ).second ).c_str(  ), s2, nn, s3 );
	}
}
/////////////////////////////////////////////////////////////////////////////////////
// Увеличили буфер, чтобы уменьшить риск переполнения при длинных строках из файлов
// 4096 — разумный компромисс для обратной совместимости и безопасности
/////////////////////////////////////////////////////////////////////////////////////
char    DictReturnString[4096];
static int PRIVATE DictStr( char *str )
{
    // ПРЕОБРАЗОВАНИЕ Ё В Е перед поиском в словаре
    if (str) {
        for (int i = 0; str[i]; i++) {
            if ((unsigned char)str[i] == 168) str[i] = 0xC5; // Ё -> Е
            else if ((unsigned char)str[i] == 184) str[i] = 0xE5; // ё -> е
        }
    }
	
	if ( str == NULL )
		return 0;
	if ( str[0] == 0 )
		return 0;
	if ( strlen( str ) > 990 )
		return 0;
	if ( (unsigned char)str[0] >= 0xc0 )
		return 0;
	map < string, string >::iterator cur = cells.find( string( str ) );
	if ( cur == cells.end(  ) )
	{

#ifdef _ANGEL_LOG_DICT
	FILE*f;
	f=fopen("angel.log","at");
	fprintf(f,"dictstr:%s\n",str);
	fclose(f);
#endif
		return 0;
	} else

	{
		strcpy( DictReturnString, ( ( *cur ).second ).c_str(  ) );
	}

#ifdef AngelPROTECT
		if ( !drive )
			exe_crc = ( DWORD ) str;
#endif
	return 1;
};
///////////////////////////////////////////////////
// ebx - string
///////////////////////////////////////////////////
void __declspec( naked ) DictStrSTUB(  )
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
		call DictStr
		add esp,4
		test eax,eax
		popad
		jz done
		mov ebx, offset DictReturnString
done:
		ret
	}
}
/////////////////////////////////////////////////////////////////////////////////////
// Функции LoadCellFile и LoadCellData были вырезаны и перенесены в модуль CellDataLoader.cpp
/////////////////////////////////////////////////////////////////////////////////////
void FreeCellData( void )
{
	cells.clear(  );
}
/////////////////////////////////////////////////////////////////////////////////////