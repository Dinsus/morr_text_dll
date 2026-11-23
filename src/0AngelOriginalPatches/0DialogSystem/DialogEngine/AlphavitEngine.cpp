// src/0AngelOriginalPatches/0DialogSystem/DialogEngine/AlphavitEngine.cpp
#include "StdAfx.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"
#include <string.h>

// Константа, используемая только в этом модуле.
const unsigned char TranslateTable[] = "АБВГДЕЖЗИКЛМНОПРСТУФХЦЧШЩЪ";

// Функция сравнения кириллических символов для сортировки
int PRIVATE alphavit_cmp( char *bukva, char *sTopic, int i )
{
	if ( i != 1 )
		return _strnicmp( bukva, sTopic, i );

	BYTE    cTop, cBukva;
	cTop = ( BYTE ) * sTopic;
	cBukva = ( BYTE ) * bukva;
	if ( cTop < 0xc0 )
	{
		if ( cBukva == 'A' )
			return 0;
	}
	if (cTop == 184) // строчная ё
		cTop = 168;  // преобразуем в прописную Ё
	else if ( cTop >= 0xe0 && cTop <= 0xFF && cTop != 184)
		cTop -= 0x20;
	if ( cTop == TranslateTable[cBukva - 'A'] )
		return 0;
	if ( cTop == 201 && cBukva == 'I' ) // Й
		return 0;
	if ( cTop == 168 && cBukva == 'F' ) // Ё (168 десятичное) - ОСНОВНАЯ ПРОВЕРКА
		return 0;
	if ( cBukva == 'Z' )
	{
		if ( cTop == 219 ) return 0;	//Ы
		if ( cTop == 220 ) return 0;	//Ь
		if ( cTop == 221 ) return 0;	//Э
		if ( cTop == 222 ) return 0;	//Ю
		if ( cTop == 223 ) return 0;	//Я
		if ( cTop == 168 ) return 0;	// Ё (168 десятичное) - ДУБЛИРУЮЩАЯ ПРОВЕРКА
	}
	return ( cTop > TranslateTable[cBukva - 'A'] ) ? 1 : -1;
}

// Функция для отображения кириллических символов в интерфейсе
int PRIVATE alphavit_prn( char *b, char *sFormat, int i )
{
	if ( i == 'I' )
		return sprintf( b, TEXT_RUEN( "(И-Й)", "(I-Y)" ) );
	if ( i == 'F' )
    	return sprintf( b, TEXT_RUEN( "(Ё)", "(Yo)" ) );
	if ( i == 'Z' )
		return sprintf( b, TEXT_RUEN( "(Э-Я-Ё)", "(E-Ya-Yo)" ) );
	return sprintf( b, "( %c )", TranslateTable[i - 'A'] );
}
/////////////////////////////////////////////////////////////////////////////////////