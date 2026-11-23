// src/0AngelOriginalPatches/0DialogSystem/DialogEngine/DialogEngineCore.cpp
#include "StdAfx.h"
#include "Headers_0DialogSystem/DialogEngineMaster.h"

// Объявления функций из других модулей, которые вызываются ядром.
// Это подчеркивает роль этого модуля как "дирижёра".
void ApplyMemoryPatches();
void ApplyBaseCharTables();
void FreeCellData(void);
void FreeTopicData(void);
void FreeMarkTopicData(void);

// Основная функция-инициализатор.
// Теперь она только координирует запуск других систем.
BOOL InitDialogEngine( void )
{
	// 0. Читаем нашу новую настройку из angel.ini
	// Если =1, g_EnableRussianLocalization будет true. Если =0 или не найдено, будет false.
	g_EnableRussianLocalization = GetPrivateProfileInt("General", "EnableRussianLocalization", 0, ".\\angel.ini");

	// 1. Загружаем список плагинов (это нужно всегда, т.к. его могут использовать другие системы)
	InitFileLists(); 

	// 2. Восстанавливаем таблицы перекодировки символов ВСЕГДА (при любом флаге):
	// без них русский текст (CP866 в esm) выводится кракозябрами даже в =0.
	ApplyBaseCharTables();

	// 3. Активируем русскую локализацию ТОЛЬКО по флагу
	if (g_EnableRussianLocalization)
	{
		// 2.1. Загружаем все данные (используя наши новые модульные загрузчики)
		if ( !LoadCellData() )
			return FALSE;
		if ( !LoadTopicData() )
			return FALSE;
		if ( !LoadMarkTopicData() )
			return FALSE;
	
		// 2.2. Применяем все русскоязычные патчи и хуки
		ApplyMemoryPatches();
	}
	
	// Если g_EnableRussianLocalization == false, весь этот блок будет пропущен.
	return TRUE;
};

// Функция выгрузки.
// Вызывает функции очистки из других модулей.
void UnloadDialogEngine( void )
{
	// 3. Очищаем память словарей ТОЛЬКО если они загружались
	if (g_EnableRussianLocalization)
	{
		FreeTopicData();
		FreeCellData();
		FreeMarkTopicData();
	}

	// Очищаем список файлов в любом случае, т.к. он всегда загружается
	gamefilelist.clear();
}
/////////////////////////////////////////////////////////////////////////////////////