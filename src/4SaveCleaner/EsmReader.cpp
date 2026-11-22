#include "stdafx.h"
#include "EsmReader.h"

// ================= ’эш и строки =================

unsigned int EsmHashId(const char* s)
{
    unsigned int h = 2166136261u;
    for (; *s; s++)
    {
        h ^= (unsigned char)(*s);
        h *= 16777619u;
    }
    return h;
}

void EsmLowerStr(char* dst, const char* src)
{
    while (*src)
    {
        char c = *src++;
        if (c >= 'A' && c <= 'Z') c += 32;
        *dst++ = c;
    }
    *dst = 0;
}

bool EsmIsMasterFileName(const char* name)
{
    size_t n = lstrlenA(name);
    if (n < 5) return false;
    const char* tail = name + n - 4;
    return (_strnicmp(tail, ".esm", 4) == 0 || _strnicmp(tail, ".esp", 4) == 0);
}

// ================= Ѕаза =================

static int EsmFindSlot(const EsmDb* db, unsigned int hash, const char* id)
{
    int idx = db->buckets[hash % ESM_BUCKETS];
    while (idx >= 0)
    {
        if (lstrcmpA(db->pool[idx].id, id) == 0) return idx;
        idx = db->pool[idx].next;
    }
    return -1;
}

static EsmEntry* EsmInsert(EsmDb* db, unsigned int hash, const char* id, char type)
{
    int idx = EsmFindSlot(db, hash, id);
    if (idx >= 0)
    {
        return &db->pool[idx];
    }
    if (db->poolCount >= ESM_MAX_POOL)
        return NULL; // переполнение пула Ч отказ без падени€
    idx = db->poolCount++;
    lstrcpynA(db->pool[idx].id, id, ESM_ID_LEN);
    db->pool[idx].type = type;
    db->pool[idx].lastMaster = -1;
    db->pool[idx].masterCount = 0;
    db->pool[idx].next = db->buckets[hash % ESM_BUCKETS];
    db->buckets[hash % ESM_BUCKETS] = idx;
    return &db->pool[idx];
}

void EsmDbInit(EsmDb* db, const char* dataFilesDir)
{
    memset(db, 0, sizeof(EsmDb));
    lstrcpynA(db->dataFilesDir, dataFilesDir, ESM_FILE_PATH_LEN);
    for (int i = 0; i < ESM_BUCKETS; i++) db->buckets[i] = -1;
    // Built-in глобалы (Mash setDebrisIds): заведомо существующие в игре.
    EsmEntry* e1 = EsmInsert(db, EsmHashId("monthstorespawn"), "monthstorespawn", ESM_T_GLOB);
    if (e1) { e1->lastMaster = 1; e1->masterCount = 1; }
    EsmEntry* e2 = EsmInsert(db, EsmHashId("dayspassed"), "dayspassed", ESM_T_GLOB);
    if (e2) { e2->lastMaster = 1; e2->masterCount = 1; }
}

void EsmDbFree(EsmDb* db)
{
    memset(db, 0, sizeof(EsmDb));
}

// ================= —канирование мастера =================

// ¬озвращает индекс типа по тегу записи или -1
static int EsmTypeIndexFromTag(unsigned int tag)
{
    // “еги уже прочитаны как LE u32 из файла
    switch (tag)
    {
        case 0x4B4F4F42: return ESM_T_BOOK; // 'BOOK'
        case 0x41455243: return ESM_T_CREA; // 'CREA'
        case 0x424F4C47: return ESM_T_GLOB; // 'GLOB'
        case 0x2050434E: return ESM_T_NPC_; // 'NPC_'
        case 0x4956454C: return ESM_T_LEVI; // 'LEVI'
        case 0x4356454C: return ESM_T_LEVC; // 'LEVC'
        case 0x54434146: return ESM_T_FACT; // 'FACT'
    }
    return -1;
}

