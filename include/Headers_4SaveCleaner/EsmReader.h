#pragma once

// EsmReader Ч мини-парсер .esm/.esp дл€ правил Debris/OverLists (SaveCleaner v1.0).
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
} EsmDb;

void EsmDbInit(EsmDb* db, const char* dataFilesDir);
void EsmDbFree(EsmDb* db);

// —канирует один мастер-файл потоково. masterIndex Ч 1-based (как modIndex).
// ¬озвращает false при ошибке чтени€.
bool EsmScanMaster(EsmDb* db, const char* fileName, int masterIndex);

// «агружает ¬—≈ мастера из MAST-списка сейва (ef->mastNames). Guard: >10 мастеров Ч отказ.
// dataFilesDir Ч папка "Data Files" (завершающий '\' не об€зателен).
// outMasterCount Ч сколько мастеров реально прочитано.
bool EsmDbLoadFromSave(EsmDb* db, const void* mastNames, int mastCount, char* errBuf, int errSize, int* outMasterCount);

// Debris: есть ли id (lowercase) среди мастеров данного типа.
bool EsmDbHasId(const EsmDb* db, const char* idLower, int typeIndex);

// OverLists: в скольких мастерах встречаетс€ levelled-list id (lowercase).
int  EsmDbLevCount(const EsmDb* db, const char* idLower);

// ’елперы
unsigned int EsmHashId(const char* s);
void EsmLowerStr(char* dst, const char* src);
bool EsmIsMasterFileName(const char* name);  // оканчиваетс€ на .esm/.esp
