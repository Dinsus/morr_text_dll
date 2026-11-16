// src/0AngelOriginalPatches/0DialogSystem/DialogEngine/JournalFixer.cpp
#include "StdAfx.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"

// Ассемблерная STUB-функция для исправления парсинга журнала.
// Теперь она живёт в своём собственном, логически верном месте.
void __declspec(naked) QuestsParseSTUB()
{
	__asm {
		nop
		nop
		nop
		nop
		nop
		nop
		nop
        test edi,edi
		jz done
		cmp byte ptr [edi][ebp][-1],0Ah
		jne done
		dec edi
done:
		ret
	}
}
/////////////////////////////////////////////////////////////////////////////////////