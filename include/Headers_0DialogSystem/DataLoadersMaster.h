// include/Headers_0DialogSystem/DataLoadersMaster.h
#pragma once

#include <windows.h> // ƒл€ типа BOOL
#include <vector>
#include <string>
////////////////////////////////////////////////////////
// --- √лобальные зависимости ---
// √лобальна€ переменна€, хран€ща€ список игровых файлов (.esm, .esp)
////////////////////////////////////////////////////////
extern std::vector<std::string> gamefilelist;

// ‘аза B (HealthEngine2): м€гкий режим загрузчиков дл€ режима M Ч
// отсутствующие .cel/.top/.mrk не фатальны (чистые сборки без перевода модов).
extern bool g_FileLoadersStrict;

// √лобальна€ функци€ логировани€ из morr_text_dll.cpp
extern void WarningPrn(char* s, ...);

// ЂЋог первого вздохаї из morr_text_dll.cpp (00_text_dll_first_light.log)
extern void CreateFirstLightLog(const char* message);
////////////////////////////////////////////////////////
// --- ќбъ€влени€ функций-загрузчиков ---
////////////////////////////////////////////////////////
// DataLoaders\FileListInitializer.cpp
void InitFileLists();

// DataLoaders\CellDataLoader.cpp
BOOL LoadCellData();

// DataLoaders\TopicFileLoader.cpp / DataLoaders\MarkFileLoader.cpp
BOOL LoadTopicData();
BOOL LoadMarkTopicData();

// ќсвобождение словарей: FreeCellData Ч DictStr.cpp; FreeTopicData/FreeMarkTopicData Ч Topic.cpp
void FreeCellData();
void FreeTopicData();
void FreeMarkTopicData();
////////////////////////////////////////////////////////
