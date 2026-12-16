// src/4SaveCleaner/SaveRepair.cpp
// ѕравила очистки v1.0 Ч паритет с Wrye Mash "Repair All".
//
// –≈јЋ»«ќ¬јЌќ —≈…„ј— (без чтени€ мастеров):
//   [0] Bad deletes (mosh.py:6011-6026): объект CELL с iMod==0 и подзаписью DELE.
//       —ейв не должен помнить удаление —ќЅ—“¬≈ЌЌќ√ќ объекта Ч группа удал€етс€
//       (вырез из €чейки Ч это легально, так делает и Mash в repair()).
//   [1] Orphan contents (mosh.py:5625-5656): “ќЋ№ ќ записи содержимого
//       (CREC/CNTC/NPCC) без place reference в клетках. ќбъекты €чеек
//       orphan-правило Ќ≈ трогает вообще (вырез живого рефа ломает сейв Ч
//       урок 21.11/22.11, самотест-регресс Ђжива€ параї).
// «ј√Ћ”Ў » (этап 4.4, нужен EsmReader):
//   [2] Debris records (mosh.py:5890-5927): BOOK/CREA/GLOB/NPC_/LEVI/LEVC/FACT,
//       id нет в мастерах и не 10+ цифр -> удалить.
//   [3] Overriding leveled lists (mosh.py:5929-5959): LEVC/LEVI, копи€ != ровно в
//       одном мастере -> удалить.
// ≈сли включЄн гейт, требующий EsmReader, а база мастеров не собрана Ч
// возвращаем false (файл Ќ≈ трогаем), как Mash отказывает при битых мастерах.
//
//  лючевые форматы (docs/savecleaner/wrye-mash-repair-notes.md и
// docs/savecleaner/wrye-mash-orphan-full.md):
//   FRMR 4 байта: 3 б iObj (LE) + 1 б iMod; iMod==0 = Ђсвойї объект сейва;
//   DELE Ч подзапись 4 б int;
//   id содержимого = NAME + "%08X" от индекса Ч ’≈ —, ¬≈–’Ќ»… –≈√»—“–
//   (CREC/CNTC: INDX('i'); NPCC: NPDT('ii'), индекс = второй int).
//   ƒ¬»∆ќ  ѕ»Ў≈“ ¬ NAME-’¬ќ—“ –≈‘ќ¬ ’≈ —-ѕ–≈ƒ—“ј¬Ћ≈Ќ»≈ “ќ√ќ ∆≈ „»—Ћј,
//   „“ќ ¬ INDX (инвариант hex(INDX)==хвост, подтверждЄн OpenMW essimporter).
//   —опоставление реф<->запись Ч “ќЋ№ ќ точное равенство полных строк.
//   Decimal-ключи ("%08d") Ќ» ќ√ƒј не совпадают с hex-хвостами при INDX>=10 Ч
//   это был наш баг 22.11: живые CREC удал€лись как Ђсиротыї.

#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Headers_2HelperFunctions/AngelLogger.h"
#include "Headers_4SaveCleaner/SaveRepair.h"

// “ипы записей как LE u32 (как читает EssParser). ¬ј∆Ќќ: MSVC-константы вида
// 'CELL' Ч это big-endian multichar (0x43454C4C) и Ќ≈ равны LE-значению из
// файла (0x4C4C4543)! Self-test поймал этот баг Ч все сравнени€ типов были
// вечно-false и правила не работали вообще.
#define TYPE_CELL 0x4C4C4543u  // "CELL" LE
#define TYPE_CREC 0x43455243u  // "CREC" LE
#define TYPE_CNTC 0x43544E43u  // "CNTC" LE
#define TYPE_NPCC 0x4343504Eu  // "NPCC" LE
#define TYPE_SCPT 0x54504353u  // "SCPT" LE (v1.1: rematch Ч SCPT.RNAM)

// Ѕуферы плана (модуль синхронен: обработка под g_scBusy, гонок нет).
#define MAX_DEL_RECORDS 20000
#define MAX_CUTS 40000
static DWORD s_delRecordIdx[MAX_DEL_RECORDS];
static RepairCut s_cuts[MAX_CUTS];

// --- v1.1 Rematch: статические буферы фазы ---
#define MAX_CELL_OBJECTS 2048
#define MAX_SCPT_REFS 256
#define MAX_REM_REFMODS 4096

typedef struct RemObj {
    unsigned int combined;   // (iMod<<24)|iObj Ч ключ как в сейве
    char objId[96];
    DWORD frOff;             // смещение ƒјЌЌџ’ FRMR от dataOff записи (байт iMod = frOff+3)
    DWORD mvrfOff;           // смещение данных MVRF от dataOff (0 = нет)
    DWORD objStart, objEnd;  // границы объекта от dataOff
    int hasDele;
} RemObj;

typedef struct RemRefMod { unsigned int iObj; char objId[96]; unsigned int iMod; int dead; } RemRefMod;
typedef struct RemScptRef { DWORD recIdx; unsigned int combined; DWORD rnamDataOff; } RemScptRef;

static RepairPatch s_patches[MAX_PATCHES];
static RemObj s_remObjs[MAX_CELL_OBJECTS];
static unsigned int s_usedKeys[MAX_CELL_OBJECTS * 2];
static int s_badIdx[MAX_CELL_OBJECTS];
static unsigned int s_remTargets[MAX_CELL_OBJECTS];
static RemRefMod s_refMods[MAX_REM_REFMODS];
static RemScptRef s_scptRefs[MAX_SCPT_REFS];
static DWORD s_scptRefCount = 0;

// --- —писок id содержимого (contIds) и matched (orphan) ---
#define MAX_CONT_IDS 4096
static char s_contIds[MAX_CONT_IDS][96];
static DWORD s_contCount = 0;
static char s_matchedIds[MAX_CONT_IDS][96];
static DWORD s_matchedCount = 0;

