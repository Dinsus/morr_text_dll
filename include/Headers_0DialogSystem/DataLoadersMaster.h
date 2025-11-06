// include/Headers_0DialogSystem/DataLoadersMaster.h
#pragma once

#include <windows.h> // Для типа BOOL
#include <vector>
#include <string>
////////////////////////////////////////////////////////
// --- Глобальные зависимости ---
// Глобальная переменная, хранящая список игровых файлов (.esm, .esp)
////////////////////////////////////////////////////////
extern std::vector<std::string> gamefilelist;

// Глобальная функция логирования из morr_text_dll.cpp
extern void WarningPrn(const char* format_ru, const char* format_en, ...);
////////////////////////////////////////////////////////
// --- Объявления функций-загрузчиков ---
////////////////////////////////////////////////////////
// Из DialogEngine.cpp
void InitFileLists();

// Из DictStr.cpp  
BOOL LoadCellData();
BOOL LoadCellFile(const char* fname);

// Из Topic.cpp
BOOL LoadTopicData();
BOOL LoadTopFile(const char* fname); 
BOOL LoadMarkTopicData();
BOOL LoadMarkFile(const char* fname);
////////////////////////////////////////////////////////