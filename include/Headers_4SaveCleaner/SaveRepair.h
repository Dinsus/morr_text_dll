#pragma once
// SaveRepair: правила очистки (паритет с Wrye Mash "Repair All", v1.0/v1.1).
// ѕравила: docs/SaveCleaner.md Ђѕравила очистки v1ї, docs/savecleaner/wrye-mash-repair-notes.md.
// v1.0: bad deletes + orphan contents + debris + overLists (debris/overLists нужен EsmReader).
// v1.1: + rematch (переприв€зка BAD REFs и SCPT.RNAM, нужен EsmReader: EsmRematch).
//       ѕор€док фаз: badDeletes -> rematch -> orphan -> debris -> overLists.

#include <windows.h>
#include "Headers_4SaveCleaner/EssParser.h"
#include "Headers_4SaveCleaner/EsmReader.h"

typedef struct RepairRange { DWORD start; DWORD end; } RepairRange; // [start, end)

// ¬ырез ¬Ќ”“–» данных записи (например, объект CELL). —мещени€ относительно dataOff записи.
typedef struct RepairCut { DWORD recIdx; RepairRange r; } RepairCut;

#define MAX_PATCHES 20000  // v1.1: макс. число байтовых патчей (rematch)

// v1.1: точечный патч байта. offInRec Ч смещение ќ“ Ќј„јЋј «јѕ»—» (16-б заголовок
// включЄн); oldByte Ч контрольное значение в исходнике, newByte Ч замена.
typedef struct RepairPatch { DWORD recIdx; DWORD offInRec; BYTE oldByte; BYTE newByte; } RepairPatch;

typedef struct RepairRuleFlags {
    bool badDeletes;
    bool orphan;
    bool debris;
    bool overLists;
    bool rematch;       // v1.1
} RepairRuleFlags;

typedef struct RepairPlan {
    DWORD delRecordCount;        // верхнеуровневые записи, удалЄнные целиком
    DWORD* delRecordIdx;         // их индексы (сортированы по возрастанию)
    DWORD cutCount;              // внутренние вырезы в данных записей
    RepairCut* cuts;             // массив вырезов
    RepairPatch* patches;        // v1.1: байтовые патчи (сортированы по recIdx/offInRec)
    int patchCount;              // v1.1
    int removedByRule[5];        // статистика: [0]=badDeletes, [1]=orphan, [2]=debris, [3]=overLists, [4]=rematch
    DWORD totalBytes;            // суммарный объЄм удал€емого
    int cntRepaired;             // v1.1: rematch Ч объектов переприв€зано (REMATCHED)
    int cntNoMaster;             // v1.1: rematch Ч объектов вырезано (NO MASTER)
    int cntDoubled;              // v1.1: rematch Ч объектов вырезано (DOUBLED)
    int cntDetached;             // v1.1: rematch Ч SCPT.RNAM = FF FF FF FF (не тронуты)
} RepairPlan;

// v1.1: срез суффикса генерации из id сейва: если strlen>=8 и последние 8
// символов в [0-9A-Z] Ч срезать, иначе вернуть как есть (регекс Mash '[0-9A-Z]{8}$').
void EssIdBase(char* out, size_t outCap, const char* id);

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
