// src/0AngelOriginalPatches/0DialogSystem/DialogEngine/DialogEngineCore.cpp
#include "StdAfx.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"

// Объявления функций из других модулей, которые вызываются ядром.
// Это подчеркивает роль этого модуля как "дирижёра".
void ApplyMemoryPatches();
void FreeCellData(void);
void FreeTopicData(void);
void FreeMarkTopicData(void);

// Основная функция-инициализатор.
// Теперь она только координирует запуск других систем.
BOOL InitDialogEngine( void )
{
	// 1. Загружаем все данные (используя наши новые модульные загрузчики)
	InitFileLists(); 
	if ( !LoadCellData() )
		return FALSE;
	if ( !LoadTopicData() )
		return FALSE;
	if ( !LoadMarkTopicData() )
		return FALSE;
	
	// 2. Применяем все патчи и хуки
	ApplyMemoryPatches();
	
	return TRUE;
};

// Функция выгрузки.
// Вызывает функции очистки из других модулей.
void UnloadDialogEngine( void )
{
	FreeTopicData();
	FreeCellData();
	FreeMarkTopicData();
	gamefilelist.clear();
}
/////////////////////////////////////////////////////////////////////////////////////