static bool ContIdsAdd(const char* id) { if (s_contCount >= MAX_CONT_IDS) return false; strncpy(s_contIds[s_contCount], id, 95); s_contIds[s_contCount][95] = 0; ++s_contCount; return true; }
static bool ContIdsHas(const char* id) { for (DWORD i = 0; i < s_contCount; ++i) if (strcmp(s_contIds[i], id) == 0) return true; return false; }
static bool MatchedAdd(const char* id) { if (s_matchedCount >= MAX_CONT_IDS) return false; strncpy(s_matchedIds[s_matchedCount], id, 95); s_matchedIds[s_matchedCount][95] = 0; ++s_matchedCount; return true; }
static bool MatchedHas(const char* id) { for (DWORD i = 0; i < s_matchedCount; ++i) if (strcmp(s_matchedIds[i], id) == 0) return true; return false; }

// ¬се NAME-подзаписи объекта (перва€ = objId; доп. NAME при LVCR-спавне Ч
// подстановка Mash mosh.py:5636-5639: id порождЄнного существа тоже свер€етс€).
static DWORD CollectNames(const unsigned char* obj, DWORD objSize, char names[][96], DWORD cap)
{
    DWORD n = 0, pos = 0;
    while (pos + 8 <= objSize && n < cap)
    {
        if (!EssIsType(obj + pos)) break;
        DWORD sz = EssReadU32(obj + pos + 4);
        if (pos + 8 + sz > objSize) break;
        if (obj[pos] == 'N' && obj[pos + 1] == 'A' && obj[pos + 2] == 'M' && obj[pos + 3] == 'E')
        {
            size_t len = sz < 95 ? sz : 95;
            memcpy(names[n], obj + pos + 8, len);
            names[n][len] = 0;
            ++n;
        }
        pos += 8 + sz;
    }
    return n;
}

static bool HasSubTag(const unsigned char* obj, DWORD objSize, const char tag[4])
{
    DWORD sz = 0;
    return EssFindSub(obj, objSize, tag, &sz) != 0xFFFFFFFF;
}

// ќбход объектов одной CELL. data/dataSize = данные записи CELL.
// ѕеред объектами идут подзаписи €чейки (NAME, DATA, WHGT, AMBI...) Ч до первого FRMR.
// ¬озвращает false при структурной ошибке.
static bool ForEachCellObject(const unsigned char* data, DWORD dataSize,
    void (*visitor)(const unsigned char* obj, DWORD objSize, DWORD iObj, DWORD iMod, void* ctx),
    void* ctx)
{
    DWORD pos = 0;
    for (;;)
    {
        if (pos + 8 > dataSize) return true; // объектов нет Ч €чейка без объектов
        if (!EssIsType(data + pos)) return false;
        DWORD sz = EssReadU32(data + pos + 4);
        if (pos + 8 + sz > dataSize) return false;
        if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
        pos += 8 + sz;
    }
    while (pos + 12 <= dataSize)
    {
        if (!(data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R')) return false;
        DWORD fsz = EssReadU32(data + pos + 4);
        if (fsz != 4) return false;
        DWORD iObj = (DWORD)data[pos + 8] | ((DWORD)data[pos + 9] << 8) | ((DWORD)data[pos + 10] << 16);
        DWORD iMod = (DWORD)data[pos + 11];
        DWORD objStart = pos;
        pos += 12;
        for (;;)
        {
            if (pos >= dataSize) break; // объект закончилс€ ровно с данными CELL (последний объект)
            if (pos + 8 > dataSize) return false; // G.10.16: хвост <8 байт (нет заголовка подзаписи)
            if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
            if (!EssIsType(data + pos)) return false;
            DWORD sz = EssReadU32(data + pos + 4);
            if (pos + 8 + sz > dataSize) return false;
            pos += 8 + sz;
        }
        visitor(data + objStart, pos - objStart, iObj, iMod, ctx);
    }
    return true;
}

//  онтекст прохода matched: правила (нужны, чтобы Ќ≈ помечать matched объекты,
// которые bad-deletes-правило сейчас вырежет Ч их CREC должны стать сиротами,
// как у Mash: repair() идЄт ƒќ orphan-сверки).
typedef struct { const RepairRuleFlags* rules; } MatchCtx;

// --- ѕроход A: заполнение matched по объектам CELL ---
static void VisitMatch(const unsigned char* obj, DWORD objSize, DWORD iObj, DWORD iMod, void* ctx)
{
    (void)iObj;
    const MatchCtx* mc = (const MatchCtx*)ctx;
    // ќбъект под вырез bad-deletes: его им€ не должно защищать CREC
    // (Mash-пор€док: repair удал€ет реф, потом orphan видит CREC сиротой).
    if (mc && mc->rules && mc->rules->badDeletes && iMod == 0 && HasSubTag(obj, objSize, "DELE"))
        return;
    char names[8][96];
    DWORD n = CollectNames(obj, objSize, names, 8);
    for (DWORD k = 0; k < n; ++k)
        if (ContIdsHas(names[k])) MatchedAdd(names[k]);
}

// --- —борка плана ---
static bool IsCustomId(const char* id) // ^\d{10,}$ (Mash reCustomId)
{
    size_t n = strlen(id);
    if (n < 10) return false;
    for (size_t i = 0; i < n; ++i)
        if (id[i] < '0' || id[i] > '9') return false;
    return true;
}

static int DebrisTypeIndex(DWORD type)
{
    switch (type)
    {
        case 0x4B4F4F42: return ESM_T_BOOK; // BOOK
        case 0x41455243: return ESM_T_CREA; // CREA
        case 0x424F4C47: return ESM_T_GLOB; // GLOB
        case 0x2050434E: return ESM_T_NPC_; // NPC_
        case 0x4956454C: return ESM_T_LEVI; // LEVI
        case 0x4356454C: return ESM_T_LEVC; // LEVC
        case 0x54434146: return ESM_T_FACT; // FACT
    }
    return -1;
}

// --- v1.1 Rematch: хелперы фазы ---

// —рез суффикса генерации: если strlen>=8 и последние 8 символов в [0-9A-Z] Ч
// срезать, иначе вернуть как есть (Mash reObjNum = '[0-9A-Z]{8}$').
void EssIdBase(char* out, size_t outCap, const char* id)
{
    if (!out || outCap == 0) return;
    if (!id) { out[0] = 0; return; }
    size_t n = strlen(id);
    if (n >= 8)
    {
        const char* tail = id + n - 8;
        int ok = 1;
        for (size_t i = 0; i < 8; ++i)
        {
            char c = tail[i];
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))) { ok = 0; break; }
        }
        if (ok)
        {
            size_t m = n - 8;
            if (m > outCap - 1) m = outCap - 1;
            memcpy(out, id, m);
            out[m] = 0;
            return;
        }
    }
    size_t m = (n < outCap - 1) ? n : outCap - 1;
    memcpy(out, id, m);
    out[m] = 0;
}

