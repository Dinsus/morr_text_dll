// include/Headers_0DialogSystem/DialogEngineMaster.h
#pragma once

// Включаем зависимости, необходимые для объявлений в этом файле
#include "Headers_2HelperFunctions/MemorySafeOps.h"
#include "DataLoadersMaster.h"
#include <vector>
#include <string>

// --- PRIVATE/EXPORT ---
#include "define.h"

////////////////////////////////////////////////////////
// --- 0. ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ И КОНСТАНТЫ ---
////////////////////////////////////////////////////////
// 'extern' говорит компилятору: "Эта переменная существует, но её 'тело'
// находится в другом модуле (в FileListInitializer.cpp)".
extern std::vector<std::string> gamefilelist;

// Флаг, управляющий включением русской локализации.
// Его "тело" определено в DataLoaders\FileListInitializer.cpp.
extern bool g_EnableRussianLocalization;

extern const char ALPHAVIT[];
extern const char sPage[];
extern const unsigned char TranslateTable[];
////////////////////////////////////////////////////////
// --- 1. Ядро Диалогового Движка (DialogEngineCore.cpp) ---
////////////////////////////////////////////////////////
BOOL InitDialogEngine();
void UnloadDialogEngine();
////////////////////////////////////////////////////////
// --- 2. Логика Сортировки Кириллицы (AlphavitEngine.cpp) ---
////////////////////////////////////////////////////////
int PRIVATE alphavit_cmp(char *bukva, char *sTopic, int i);
int PRIVATE alphavit_prn(char *b, char *sFormat, int i);
////////////////////////////////////////////////////////
// --- 3. Хирургический Модуль (MemoryPatcher.cpp) ---
////////////////////////////////////////////////////////
void ApplyMemoryPatches();
////////////////////////////////////////////////////////
// --- 4. Исправления Журнала (JournalFixer.cpp) ---
////////////////////////////////////////////////////////
void QuestsParseSTUB();
////////////////////////////////////////////////////////