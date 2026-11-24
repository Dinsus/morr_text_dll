// src/0AngelOriginalPatches/0DialogSystem/DialogEngine/MemoryPatcher.cpp
#include "StdAfx.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"

// Объявления STUB-функций, которые являются "мостами" к другим модулям.
void DictStrSTUB();
void CopyTopicFromDialogSTUB();
void MarkTopicSTUB();
int PRIVATE travel_printf(char*str,char*fspec,char*s1,char*s2,int nn,char*s3);

// Восстановление БАЗОВЫХ таблиц перекодировки символов. Вызывается ВСЕГДА,
// независимо от флага EnableRussianLocalization: русская 1С-экзешка хранит
// тексты (esm) в CP866, а при выводе прогоняет байты через char_convert_tbl.
// В экзешке эти таблицы заведомо неполные (рассчитаны на text.dll) — без
// нашей записи весь игровой текст выводится абракадаброй («кракозябрами»).
void ApplyBaseCharTables()
{
	newmemcpy( addr_char_convert_tbl1, ( DWORD ) ALPHAVIT, 64 );
	newmemcpy( addr_char_convert_tbl2, ( DWORD ) ALPHAVIT, 64 );
	newmemcpy( addr_page_break_str, ( DWORD ) sPage, 6 );
}

// Хук mark_topic для ВАНИЛЬНОЙ 1.2.0722 (режим M). В M переводы раздают
// ординалы text_1..text_5, но mark_topic (поиск имени топика в тексте
// страницы журнала/диалога) ординалов не зовёт — он сканирует текст сам,
// поэтому .mrk-словарь грузился, но не применялся. Хук ставится ТОЛЬКО
// при g_EnableRussianLocalization (вызов — в M-ветке morr_text_dll.cpp);
// карта marktopic уже наполнена файловым блоком InitVanillaData.
void ApplyVanillaMarkTopicHook()
{
	Intercept	( INST_CALL, hook_addr_mark_topic, ( DWORD ) &MarkTopicSTUB, 5);
}

// Эта функция теперь отвечает ТОЛЬКО за модификацию памяти.
void ApplyMemoryPatches()
{
	// Установка хуков
	Intercept	( INST_CALL, hook_addr_dictstr		, ( DWORD ) &DictStrSTUB, 5);
	ReplaceCode	( INST_CALL, hook_addr_travel_printf, ( DWORD ) &travel_printf, 6);
	ReplaceCode	( INST_CALL, hook_addr_alphavit_prn1, ( DWORD ) &alphavit_prn, 6);
	ReplaceCode	( INST_CALL, hook_addr_alphavit_prn2, ( DWORD ) &alphavit_prn, 6);
	ReplaceCode	( INST_CALL, hook_addr_alphavit_cmp , ( DWORD ) &alphavit_cmp, 6);
	ReplaceCode	( INST_CALL, hook_addr_checktopic	, ( DWORD ) &CopyTopicFromDialogSTUB, 27);
	Intercept	( INST_CALL, hook_addr_mark_topic	, ( DWORD ) &MarkTopicSTUB, 5);

	// Патчи, специфичные для Tribunal и Bloodmoon
	if( mw_version >= MW_TRIBUNAL ) 
	{
		Intercept	( INST_CALL, hook_addr_QuestsParse, ( DWORD ) &QuestsParseSTUB, 5);
		FillBytes( addr_journal_parse		, INST_NOP, 2 );
		FillBytes( addr_journal_parse + 4	, 0xeb, 1 );
		FillBytes( addr_journal_parse +	0x21, INST_NOP, 2 );
		FillBytes( addr_journal_parse +	0x26, 0xeb, 1 );
	}
}
/////////////////////////////////////////////////////////////////////////////////////