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
// src/0AngelOriginalPatches/0DialogSystem/topic.cpp
// -------------------------------------------------------------------
// $Id: Topic.cpp,v 1.1 2005-09-06 19:02:30 AngelD Exp $ 
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h" // Подключаем наш новый заголовок
#include <stdio.h>
#include <assert.h>
#include <algorithm>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <fstream>
#include <iostream>
#include <iomanip>

using namespace std;

// Определения глобальных словарей остаются здесь
map < string, string > top_data;
map < string, string > marktopic;

//////////////////////////////////////////////////////////////////////
// CopyTopicFromDialog
// -------------------------------------------------------------------
// подмена линка
//////////////////////////////////////////////////////////////////////
int     esi_len;
int     edi_len;
static int PRIVATE CopyTopicFromDialog( unsigned char *text, char *buff )
{
	unsigned char c;
	esi_len = 0;
	edi_len = 0;

    while ( ( c = text[edi_len] ) != '#' )
    {
        if (c == '*')
            c = 0x7F; // как в загрузчике .top: ключи с '*' ищем как с 0x7F
        // ПРЕОБРАЗОВАНИЕ Ё В Е
        if (c == 168) // прописная Ё
            c = 0xC5; // прописная Е (код в Windows-1251)
        else if (c == 184) // строчная ё  
            c = 0xE5; // строчная е (код в Windows-1251)
        
        if ( c >= 'A' && c <= 'Z' )
            c += 0x20;
        
        if (c >= 0xE0 && c <= 0xFF)
            c -= 0x20;
        
        if ( c == 0xa )
        {
            buff[edi_len] = 0x20;
        } else
        {
            buff[edi_len] = c;
            esi_len++;
        }
        edi_len++;
    }

	buff[edi_len] = 0;
	map < string, string >::iterator cur = top_data.find( buff );
#ifdef AngelPROTECT
	if ( ( cur != top_data.end(  ) ) && ( ( mw_version != MW_UNKNOWN ) || ( ( *cur ).second.size(  ) % 2 ) ) )
#else
	if ( cur != top_data.end(  ) )
#endif
	{
		strcpy( buff, ( *cur ).second.c_str(  ) );
		edi_len = ( *cur ).second.size(  );
	};
	return 0;
}
///////////////////////////////////////////////////
//CopyTopicFromDialogSTUB
// eax -text
// eax+edx -buff for topic
// return:
//  esi длина топика в тексте без 0x0a
//  edi длина топика в buff
///////////////////////////////////////////////////
void __declspec( naked ) CopyTopicFromDialogSTUB(  )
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
        add edx,eax
		push edx
        push eax
		call CopyTopicFromDialog
		add esp,8
//		test eax,eax
		popad
//		jz done
		add esi,[esi_len]
		add edi,[edi_len]
		//mov ebx, offset DictReturnString
//done:
		ret
	}
};
//////////////////////////////////////////////////////////////////////
// Функции LoadTopFile, LoadTopicData, LoadMarkFile и LoadMarkTopicData 
// были удалены из этого файла и перенесены в собственные .cpp модули
//////////////////////////////////////////////////////////////////////
// FreeTopicData
// -------------------------------------------------------------------
// освобождение памяти с топиками
//////////////////////////////////////////////////////////////////////
void FreeTopicData( void )
{
	top_data.clear(  );
};

void FreeMarkTopicData( void )
{
	marktopic.clear(  );
};

// Увеличили буфер для возврата топиков — 4096 байт
char    TopicReturnString[4096];
static 
int get_topic( char *str )
{
	//char*text=0x7C0BF4;
	if ( str == NULL )
		return 0;
	if ( str[0] == 0 )
		return 0;
	map < string, string >::iterator cur = marktopic.find( str );
	if ( cur == marktopic.end(  ) )
	{
		return 0;
	} else
	{
		strcpy( TopicReturnString, ( *cur ).second.c_str(  ) );
		return 1;
	}
	return 0;
}
///////////////////////////////////////////////////
// esi - topic
// edx - dialog str
///////////////////////////////////////////////////
void __declspec( naked ) MarkTopicSTUB(  )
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
		push esi
		call get_topic
		add esp,4
		test eax,eax
		popad
		jz done
		
		mov esi, offset TopicReturnString
done:
		ret
	}
}
/////////////////////////////////////////////////////////////////////////////////////
