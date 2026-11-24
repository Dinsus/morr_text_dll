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
// »з DialogEngine.cpp
void InitFileLists();

// »з DictStr.cpp  
BOOL LoadCellData();
BOOL LoadCellFile(const char* fname);

// »з Topic.cpp
BOOL LoadTopicData();
BOOL LoadTopFile(const char* fname); 
BOOL LoadMarkTopicData();
BOOL LoadMarkFile(const char* fname);

// ќсвобождение файловых словарей (из DictStr.cpp / Topic.cpp)
void FreeCellData();
void FreeTopicData();
void FreeMarkTopicData();
////////////////////////////////////////////////////////
