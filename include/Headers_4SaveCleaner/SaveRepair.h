#pragma once
// SaveRepair: правила очистки (паритет с Wrye Mash "Repair All", v1.0).
// ѕравила: docs/SaveCleaner.md Ђѕравила очистки v1ї, docs/savecleaner/wrye-mash-repair-notes.md.
// v1.0: bad deletes + orphan contents + debris + overLists (debris/overLists нужен EsmReader).
// v1.1 (rematch/RNAM) Ч отдельный этап, Ќ≈ входит в v1.0.

#include <windows.h>
#include "Headers_4SaveCleaner/EssParser.h"
#include "Headers_4SaveCleaner/EsmReader.h"

typedef struct RepairRange { DWORD start; DWORD end; } RepairRange; // [start, end)

// ¬ырез ¬Ќ”“–» данных записи (например, объект CELL). —мещени€ относительно dataOff записи.
typedef struct RepairCut { DWORD recIdx; RepairRange r; } RepairCut;

typedef struct RepairRuleFlags {
    bool badDeletes;
    bool orphan;
    bool debris;
    bool overLists;
} RepairRuleFlags;

typedef struct RepairPlan {
    DWORD delRecordCount;        // верхнеуровневые записи, удалЄнные целиком
    DWORD* delRecordIdx;         // их индексы (сортированы по возрастанию)
    DWORD cutCount;              // внутренние вырезы в данных записей
    RepairCut* cuts;             // массив вырезов
    int removedByRule[4];        // статистика: [0]=badDeletes, [1]=orphan, [2]=debris, [3]=overLists
    DWORD totalBytes;            // суммарный объЄм удал€емого
} RepairPlan;

// —обирает план очистки. true = план готов (0 удалений тоже true);
// false = правила отказали (нет данных мастеров и т.п.) Ч файл трогать Ќ≈Ћ№«я.
// db Ч база мастеров (EsmReader). ≈сли включены debris/overLists, db об€зателен
// и должен содержать хот€ бы одного мастера; иначе возвращаетс€ false (guard Mash).
bool RepairCollect(const EssFile* ef, const RepairRuleFlags* rules, RepairPlan* plan, const EsmDb* db);

// ѕересобирает файл по плану очистки. ќЅў»… код: игра (SaveCleaner.cpp) и
// self-test (tools/SaveCleanerSelfTest) используют ровно эту функцию.
// src[0..srcSize) Ч исходный файл; out/outCap Ч буфер вызывающего.
// true = пересборка удалась, *outSize = фактический размер (может отличатьс€
// от srcSize - plan->totalBytes Ч вызывающий свер€ет и логирует).
bool RepairRebuildFile(const EssFile* ef, const RepairPlan* plan,
                       const unsigned char* src, DWORD srcSize,
                       unsigned char* out, DWORD outCap, DWORD* outSize);