static bool RemAddPatch(RepairPlan* plan, DWORD recIdx, DWORD offInRec, BYTE oldByte, BYTE newByte)
{
    if (plan->patchCount >= MAX_PATCHES)
    {
        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много патчей (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many patches (>%d) Ч refusing to clean."), MAX_PATCHES);
        return false;
    }
    RepairPatch* p = &s_patches[plan->patchCount++];
    p->recIdx = recIdx;
    p->offInRec = offInRec;
    p->oldByte = oldByte;
    p->newByte = newByte;
    return true;
}

static bool RemAddCut(RepairPlan* plan, DWORD recIdx, DWORD start, DWORD end)
{
    if (plan->cutCount >= MAX_CUTS)
    {
        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много вырезов (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many cuts (>%d) Ч refusing to clean."), MAX_CUTS);
        return false;
    }
    RepairCut* cut = &s_cuts[plan->cutCount++];
    cut->recIdx = recIdx;
    cut->r.start = start;
    cut->r.end = end;
    plan->totalBytes += (end - start);
    ++plan->removedByRule[4]; // статистика rematch
    return true;
}

static void RemLog(const char* what, const char* cellId, const RemObj* o, unsigned int newMod)
{
    if (newMod)
        ANGEL_LOG("SAVECLEANER: %s %s %u %u %s -> %u", what, cellId,
            o->combined >> 24, o->combined & 0xFFFFFFu, o->objId, newMod);
    else
        ANGEL_LOG("SAVECLEANER: %s %s %u %u %s", what, cellId,
            o->combined >> 24, o->combined & 0xFFFFFFu, o->objId);
}

static int __cdecl RemCmpPatches(const void* a, const void* b)
{
    const RepairPatch* pa = (const RepairPatch*)a;
    const RepairPatch* pb = (const RepairPatch*)b;
    if (pa->recIdx != pb->recIdx) return pa->recIdx < pb->recIdx ? -1 : 1;
    if (pa->offInRec != pb->offInRec) return pa->offInRec < pb->offInRec ? -1 : 1;
    return 0;
}

static int __cdecl RemCmpCuts(const void* a, const void* b)
{
    const RepairCut* ca = (const RepairCut*)a;
    const RepairCut* cb = (const RepairCut*)b;
    if (ca->recIdx != cb->recIdx) return ca->recIdx < cb->recIdx ? -1 : 1;
    if (ca->r.start != cb->r.start) return ca->r.start < cb->r.start ? -1 : 1;
    return 0;
}

// —бор SCPT.RNAM по всем верхнеуровневым SCPT (в начале фазы Rematch).
// FF FF FF FF = detached (Mash getRef: chr(255)*4) Ч счЄтчик, Ќ≈ патчим.
static bool RemCollectRefsScpt(const EssFile* ef, RepairPlan* plan)
{
    s_scptRefCount = 0;
    plan->cntDetached = 0;
    for (DWORD i = 0; i < ef->recCount; ++i)
    {
        const EssRecord* r = &ef->recs[i];
        if (r->type != TYPE_SCPT) continue;
        const unsigned char* d = ef->buf + r->dataOff;
        DWORD rsz = 0;
        DWORD off = EssFindSub(d, r->size, "RNAM", &rsz);
        if (off == 0xFFFFFFFF || rsz < 4) continue;
        unsigned int iObj = (unsigned int)d[off] | ((unsigned int)d[off + 1] << 8) | ((unsigned int)d[off + 2] << 16);
        unsigned int iMod = (unsigned int)d[off + 3];
        if (iObj == 0xFFFFFFu && iMod == 0xFFu)
        {
            ++plan->cntDetached; // detached Ч не чиним, только счЄтчик
            continue;
        }
        if (s_scptRefCount >= MAX_SCPT_REFS)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много SCPT-рефов (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many SCPT refs (>%d) Ч refusing to clean."), MAX_SCPT_REFS);
            return false;
        }
        s_scptRefs[s_scptRefCount].recIdx = i;
        s_scptRefs[s_scptRefCount].combined = (iMod << 24) | iObj;
        s_scptRefs[s_scptRefCount].rnamDataOff = off;
        ++s_scptRefCount;
    }
    return true;
}

// Rematch одной CELL (mosh.py repair(): проход 1 usedKeys/bad, фаза 2 refMods).
static bool RemCollectCell(const EssFile* ef, const EssRecord* r, DWORD recIdx, RepairPlan* plan, const EsmDb* db)
{
    const unsigned char* data = ef->buf + r->dataOff;
    DWORD dataSize = r->size;

    // ---  онтекст клетки: NAME/DATA до первого FRMR ---
    char cellName[96] = { 0 };
    int haveName = 0, haveData = 0;
    unsigned int flags = 0;
    int gridX = 0, gridY = 0;
    DWORD pos = 0;
    bool failed = false;
    for (;;)
    {
        if (pos + 8 > dataSize) break;
        if (!EssIsType(data + pos)) { failed = true; break; }
        DWORD sz = EssReadU32(data + pos + 4);
        if (pos + 8 + sz > dataSize) { failed = true; break; }
        if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
        if (data[pos] == 'N' && data[pos + 1] == 'A' && data[pos + 2] == 'M' && data[pos + 3] == 'E' && !haveName)
        {
            size_t len = sz < 95 ? sz : 95;
            memcpy(cellName, data + pos + 8, len);
            cellName[len] = 0;
            haveName = 1;
        }
        else if (data[pos] == 'D' && data[pos + 1] == 'A' && data[pos + 2] == 'T' && data[pos + 3] == 'A' && sz >= 12)
        {
            flags = EssReadU32(data + pos + 8);
            gridX = (int)EssReadU32(data + pos + 12);
            gridY = (int)EssReadU32(data + pos + 16);
            haveData = 1;
        }
        pos += 8 + sz;
    }
    if (failed)
    {
        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: CELL не разобрана (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: CELL not parsed (record %d) Ч refusing to clean."), (int)recIdx);
        return false;
    }
    if (pos + 8 > dataSize) return true; // объектов нет Ч клетка не интересна

    char cellId[160];
    if (flags & 1)
    {
        if (!haveName)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: interior CELL без NAME (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: interior CELL without NAME (record %d) Ч refusing to clean."), (int)recIdx);
            return false;
        }
        _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "%s", cellName);
    }
    else
    {
        if (!haveData)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: exterior CELL без DATA (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: exterior CELL without DATA (record %d) Ч refusing to clean."), (int)recIdx);
            return false;
        }
        _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "[%d,%d]", gridX, gridY);
    }

    // --- —бор объектов ---
    int objCount = 0;
    while (!failed && pos + 12 <= dataSize)
    {
        if (!(data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R')) { failed = true; break; }
        if (EssReadU32(data + pos + 4) != 4) { failed = true; break; }
        DWORD iObj = (DWORD)data[pos + 8] | ((DWORD)data[pos + 9] << 8) | ((DWORD)data[pos + 10] << 16);
        DWORD iMod = (DWORD)data[pos + 11];
        DWORD frOff = pos + 8;
        DWORD objStart = pos;
        pos += 12;
        char objId[96] = { 0 };
        DWORD mvrfOff = 0;
        int hasDele = 0;
        int nameCount = 0;
        int subIdx = 0;
        for (;;)
        {
            if (pos >= dataSize) break;
            if (pos + 8 > dataSize) { failed = true; break; } // v1.1: оборванный подрекорд Ч отказ
            if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
            if (!EssIsType(data + pos)) { failed = true; break; }
            DWORD sz = EssReadU32(data + pos + 4);
            if (pos + 8 + sz > dataSize) { failed = true; break; }
            if (data[pos] == 'N' && data[pos + 1] == 'A' && data[pos + 2] == 'M' && data[pos + 3] == 'E' && nameCount == 0)
            {
                size_t len = sz < 95 ? sz : 95;
                memcpy(objId, data + pos + 8, len);
                objId[len] = 0;
                ++nameCount;
            }
            else if (data[pos] == 'N' && data[pos + 1] == 'A' && data[pos + 2] == 'M' && data[pos + 3] == 'E')
            {
                ++nameCount;
            }
            else if (data[pos] == 'M' && data[pos + 1] == 'V' && data[pos + 2] == 'R' && data[pos + 3] == 'F' && subIdx == 1)
            {
                mvrfOff = pos + 8; // MVRF Ч ѕ≈–¬џ… подрекорд сразу после FRMR+NAME
            }
            else if (data[pos] == 'D' && data[pos + 1] == 'E' && data[pos + 2] == 'L' && data[pos + 3] == 'E')
            {
                hasDele = 1;
            }
            ++subIdx;
            pos += 8 + sz;
        }
        if (failed) break;
        if (objCount >= MAX_CELL_OBJECTS)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много объектов клетки (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many cell objects (>%d) Ч refusing to clean."), MAX_CELL_OBJECTS);
            return false;
        }
        RemObj* o = &s_remObjs[objCount++];
        o->combined = (iMod << 24) | iObj;
        lstrcpynA(o->objId, objId, 96);
        o->frOff = frOff;
        o->mvrfOff = mvrfOff;
        o->objStart = objStart;
        o->objEnd = pos;
        o->hasDele = hasDele;
    }
    if (failed)
    {
        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: CELL не разобрана (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: CELL not parsed (record %d) Ч refusing to clean."), (int)recIdx);
        return false;
    }

    // --- ѕроход 1 (mosh.py repair()): usedKeys / bad delete / good / badObjects ---
    int usedCount = 0, badCount = 0;
    for (int k = 0; k < objCount; ++k)
    {
        RemObj* o = &s_remObjs[k];
        unsigned int refKey = o->combined;
        bool inUsed = false;
        for (int u = 0; u < usedCount; ++u)
            if (s_usedKeys[u] == refKey) { inUsed = true; break; }
        if (inUsed)
        {
            // ѕовтор refKey Ч DOUBLED (вырез).
            if (!RemAddCut(plan, recIdx, o->objStart, o->objEnd)) return false;
            ++plan->cntDoubled;
            RemLog("DOUBLED", cellId, o, 0);
            continue;
        }
        unsigned int iMod = refKey >> 24;
        if (iMod == 0)
        {
            if (o->hasDele) continue; // bad delete: фаза 3 уже вырезала (или гейт выключен Ч не трогаем)
            s_usedKeys[usedCount++] = refKey;
            continue;
        }
        char base[96];
        EssIdBase(base, sizeof(base), o->objId);
        const char* refId = EsmRemFind(&db->rematch, cellId, iMod, refKey & 0xFFFFFFu);
        if (refId && lstrcmpA(refId, base) == 0)
        {
            s_usedKeys[usedCount++] = refKey; // good
            continue;
        }
        if (badCount >= MAX_CELL_OBJECTS)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много bad-объектов Ч отказываюсь чистить.", "SAVECLEANER: too many bad objects Ч refusing to clean."));
            return false;
        }
        s_badIdx[badCount++] = k;
    }
    if (badCount == 0) return true;

    // --- refMods: полный скан slots базы с фильтром по клетке ---
    //  люч (iObj, objId ѕќЋЌџ… из базы); повтор ключа > dead (Mash repeatedKeys).
    unsigned int cellIdx = EsmRemCellIdx(&db->rematch, cellId);
    int modCount = 0;
    if (cellIdx != 0xFFFFFFFFu)
    {
        for (unsigned int s = 0; s < ESM_REM_SLOTS; ++s)
        {
            const EsmRemSlot* slot = &db->rematch.slots[s];
            if (slot->cellIdx != cellIdx) continue;
            if (slot->combined == 0xFFFFFFFFu) continue;            // tombstone
            if (slot->combined == 0 && slot->objIdOff == 0) continue; // пустой
            unsigned int iObj = slot->combined & 0xFFFFFFu;
            unsigned int iMod = slot->combined >> 24;
            const char* dbId = db->rematch.strPool + slot->objIdOff;
            int dup = -1;
            for (int m = 0; m < modCount; ++m)
                if (s_refMods[m].iObj == iObj && lstrcmpA(s_refMods[m].objId, dbId) == 0) { dup = m; break; }
            if (dup >= 0)
            {
                s_refMods[dup].dead = 1; // repeatedKeys Ч ключ невалиден
                continue;
            }
            if (modCount >= MAX_REM_REFMODS)
            {
                ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много refMods клетки Ч отказываюсь чистить.", "SAVECLEANER: too many cell refMods Ч refusing to clean."));
                return false;
            }
            RemRefMod* rm = &s_refMods[modCount++];
            rm->iObj = iObj;
            lstrcpynA(rm->objId, dbId, 96);
            rm->iMod = iMod;
            rm->dead = 0;
        }
    }

    // --- ‘аза 2: REMATCHED / NO MASTER / DOUBLED ---
    // ѕроверка зан€тости слота Ч по s_remTargets (цели, зан€тые rematch'ами
    // “≈ ”ў≈… фазы 2), Ќ≈ по usedKeys: иначе тест І10 є1 (REMATCHED при живом
    // good-объекте є4 с той же целью) невыполним. usedKeys += (newMod,iObj)
    // выполн€етс€ (дизайн І5.3).
    int targetCount = 0;
    for (int b = 0; b < badCount; ++b)
    {
        RemObj* o = &s_remObjs[s_badIdx[b]];
        unsigned int iMod = o->combined >> 24;
        unsigned int iObj = o->combined & 0xFFFFFFu;
        char base[96];
        EssIdBase(base, sizeof(base), o->objId);
        unsigned int newMod = 0;
        for (int m = 0; m < modCount; ++m)
        {
            const RemRefMod* rm = &s_refMods[m];
            if (rm->dead) continue;
            if (rm->iObj == iObj && lstrcmpA(rm->objId, base) == 0) { newMod = rm->iMod; break; }
        }
        bool slotTaken = false;
        if (newMod)
        {
            unsigned int newKey = (newMod << 24) | iObj;
            for (int t = 0; t < targetCount; ++t)
                if (s_remTargets[t] == newKey) { slotTaken = true; break; }
        }
        if (newMod && !slotTaken)
        {
            // REMATCHED: патчим “ќЋ№ ќ байт iMod (4-й байт) FRMR / MVRF / RNAM.
            if (!RemAddPatch(plan, recIdx, 16 + o->frOff + 3, (BYTE)(iMod & 0xFF), (BYTE)(newMod & 0xFF)))
                return false;
            if (o->mvrfOff)
            {
                if (!RemAddPatch(plan, recIdx, 16 + o->mvrfOff + 3, (BYTE)(iMod & 0xFF), (BYTE)(newMod & 0xFF)))
                    return false;
            }
            for (DWORD q = 0; q < s_scptRefCount; ++q)
            {
                if (s_scptRefs[q].combined != o->combined) continue; // старый ключ (iMod,iObj)
                const EssRecord* sr = &ef->recs[s_scptRefs[q].recIdx];
                char scptId[96] = { 0 };
                EssGetSubStr(ef->buf + sr->dataOff, sr->size, "NAME", scptId, sizeof(scptId));
                ANGEL_LOG("SAVECLEANER: SCPT RNAM %s %u %u -> %u", scptId, iMod, iObj, newMod);
                if (!RemAddPatch(plan, s_scptRefs[q].recIdx, 16 + s_scptRefs[q].rnamDataOff + 3, (BYTE)(iMod & 0xFF), (BYTE)(newMod & 0xFF)))
                    return false;
            }
            s_remTargets[targetCount++] = (newMod << 24) | iObj;
            s_usedKeys[usedCount++] = (newMod << 24) | iObj;
            ++plan->cntRepaired;
            RemLog("REMATCHED", cellId, o, newMod);
        }
        else if (!newMod)
        {
            if (!RemAddCut(plan, recIdx, o->objStart, o->objEnd)) return false;
            ++plan->cntNoMaster;
            RemLog("NO MASTER", cellId, o, 0);
        }
        else
        {
            if (!RemAddCut(plan, recIdx, o->objStart, o->objEnd)) return false;
            ++plan->cntDoubled;
            RemLog("DOUBLED", cellId, o, 0);
        }
    }
    return true;
}

bool RepairCollect(const EssFile* ef, const RepairRuleFlags* rules, RepairPlan* plan, const EsmDb* db)
{
    memset(plan, 0, sizeof(*plan));
    plan->delRecordIdx = s_delRecordIdx;
    plan->cuts = s_cuts;
    plan->patches = s_patches; // v1.1
    s_contCount = 0;
    s_matchedCount = 0;
    plan->delRecordCount = 0;
    plan->cutCount = 0;
    plan->patchCount = 0;

    // Guard этапа 4.4: debris/overLists требуют собранную базу мастеров.
    if (rules->debris || rules->overLists)
    {
        if (db == NULL || db->masterLoaded == 0)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: включены правила Debris/OverLists, но мастера не прочитаны (loaded=%d) Ч отказываюсь чистить.", "SAVECLEANER: Debris/OverLists rules enabled but masters not read (loaded=%d) Ч refusing to clean."),
                db ? db->masterLoaded : -1);
            return false;
        }
    }
    // Guard v1.1: rematch требует базу Rematch, собранную без ошибок.
    if (rules->rematch)
    {
        if (db == NULL || db->masterLoaded == 0 || !db->rematchValid)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: включЄн Rematch, но база Rematch не готова (loaded=%d, valid=%d) Ч отказываюсь чистить.", "SAVECLEANER: Rematch enabled but the Rematch database is not ready (loaded=%d, valid=%d) Ч refusing to clean."),
                db ? db->masterLoaded : -1, db ? db->rematchValid : -1);
            return false;
        }
    }
    if (!rules->badDeletes && !rules->orphan && !rules->debris && !rules->overLists && !rules->rematch)
        return true; // правил нет Ч файл Ђчистї по нашему набору

    // 1. contIds из CREC/CNTC/NPCC (id = NAME + "%08X" от индекса Ч ’≈ —!).
    for (DWORD i = 0; i < ef->recCount; ++i)
    {
        const EssRecord* r = &ef->recs[i];
        const unsigned char* d = ef->buf + r->dataOff;
        char name[96] = { 0 };
        DWORD indx = 0;
        bool isCont = false;
        if (r->type == TYPE_CREC || r->type == TYPE_CNTC)
        {
            DWORD sz = 0;
            DWORD off = EssFindSub(d, r->size, "NAME", &sz);
            if (off == 0xFFFFFFFF || sz == 0) continue;
            size_t len = sz < 95 ? sz : 95;
            memcpy(name, d + off, len);
            name[len] = 0;
            DWORD sz2 = 0;
            DWORD off2 = EssFindSub(d, r->size, "INDX", &sz2);
            if (off2 == 0xFFFFFFFF || sz2 < 4) continue;
            indx = EssReadU32(d + off2);
            isCont = true;
        }
        else if (r->type == TYPE_NPCC)
        {
            DWORD sz = 0;
            DWORD off = EssFindSub(d, r->size, "NAME", &sz);
            if (off == 0xFFFFFFFF || sz == 0) continue;
            size_t len = sz < 95 ? sz : 95;
            memcpy(name, d + off, len);
            name[len] = 0;
            DWORD sz2 = 0;
            DWORD off2 = EssFindSub(d, r->size, "NPDT", &sz2);
            if (off2 == 0xFFFFFFFF || sz2 < 8) continue;
            indx = EssReadU32(d + off2 + 4); // NPDT 'ii': индекс = второй int
            isCont = true;
        }
        if (!isCont) continue;
        char id[112] = { 0 };
        _snprintf_s(id, sizeof(id), _TRUNCATE, "%s%08X", name, indx);
        if (!ContIdsAdd(id))
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много записей содержимого (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many content records (>%d) Ч refusing to clean."), MAX_CONT_IDS);
            return false;
        }
    }

    // 2. Matched: спецкейс PlayerSaveGame + объекты CELL, ссылающиес€ на contIds.
    //    ѕолный проход по ¬—≈ћ клеткам до удалени€ (Mash-критерий: совпадение
    //    где угодно в сейве защищает запись).
    MatchedAdd("PlayerSaveGame00000000");
    MatchCtx mc; mc.rules = rules;
    for (DWORD i = 0; i < ef->recCount; ++i)
    {
        const EssRecord* r = &ef->recs[i];
        if (r->type != TYPE_CELL) continue;
        if (!ForEachCellObject(ef->buf + r->dataOff, r->size, VisitMatch, &mc))
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: CELL не разобрана (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: CELL not parsed (record %d) Ч refusing to clean."), (int)i);
            return false;
        }
    }

    // 3. ¬ырезы из €чеек: “ќЋ№ ќ bad deletes (DELE-объекты iMod==0). Orphan
    //    объекты €чеек Ќ≈ трогает (Mash: только контент-записи удал€ютс€).
    if (rules->badDeletes)
    {
        for (DWORD i = 0; i < ef->recCount; ++i)
        {
            const EssRecord* r = &ef->recs[i];
            if (r->type != TYPE_CELL) continue;
            // ќбходим объекты вручную, чтобы знать смещение от dataOff:
            const unsigned char* data = ef->buf + r->dataOff;
            DWORD pos = 0;
            bool failed = false;
            for (;;)
            {
                if (pos + 8 > r->size) break;
                if (!EssIsType(data + pos)) { failed = true; break; }
                DWORD sz = EssReadU32(data + pos + 4);
                if (pos + 8 + sz > r->size) { failed = true; break; }
                if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
                pos += 8 + sz;
            }
            while (!failed && pos + 12 <= r->size)
            {
                if (!(data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R')) { failed = true; break; }
                if (EssReadU32(data + pos + 4) != 4) { failed = true; break; }
                DWORD iObj = (DWORD)data[pos + 8] | ((DWORD)data[pos + 9] << 8) | ((DWORD)data[pos + 10] << 16);
                DWORD iMod = (DWORD)data[pos + 11];
                DWORD objStart = pos;
                pos += 12;
                for (;;)
                {
                    if (pos >= r->size) break; // объект закончилс€ ровно с данными CELL (последний объект)
                    if (pos + 8 > r->size) { failed = true; break; } // G.10.17: хвост <8 байт
                    if (data[pos] == 'F' && data[pos + 1] == 'R' && data[pos + 2] == 'M' && data[pos + 3] == 'R') break;
                    if (!EssIsType(data + pos)) { failed = true; break; }
                    DWORD sz = EssReadU32(data + pos + 4);
                    if (pos + 8 + sz > r->size) { failed = true; break; }
                    pos += 8 + sz;
                }
                if (iMod == 0 && HasSubTag(data + objStart, pos - objStart, "DELE"))
                {
                    if (plan->cutCount >= MAX_CUTS)
                    {
                        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много вырезов (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many cuts (>%d) Ч refusing to clean."), MAX_CUTS);
                        return false;
                    }
                    RepairCut* cut = &s_cuts[plan->cutCount++];
                    cut->recIdx = i;
                    cut->r.start = objStart;
                    cut->r.end = pos;
                    plan->totalBytes += (pos - objStart);
                    ++plan->removedByRule[0];
                }
            }
            if (failed)
            {
                ANGEL_LOG(TEXT_RUEN("SAVECLEANER: CELL не разобрана (запись %d) Ч отказываюсь чистить.", "SAVECLEANER: CELL not parsed (record %d) Ч refusing to clean."), (int)i);
                return false;
            }
        }
    }

    // 3.5 Rematch (v1.1, mosh.py repair()): переприв€зка BAD REFs к правильным
    //     мастерам + SCPT.RNAM. —“–ќ√ќ после badDeletes и ƒќ orphan (Mash: repair
    //     идЄт до orphan-сверки; contIds/matched собраны выше Ч как у v1.0,
    //     DELE-кандидаты VisitMatch уже пропускает).
    if (rules->rematch)
    {
        if (!RemCollectRefsScpt(ef, plan)) return false;
        for (DWORD i = 0; i < ef->recCount; ++i)
        {
            const EssRecord* r = &ef->recs[i];
            if (r->type != TYPE_CELL) continue;
            if (!RemCollectCell(ef, r, i, plan, db)) return false;
        }
    }

    // 4. «аписи содержимого без place reference (orphan). “ќЋ№ ќ CREC/CNTC/NPCC;
    //    объекты €чеек не трогаем.
    if (rules->orphan)
    {
        for (DWORD i = 0; i < ef->recCount; ++i)
        {
            const EssRecord* r = &ef->recs[i];
            if (r->type != TYPE_CREC && r->type != TYPE_CNTC && r->type != TYPE_NPCC) continue;
            const unsigned char* d = ef->buf + r->dataOff;
            char name[96] = { 0 };
            DWORD indx = 0;
            bool ok = false;
            if (r->type == TYPE_CREC || r->type == TYPE_CNTC)
            {
                DWORD sz = 0, off = EssFindSub(d, r->size, "NAME", &sz);
                if (off != 0xFFFFFFFF && sz > 0)
                {
                    size_t len = sz < 95 ? sz : 95;
                    memcpy(name, d + off, len);
                    name[len] = 0;
                    DWORD sz2 = 0, off2 = EssFindSub(d, r->size, "INDX", &sz2);
                    if (off2 != 0xFFFFFFFF && sz2 >= 4) { indx = EssReadU32(d + off2); ok = true; }
                }
            }
            else
            {
                DWORD sz = 0, off = EssFindSub(d, r->size, "NAME", &sz);
                if (off != 0xFFFFFFFF && sz > 0)
                {
                    size_t len = sz < 95 ? sz : 95;
                    memcpy(name, d + off, len);
                    name[len] = 0;
                    DWORD sz2 = 0, off2 = EssFindSub(d, r->size, "NPDT", &sz2);
                    if (off2 != 0xFFFFFFFF && sz2 >= 8) { indx = EssReadU32(d + off2 + 4); ok = true; }
                }
            }
            if (!ok) continue;
            char id[112] = { 0 };
            _snprintf_s(id, sizeof(id), _TRUNCATE, "%s%08X", name, indx);
            if (!MatchedHas(id))
            {
                if (plan->delRecordCount >= MAX_DEL_RECORDS)
                {
                    ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много удалений (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many deletions (>%d) Ч refusing to clean."), MAX_DEL_RECORDS);
                    return false;
                }
                s_delRecordIdx[plan->delRecordCount++] = i;
                plan->totalBytes += 16 + r->size;
                ++plan->removedByRule[1];
            }
        }
    }

    // 5. Debris records (mosh.py:5890-5927): BOOK/CREA/GLOB/NPC_/LEVI/LEVC/FACT,
    //    id нет среди мастеров и не 10+ цифр -> удалить запись целиком.
    if (rules->debris)
    {
        for (DWORD i = 0; i < ef->recCount; ++i)
        {
            const EssRecord* r = &ef->recs[i];
            int typeIdx = DebrisTypeIndex(r->type);
            if (typeIdx < 0) continue;
            const unsigned char* d = ef->buf + r->dataOff;
            char id[96] = { 0 };
            if (!EssGetSubStr(d, r->size, "NAME", id, sizeof(id)) || !id[0]) continue;
            char idLower[96];
            EsmLowerStr(idLower, id);
            if (IsCustomId(idLower)) continue;
            if (EsmDbHasId(db, idLower, typeIdx)) continue;
            if (plan->delRecordCount >= MAX_DEL_RECORDS)
            {
                ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много удалений (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many deletions (>%d) Ч refusing to clean."), MAX_DEL_RECORDS);
                return false;
            }
            s_delRecordIdx[plan->delRecordCount++] = i;
            plan->totalBytes += 16 + r->size;
            ++plan->removedByRule[2];
        }
    }

    // 6. Overriding leveled lists (mosh.py:5929-5959): LEVC/LEVI, чь€ копи€ есть
    //    Ќ≈ ровно в одном мастере -> удалить запись целиком.
    if (rules->overLists)
    {
        for (DWORD i = 0; i < ef->recCount; ++i)
        {
            const EssRecord* r = &ef->recs[i];
            if (r->type != 0x4956454C && r->type != 0x4356454C) continue; // LEVI/LEVC
            const unsigned char* d = ef->buf + r->dataOff;
            char id[96] = { 0 };
            if (!EssGetSubStr(d, r->size, "NAME", id, sizeof(id)) || !id[0]) continue;
            char idLower[96];
            EsmLowerStr(idLower, id);
            if (EsmDbLevCount(db, idLower) == 1) continue;
            if (plan->delRecordCount >= MAX_DEL_RECORDS)
            {
                ANGEL_LOG(TEXT_RUEN("SAVECLEANER: слишком много удалений (>%d) Ч отказываюсь чистить.", "SAVECLEANER: too many deletions (>%d) Ч refusing to clean."), MAX_DEL_RECORDS);
                return false;
            }
            s_delRecordIdx[plan->delRecordCount++] = i;
            plan->totalBytes += 16 + r->size;
            ++plan->removedByRule[3];
        }
    }

    // —ортировка индексов удал€емых записей по возрастанию (insertion sort):
    // шаги добавл€ли индексы в пор€дке проходов (orphan > debris > overLists),
    // а RepairRebuildFile требует строго возрастающий массив.
    if (plan->delRecordCount > 1)
    {
        for (DWORD a = 1; a < plan->delRecordCount; ++a)
        {
            DWORD key = s_delRecordIdx[a];
            DWORD b = a;
            while (b > 0 && s_delRecordIdx[b - 1] > key)
            {
                s_delRecordIdx[b] = s_delRecordIdx[b - 1];
                --b;
            }
            s_delRecordIdx[b] = key;
        }
        // —жатие дублей: одна запись может попасть в план дважды (debris + overLists
        // дл€ LEVI/LEVC с id вне мастеров). »наче numRecords и пересборка разойдутс€.
        DWORD w = 0;
        for (DWORD r = 0; r < plan->delRecordCount; ++r)
        {
            if (w > 0 && s_delRecordIdx[w - 1] == s_delRecordIdx[r])
            {
                plan->totalBytes -= 16 + ef->recs[s_delRecordIdx[r]].size; // вернуть вклад дубл€
                continue;
            }
            s_delRecordIdx[w++] = s_delRecordIdx[r];
        }
        plan->delRecordCount = w;
    }

    // v1.1: вырезы badDeletes и rematch интерливаютс€ (разные проходы) Ч
    // RepairRebuildFile требует строгое упор€дочение по (recIdx, start).
    // ѕатчи Ч по (recIdx, offInRec). qsort на уже отсортированных данных
    // даЄт тот же пор€док (ключи уникальны), так что v1.0-путь не мен€етс€.
    if (plan->cutCount > 1)
        qsort(plan->cuts, plan->cutCount, sizeof(RepairCut), RemCmpCuts);
    if (plan->patchCount > 1)
        qsort(plan->patches, plan->patchCount, sizeof(RepairPatch), RemCmpPatches);

    return true;
}

// --- ѕересборка файла по плану (общий код: игра и self-test) ---

//  опирует сегмент [segStart, segEnd) исходной записи в out, примен€€ байтовые
// патчи (v1.1). recStartAbs = dataOff-16 записи (патч offInRec отсчитываетс€ от
// начала записи). ѕатчи с offInRec в вырезанном диапазоне > false;
// src[patchAbs] != oldByte > false; offInRec < 16 (в заголовке) > false.
static bool CopySegWithPatches(const unsigned char* src, DWORD segStart, DWORD segEnd,
                               DWORD recStartAbs, DWORD recIdx,
                               const RepairPlan* plan, DWORD* patchScan,
                               unsigned char* out, DWORD outCap, DWORD* dstPos)
{
    while (*patchScan < (DWORD)plan->patchCount)
    {
        const RepairPatch* p = &plan->patches[*patchScan];
        if (p->recIdx != recIdx) break;
        DWORD patchAbs = recStartAbs + p->offInRec;
        if (patchAbs >= segEnd) break; // патч в следующем сегменте
        if (p->offInRec < 16)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: патч в заголовке записи (запись %d) Ч отказ.", "SAVECLEANER: patch inside record header (record %d) Ч aborting."), (int)recIdx);
            return false;
        }
        if (patchAbs < segStart)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: патч попал внутрь вырезанного диапазона (запись %d) Ч отказ.", "SAVECLEANER: patch fell inside a cut range (record %d) Ч aborting."), (int)recIdx);
            return false; // патч внутри выреза
        }
        if (patchAbs > segStart)
        {
            DWORD len = patchAbs - segStart;
            if (outCap - *dstPos < len) return false;
            memcpy(out + *dstPos, src + segStart, len);
            *dstPos += len;
        }
        if (src[patchAbs] != p->oldByte)
        {
            ANGEL_LOG(TEXT_RUEN("SAVECLEANER: патч не сходитс€ (запись %d, смещение %u: %02X != %02X) Ч отказ.", "SAVECLEANER: patch mismatch (record %d, offset %u: %02X != %02X) Ч aborting."),
                (int)recIdx, p->offInRec, src[patchAbs], p->oldByte);
            return false;
        }
        if (outCap - *dstPos < 1) return false;
        out[(*dstPos)++] = p->newByte;
        segStart = patchAbs + 1;
        ++(*patchScan);
    }
    DWORD len = segEnd - segStart;
    if (len)
    {
        if (outCap - *dstPos < len) return false;
        memcpy(out + *dstPos, src + segStart, len);
        *dstPos += len;
    }
    return true;
}

bool RepairRebuildFile(const EssFile* ef, const RepairPlan* plan,
                       const unsigned char* src, DWORD srcSize,
                       unsigned char* out, DWORD outCap, DWORD* outSize)
{
    if (outCap < ef->recStart) return false;
    memcpy(out, src, ef->recStart); // TES3+HEDR+MAST/GMDT/SCRD/SCRS без изменений
    DWORD dstPos = ef->recStart;
    DWORD delScan = 0, cutScan = 0, patchScan = 0;
    for (DWORD i = 0; i < ef->recCount; ++i)
    {
        if (delScan < plan->delRecordCount && plan->delRecordIdx[delScan] == i)
        {
            // запись удалена целиком; пропускаем ¬—≈ дубли одного индекса
            // (одна запись может попасть в план дважды: debris + overLists)
            do { ++delScan; } while (delScan < plan->delRecordCount && plan->delRecordIdx[delScan] == i);
            continue;
        }
        // ¬ырезы этой записи (r.start/r.end относительно dataOff записи).
        DWORD cutFirst = cutScan;
        DWORD newSize = ef->recs[i].size;
        while (cutScan < plan->cutCount && plan->cuts[cutScan].recIdx == i)
        {
            newSize -= (plan->cuts[cutScan].r.end - plan->cuts[cutScan].r.start);
            ++cutScan;
        }
        if (outCap - dstPos < 16) return false;
        memcpy(out + dstPos, src + ef->recs[i].dataOff - 16, 16); // заголовок 16 б
        EssWriteU32(out + dstPos + 4, newSize);                   // новый size
        dstPos += 16;
        DWORD recStartAbs = ef->recs[i].dataOff - 16;
        DWORD srcp = ef->recs[i].dataOff;
        for (DWORD c = cutFirst; c < cutScan; ++c)
        {
            if (!CopySegWithPatches(src, srcp, ef->recs[i].dataOff + plan->cuts[c].r.start,
                                    recStartAbs, i, plan, &patchScan, out, outCap, &dstPos))
                return false;
            srcp = ef->recs[i].dataOff + plan->cuts[c].r.end;
        }
        if (!CopySegWithPatches(src, srcp, ef->recs[i].dataOff + ef->recs[i].size,
                                recStartAbs, i, plan, &patchScan, out, outCap, &dstPos))
            return false;
    }
    if (patchScan != (DWORD)plan->patchCount)
    {
        // ѕатч на удалЄнной записи или за пределами файла Ч отказ.
        ANGEL_LOG(TEXT_RUEN("SAVECLEANER: патчи не все применены (%d из %d) Ч отказ.", "SAVECLEANER: not all patches applied (%d of %d) Ч aborting."), patchScan, plan->patchCount);
        return false;
    }
    // —лужебные пол€ (numRecords в HEDR; TES3.size Ч размер шапки Ч не мен€етс€,
    // шапку мы не перестраиваем). ≈диный код дл€ игры и self-test.
    if (!EssFixupHeader(ef, out, dstPos, plan->delRecordIdx, plan->delRecordCount))
        return false;
    *outSize = dstPos;
    return true;
}
