#pragma once

#include "Headers_4SaveCleaner/EsmRematch.h"

// EsmReader Ч мини-парсер .esm/.esp дл€ правил Debris/OverLists (SaveCleaner v1.0)
// и базы Rematch (v1.1).
// —обирает из мастер-файлов “ќЋ№ ќ object ids типов BOOK/CREA/GLOB/NPC_/LEVI/LEVC/FACT
// и счЄтчик Ђв скольких мастерах встречаетс€ levelled-list idї.
// ѕотоковое чтение (файлы до сотен мегабайт), без загрузки в пам€ть целиком.

#define ESM_ID_LEN 96
#define ESM_MAX_MASTERS 64
#define ESM_BUCKETS 32768
#define ESM_MAX_POOL 65536   // макс. число уникальных id в базе
#define ESM_FILE_PATH_LEN 520

// “ипы debris (индексы)
enum
{
    ESM_T_BOOK = 0,
    ESM_T_CREA,
    ESM_T_GLOB,
    ESM_T_NPC_,
    ESM_T_LEVI,
    ESM_T_LEVC,
    ESM_T_FACT,
    ESM_T_COUNT
};

typedef struct
{
    char id[ESM_ID_LEN];     // id в lowercase
    char type;               // ESM_T_*
    int  lastMaster;         // последний мастер, где встретилс€ (дл€ подсчЄта)
    int  masterCount;        // в скольких мастерах есть
    int  next;               // цепочка хэш-таблицы
} EsmEntry;

typedef struct
{
    EsmEntry pool[ESM_MAX_POOL];
    int      poolCount;
    int      buckets[ESM_BUCKETS];  // индекс головы цепочки или -1
    char     dataFilesDir[ESM_FILE_PATH_LEN];
    int      masterLoaded;          // сколько мастер-файлов реально прочитано
    EsmRemDb rematch;               // v1.1: база Rematch (заполн€етс€ при buildRematch=1)
    int      rematchValid;          // v1.1: 1 = база собрана полностью и без ошибок
} EsmDb;

void EsmDbInit(EsmDb* db, const char* dataFilesDir);
void EsmDbFree(EsmDb* db);

// —канирует один мастер-файл потоково. masterIndex Ч 1-based (как modIndex).
// rd != NULL Ч в “ќћ ∆≈ проходе строить базу Rematch (v1.1): MAST-имена,
// CELL-объекты (FRMR+NAME), masterMap. ќшибка rematch > возвращает false.
// ¬озвращает false при ошибке чтени€.
bool EsmScanMaster(EsmDb* db, const char* fileName, int masterIndex, EsmRemDb* rd);

// «агружает ¬—≈ мастера из MAST-списка сейва (ef->mastNames). Guard: > ESM_MAX_MASTERS (64) Ч отказ.
// dataFilesDir Ч папка "Data Files" (завершающий '\' не об€зателен).
// outMasterCount Ч сколько мастеров реально прочитано.
// buildRematch Ч при 1: EsmRemInit + построение базы Rematch в том же проходе;
// результат в db->rematchValid (0 = какой-то мастер не прочитан или misordered,
// текст причины в errBuf).
// ef (v1.1b): при buildRematch=1 Ч разметка клеток сейва ƒќ скана (индексируютс€
// только клетки сейва); NULL = без разметки (только негатив-тест селфтеста).
bool EsmDbLoadFromSave(EsmDb* db, const void* mastNames, int mastCount, char* errBuf, int errSize, int* outMasterCount, bool buildRematch, const EssFile* ef);

// Debris: есть ли id (lowercase) среди мастеров данного типа.
bool EsmDbHasId(const EsmDb* db, const char* idLower, int typeIndex);

// OverLists: в скольких мастерах встречаетс€ levelled-list id (lowercase).
int  EsmDbLevCount(const EsmDb* db, const char* idLower);

// ’елперы
unsigned int EsmHashId(const char* s);
void EsmLowerStr(char* dst, const char* src);
bool EsmIsMasterFileName(const char* name);  // оканчиваетс€ на .esm/.esp
