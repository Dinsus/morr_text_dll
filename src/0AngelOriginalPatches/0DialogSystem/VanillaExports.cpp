/////////////////////////////////////////////////////////////////////////
// src\0AngelOriginalPatches\0DialogSystem\VanillaExports.cpp
// ----------------------------------------------------------------------
// Экспортный режим M: функции ординалов 1-5 для ванильного Morrowind
// 1.2.0722. Семантика воспроизводит оригинальную 1С text.dll
// (см. docs\phase-m\1c-vanilla-analysis.md и exe-1.2.0722-analysis.md).
/////////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_0DialogSystem/VanillaDataLoader.h"
#include <string.h>

// Ординал 1. Перевод линка топика "#...".
int __cdecl VanillaText1(char* dest, const char* src)
{
	if (!src || !dest) return 0;
	char key[1024];
	int n = 0;
	while (n < 1023 && src[n] && src[n] != '#')
	{
		key[n] = (src[n] == '\n') ? ' ' : src[n];
		n++;
	}
	key[n] = 0;
	const char* value = VanillaLookupTopic(key);
	if (!value) value = key;
	strcpy(dest, value);
	return n; // PARITY-1C: return KEY length (exe sub_40B520 allocs glyph-run of n glyphs)
}

// Ординал 2. Заголовок буквы индекса; возврат — код следующей буквы.
int __cdecl VanillaText2(char* buffer, int code)
{
	if (!buffer) return code;
	if (code == 0xC8) { strcpy(buffer, "( \xC8 )"); return 0xC9; }	// "( И )", следующий 0xC9 (Й пропущен)
	if (code == 0xDA) { strcpy(buffer, "(\xDD-\xDF)"); return 0xDF; }	// "(Э-Я)", следующий 0xDF
	sprintf(buffer, "( %c )", code);
	return code;
}

// Ординал 3. Сравнение строк или букв. 0 = равны.
int __cdecl VanillaText3(const char* s1, const char* s2, int n)
{
	if (!s1 || !s2) return (s1 == s2) ? 0 : -1;
	if (n != 1) return _strnicmp(s1, s2, (size_t)n);
	unsigned char c1 = (unsigned char)s1[0];
	unsigned char c2 = (unsigned char)s2[0];
	if (c1 >= 0xE0 && c1 <= 0xFF) c1 = (unsigned char)(c1 - 0x20);
	if (c2 >= 0xE0 && c2 <= 0xFF) c2 = (unsigned char)(c2 - 0x20);
	if (c1 == c2) return 0;
	if (c1 == 0xC8 && c2 == 0xC9) return 0;				// И == Й
	if (c1 == 0xDA && c2 >= 0xDB && c2 <= 0xDF) return 0;	// Ъ == ЪЫЬЭЮЯ
	return (c2 < c1) ? -1 : 1;
}

// Ординал 4. Перевод имени ячейки.
static char g_vanilla_cell_buffer[4096];
char* __cdecl VanillaText4(const char* name)
{
	if (!name) return (char*)name;
	if ((unsigned char)name[0] >= 0xC0) return (char*)name;	// уже русское имя
	const char* value = VanillaLookupCell(name);
	if (!value) return (char*)name;
	strcpy(g_vanilla_cell_buffer, value);
	return g_vanilla_cell_buffer;
}

// Ординал 5. Сообщение о путешествии: sprintf с переводом имени ячейки.
int __cdecl VanillaText5(char* buffer, const char* format, const char* cell, const void* a4, const void* a5, const void* a6)
{
	const char* name = cell;
	if (cell)
	{
		const char* value = VanillaLookupCell(cell);
		if (value) name = value;
	}
	return sprintf(buffer, format, name, a4, a5, a6);
}

// Именованный экспорт "dummy": в Morrowind.exe 1.3.1029 (Tribunal, 1С)
// таблица импорта ссылается на имя "dummy" в text.dll, чтобы просто
// загрузить DLL (в оригинальной 1С-DLL это retn-заглушка).
void __cdecl dummy()
{
}