bool EsmScanMaster(EsmDb* db, const char* fileName, int masterIndex)
{
    char full[ESM_FILE_PATH_LEN];
    bool hasPath = (strchr(fileName, '\\') != NULL || strchr(fileName, '/') != NULL || strchr(fileName, ':') != NULL);
    if (!hasPath && db->dataFilesDir[0] && lstrcmpA(db->dataFilesDir, ".") != 0)
    {
        lstrcpyA(full, db->dataFilesDir);
        int n = lstrlenA(full);
        if (n > 0 && full[n - 1] != '\\' && full[n - 1] != '/') lstrcatA(full, "\\");
        lstrcatA(full, fileName);
    }
    else
    {
        lstrcpyA(full, fileName);
    }

    HANDLE h = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;

    BYTE head[16];
    DWORD got = 0;
    bool ok = true;
    if (!ReadFile(h, head, 16, &got, NULL) || got != 16) { CloseHandle(h); return false; }
    // TES3-заголовок: "TES3" + size(4) + unknown(4) + flags(4) Ч пропускаем
    if (*(unsigned int*)head != 0x33534554) { CloseHandle(h); return false; } // 'TES3' LE

    // HEDR: 8-б заголовок (type+size, Ѕ≈« unknown/flags) + data 300 б Ч пропускаем.
    // ¬Ќ»ћјЌ»≈: в .esm/.esp у HEDR, MAST и DATA заголовки 8-б; у остальных записей 16-б.
    // (ѕроверено зондом на Morrowind/Bloodmoon/Tribunal/Tamriel_Data .esm.)
    BYTE hed[8];
    if (!ReadFile(h, hed, 8, &got, NULL) || got != 8) { CloseHandle(h); return false; }
    unsigned int hedSize = *(unsigned int*)(hed + 4);
    if (hedSize > 1024) { CloseHandle(h); return false; }
    SetFilePointer(h, hedSize, NULL, FILE_CURRENT);

    BYTE rec8[8];
    char id[ESM_ID_LEN];
    char idLower[ESM_ID_LEN];
    while (true)
    {
        if (!ReadFile(h, rec8, 8, &got, NULL))
        {
            ok = (GetLastError() == ERROR_HANDLE_EOF || GetFileSize(h, NULL) == SetFilePointer(h, 0, NULL, FILE_CURRENT));
            break;
        }
        if (got == 0) break; // EOF
        if (got != 8) { ok = false; break; }
        unsigned int tag = *(unsigned int*)rec8;
        unsigned int size = *(unsigned int*)(rec8 + 4);
        if (tag == 0x5453414D || tag == 0x41544144) // 'MAST' / 'DATA' Ч 8-б заголовки
        {
            SetFilePointer(h, size, NULL, FILE_CURRENT);
            continue;
        }
        // остальные записи: дочитываем unknown+flags (ещЄ 8 б заголовка)
        if (!ReadFile(h, rec8, 8, &got, NULL) || got != 8) { ok = false; break; }
        int typeIdx = EsmTypeIndexFromTag(tag);
        if (typeIdx >= 0)
        {
            // data записи: NAME(4) + size(4) + строка id. „итаем заголовок подзаписи.
            BYTE subHead[8];
            DWORD gotSub = 0;
            if (!ReadFile(h, subHead, 8, &gotSub, NULL) || gotSub != 8) { ok = false; break; }
            if (*(unsigned int*)subHead == 0x454D414E) // 'NAME' LE
            {
                DWORD idLen = *(unsigned int*)(subHead + 4);
                if (idLen > ESM_ID_LEN - 1) idLen = ESM_ID_LEN - 1;
                DWORD idGot = 0;
                if (!ReadFile(h, id, idLen, &idGot, NULL)) { ok = false; break; }
                id[idGot] = 0;
                EsmLowerStr(idLower, id);
                unsigned int hash = EsmHashId(idLower);
                EsmEntry* e = EsmInsert(db, hash, idLower, (char)typeIdx);
                if (e)
                {
                    if (e->lastMaster != masterIndex)
                    {
                        e->lastMaster = masterIndex;
                        e->masterCount++;
                    }
                }
                // остаток data пропускаем
                DWORD rest = size - 8 - idGot;
                if (rest > 0) SetFilePointer(h, rest, NULL, FILE_CURRENT);
            }
            else
            {
                // NAME не первый Ч пропускаем data целиком (минус уже прочитанные 8)
                DWORD rest = size > 8 ? size - 8 : 0;
                if (rest > 0) SetFilePointer(h, rest, NULL, FILE_CURRENT);
            }
        }
        else
        {
            // не нужный тип Ч пропускаем data
            SetFilePointer(h, size, NULL, FILE_CURRENT);
        }
    }
    CloseHandle(h);
    return ok;
}

// ================= «агрузка мастеров из сейва =================

// mastNames: массив указателей на имена мастеров (cstring), mastCount Ч количество.
// Guard как у Mash: >10 мастеров Ч отказ (пишем в errBuf, возвращаем false).
bool EsmDbLoadFromSave(EsmDb* db, const void* mastNames, int mastCount, char* errBuf, int errSize, int* outMasterCount)
{
    if (outMasterCount) *outMasterCount = 0;
    if (errBuf && errSize > 0) errBuf[0] = 0;
    if (mastCount > 10)
    {
        if (errBuf)
            _snprintf_s(errBuf, errSize, _TRUNCATE, "File master list is out of date (%d masters). Please edit masters before attempting repair.", mastCount);
        return false;
    }
    const char* const* names = (const char* const*)mastNames;
    int loaded = 0;
    for (int i = 0; i < mastCount; i++)
    {
        if (!names[i] || !names[i][0]) continue;
        if (!EsmIsMasterFileName(names[i])) continue;
        if (EsmScanMaster(db, names[i], i + 1))
            loaded++;
    }
    if (outMasterCount) *outMasterCount = loaded;
    db->masterLoaded = loaded;
    return true;
}

// ================= «апросы =================

bool EsmDbHasId(const EsmDb* db, const char* idLower, int typeIndex)
{
    if (typeIndex < 0 || typeIndex >= ESM_T_COUNT) return false;
    unsigned int hash = EsmHashId(idLower);
    int idx = EsmFindSlot(db, hash, idLower);
    if (idx < 0) return false;
    return db->pool[idx].type == typeIndex;
}

int EsmDbLevCount(const EsmDb* db, const char* idLower)
{
    unsigned int hash = EsmHashId(idLower);
    int idx = EsmFindSlot(db, hash, idLower);
    if (idx < 0) return 0;
    char t = db->pool[idx].type;
    if (t != ESM_T_LEVI && t != ESM_T_LEVC) return 0;
    return db->pool[idx].masterCount;
}
