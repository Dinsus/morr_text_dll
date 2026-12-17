// tools/SaveCleanerSelfTest/main.cpp
// Самотест правил SaveCleaner v1.0 (HealthEngine4).
//
// Проверяет РЕАЛЬНЫЙ код модуля (src/4SaveCleaner/EssParser.cpp +
// SaveRepair.cpp + EsmReader.cpp): берём настоящий .ess, подсаживаем в
// КОПИЮ (в памяти) грязь Wrye-Mash-классификации:
//   [0] bad delete  — объект CELL с iMod==0 и подзаписью DELE (вырезается);
//   [1] orphan      — запись CREC без place reference в CELL (удаляется);
//   [2] РЕГРЕСС     — «живая пара»: объект с hex-хвостом + его CREC с тем же
//       числом в INDX (должна ОСТАТЬСЯ — это был наш баг 22.11, см.
//       docs/savecleaner/wrye-mash-orphan-full.md: decimal-ключи удаляли живых);
//   [3] РЕГРЕСС     — LVCR-спавнер: объект с доп. NAME (id порождённого
//       существа) + CREC этого существа (подстановка Mash mosh.py:5636-5639);
//   [4] debris      — BOOK с id, которого нет в мини-мастерах (удаляется);
//   [5] overlists   — LEVC, чья копия есть в 2 мини-мастерах (удаляется);
//   [6] РЕГРЕСС     — BOOK и LEVI из мини-мастеров (в 1 мастере) — остаются.
// Затем RepairCollect должен найти ТОЛЬКО [0][1][4][5], RepairRebuildFile —
// вырезать их, а живые [2][3][6] — не тронуть. Мини-мастера создаются
// тестом в папке savecleaner_selftest_masters\ и удаляются при PASS.
//
// Файл на диске НЕ трогается (отладочные копии — рядом с exe, при PASS удаляются).
// Запуск: savecleaner_selftest.exe <путь к .ess>
// Код возврата: 0 = PASS, 1 = FAIL.

#include "stdafx.h"          // stub (windows.h/stdio, EXPORT/PRIVATE)
#include <stdarg.h>
#include <string.h>
#include "Headers_4SaveCleaner/EssParser.h"
#include "Headers_4SaveCleaner/EsmReader.h"
#include "Headers_4SaveCleaner/EsmRematch.h"
#include "Headers_4SaveCleaner/SaveRepair.h"

#define FOURCC(a, b, c, d) (((DWORD)(a)) | ((DWORD)(b) << 8) | ((DWORD)(c) << 16) | ((DWORD)(d) << 24))
#define TYPE_CELL FOURCC('C', 'E', 'L', 'L')
#define TYPE_CREC FOURCC('C', 'R', 'E', 'C')
#define TYPE_SCPT FOURCC('S', 'C', 'P', 'T')

// --- Флаг языка для TEXT_RUEN в коде SaveCleaner (в DLL его поднимает ядро; тест сам по себе) ---
bool g_EnableRussianLocalization = true;  // RU — самотест остаётся русским, как боевой режим =1

// --- Заглушки AngelLogger (в DLL его поднимает ядро; тест сам по себе) ---
void PRIVATE LogAngel(const char* functionName, const char* sourceFile, int line, const char* format, ...)
{
    (void)functionName; (void)sourceFile; (void)line;
    va_list ap;
    va_start(ap, format);
    char buf[1024];
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, format, ap);
    va_end(ap);
    FILE* f = fopen("savecleaner_selftest.log", "a");
    if (f) { fprintf(f, "%s\n", buf); fclose(f); }
    printf("%s\n", buf);
}
void FlushAngelLogs(bool crashSafe) { (void)crashSafe; }
void AngelLogRaw(const char* filePath, const char* line) { (void)filePath; (void)line; }

// --- Мини-фреймворк проверок ---
static int g_failed = 0;
static int g_checked = 0;
#define CHECK(cond, msg) do { ++g_checked; \
    if (cond) { printf("  ok  : %s\n", msg); } \
    else { ++g_failed; printf("  FAIL: %s\n", msg); } } while (0)
#define CHECKF(cond, fmt, ...) do { ++g_checked; \
    if (cond) { printf("  ok  : " fmt "\n", __VA_ARGS__); } \
    else { ++g_failed; printf("  FAIL: " fmt "\n", __VA_ARGS__); } } while (0)

// --- Утилиты ---
static unsigned char* LoadFile(const char* path, DWORD* pfsz)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD fsz = GetFileSize(h, NULL);
    unsigned char* b = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, fsz);
    DWORD rd = 0;
    if (!b || !ReadFile(h, b, fsz, &rd, NULL) || rd != fsz)
    {
        if (b) HeapFree(GetProcessHeap(), 0, b);
        CloseHandle(h);
        return NULL;
    }
    CloseHandle(h);
    *pfsz = fsz;
    return b;
}

static bool WriteAll(const char* path, const unsigned char* b, DWORD sz)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(h, b, sz, &wr, NULL) && wr == sz;
    CloseHandle(h);
    return ok;
}

// Вставка ins в буфер b на позиции pos; *psz растёт. Старый буфер освобождается.
static unsigned char* InsertBytes(unsigned char* b, DWORD* psz, DWORD pos, const unsigned char* ins, DWORD insLen)
{
    DWORD old = *psz;
    unsigned char* nb = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, old + insLen);
    if (!nb) return NULL;
    memcpy(nb, b, pos);
    memcpy(nb + pos, ins, insLen);
    memcpy(nb + pos + insLen, b + pos, old - pos);
    HeapFree(GetProcessHeap(), 0, b);
    *psz = old + insLen;
    return nb;
}

// Поиск подстроки (обычный memmem-аналог).
static bool MemFind(const unsigned char* hay, DWORD hayLen, const char* needle)
{
    size_t nlen = strlen(needle);
    if (hayLen < nlen) return false;
    for (DWORD i = 0; i + (DWORD)nlen <= hayLen; ++i)
        if (memcmp(hay + i, needle, nlen) == 0) return true;
    return false;
}

// --- Вставки грязи и живых пар ---
// bad delete: FRMR(8+4) + NAME(8+21) + DELE(8+4) = 53 байта (в конец данных CELL).
static DWORD BuildBadDelete(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "FRMR", 4); EssWriteU32(out + p + 4, 4); p += 8;
    out[p++] = 0x56; out[p++] = 0x34; out[p++] = 0x12; out[p++] = 0x00; // iObj=0x123456 LE, iMod=0
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 21); p += 8;
    memcpy(out + p, "sc_selftest_dead_ref", 20); p += 20; out[p++] = 0;
    memcpy(out + p, "DELE", 4); EssWriteU32(out + p + 4, 4); p += 8;
    EssWriteU32(out + p, 1); p += 4; // DELE = 1 (удалён)
    return p; // 53
}

// orphan CREC: NAME(8+17) + INDX(8+4) = 37 байт данных; запись 16+37 = 53.
// id содержимого = "sc_orphan_basket" + "%08X"(0x777) — его нет ни в одном CELL.
static DWORD BuildOrphanCrec(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "CREC", 4); EssWriteU32(out + p + 4, 37); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 17); p += 8;
    memcpy(out + p, "sc_orphan_basket", 16); p += 16; out[p++] = 0;
    memcpy(out + p, "INDX", 4); EssWriteU32(out + p + 4, 4); p += 8;
    EssWriteU32(out + p, 0x777); p += 4; // index = 1911 -> хвост "00000777"
    return p; // 53
}

// ЖИВАЯ ПАРА (регресс бага 22.11): объект CELL с hex-хвостом "0000000B"
// + CREC с INDX = 0xB = 11. contId = "sc_live_creat0000000B" == имя рефа.
static DWORD BuildLiveObject(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "FRMR", 4); EssWriteU32(out + p + 4, 4); p += 8;
    out[p++] = 0x33; out[p++] = 0x22; out[p++] = 0x11; out[p++] = 0x00; // iObj=0x112233 LE, iMod=0
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 21); p += 8;
    memcpy(out + p, "sc_live_creat0000000B", 21); p += 21; // 21 символ, БЕЗ \0 (как движок)
    return p; // 41
}
static DWORD BuildLiveCrec(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "CREC", 4); EssWriteU32(out + p + 4, 33); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 13); p += 8;
    memcpy(out + p, "sc_live_creat", 13); p += 13; // БЕЗ \0
    memcpy(out + p, "INDX", 4); EssWriteU32(out + p + 4, 4); p += 8;
    EssWriteU32(out + p, 11); p += 4; // INDX=11 -> contId "sc_live_creat0000000B"
    return p; // 16+33 = 49
}

// LVCR-спавнер (регресс подстановки Mash): объект с NAME (id списка), LVCR(1),
// доп. NAME (id порождённого существа "sc_live_creat0000000C") + CREC INDX=12.
static DWORD BuildLvcrObject(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "FRMR", 4); EssWriteU32(out + p + 4, 4); p += 8;
    out[p++] = 0x55; out[p++] = 0x44; out[p++] = 0x33; out[p++] = 0x00; // iObj=0x334455 LE, iMod=0
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 15); p += 8;
    memcpy(out + p, "sc_spawner_list", 15); p += 15; // БЕЗ \0
    memcpy(out + p, "LVCR", 4); EssWriteU32(out + p + 4, 1); p += 8;
    out[p++] = 1; // LVCR = 1 (спавнен)
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 21); p += 8;
    memcpy(out + p, "sc_live_creat0000000C", 21); p += 21; // БЕЗ \0
    return p; // 73
}
static DWORD BuildLvcrCrec(unsigned char out[128])
{
    DWORD p = 0;
    memcpy(out + p, "CREC", 4); EssWriteU32(out + p + 4, 33); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, 13); p += 8;
    memcpy(out + p, "sc_live_creat", 13); p += 13; // БЕЗ \0
    memcpy(out + p, "INDX", 4); EssWriteU32(out + p + 4, 4); p += 8;
    EssWriteU32(out + p, 12); p += 4; // INDX=12 -> contId "sc_live_creat0000000C"
    return p; // 49
}

// Верхнеуровневая запись с NAME-подзаписью (для debris/overlists-кейсов).
// data = NAME(4) + size(4) + cstring(id). Запись 16 + data.
static DWORD BuildNamedRecord(unsigned char out[160], const char* tag, const char* id)
{
    DWORD p = 0;
    memcpy(out + p, tag, 4); EssWriteU32(out + p + 4, 4 + 4 + (DWORD)strlen(id) + 1); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, (DWORD)strlen(id) + 1); p += 8;
    memcpy(out + p, id, strlen(id) + 1); p += (DWORD)strlen(id) + 1;
    return p;
}

// --- v1.1 Rematch: билдеры синтетических структур ---
// MAST-запись (8-б заголовок + cstring) — формат одинаков для .esm-файлов и .ess-сейва.
static DWORD BuildMastEntry(unsigned char* out, const char* name)
{
    DWORD p = 0;
    memcpy(out + p, "MAST", 4); EssWriteU32(out + p + 4, (DWORD)strlen(name) + 1); p += 8;
    memcpy(out + p, name, strlen(name) + 1); p += (DWORD)strlen(name) + 1;
    return p;
}

// MVRF-подзапись: 8-б заголовок + 4 б (3 б iObj LE + 1 б iMod).
static DWORD BuildMvrf(unsigned char out[16], DWORD iObj, BYTE iMod)
{
    DWORD p = 0;
    memcpy(out + p, "MVRF", 4); EssWriteU32(out + p + 4, 4); p += 8;
    out[p++] = (BYTE)(iObj & 0xFF);
    out[p++] = (BYTE)((iObj >> 8) & 0xFF);
    out[p++] = (BYTE)((iObj >> 16) & 0xFF);
    out[p++] = iMod;
    return p;
}

// Объект CELL: FRMR(8+4) + NAME(8+cstring) + [extra подзаписи, например MVRF].
static DWORD BuildCellObject(unsigned char* out, DWORD iObj, BYTE iMod,
                             const char* name, const unsigned char* extra, DWORD extraLen)
{
    DWORD p = 0;
    memcpy(out + p, "FRMR", 4); EssWriteU32(out + p + 4, 4); p += 8;
    out[p++] = (BYTE)(iObj & 0xFF);
    out[p++] = (BYTE)((iObj >> 8) & 0xFF);
    out[p++] = (BYTE)((iObj >> 16) & 0xFF);
    out[p++] = iMod;
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, (DWORD)strlen(name) + 1); p += 8;
    memcpy(out + p, name, strlen(name) + 1); p += (DWORD)strlen(name) + 1;
    if (extra && extraLen) { memcpy(out + p, extra, extraLen); p += extraLen; }
    return p;
}

// CELL-запись: 16-б заголовок + NAME + DATA(12: flags,gridX,gridY) + объекты.
static DWORD BuildCellRecord(unsigned char* out, const char* cellName,
                             unsigned int flags, int x, int y,
                             const unsigned char* objects, DWORD objectsLen)
{
    DWORD dataLen = (8 + (DWORD)strlen(cellName) + 1) + (8 + 12) + objectsLen;
    DWORD p = 0;
    memcpy(out + p, "CELL", 4); EssWriteU32(out + p + 4, dataLen); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, (DWORD)strlen(cellName) + 1); p += 8;
    memcpy(out + p, cellName, strlen(cellName) + 1); p += (DWORD)strlen(cellName) + 1;
    memcpy(out + p, "DATA", 4); EssWriteU32(out + p + 4, 12); p += 8;
    EssWriteU32(out + p, flags); EssWriteU32(out + p + 4, (DWORD)x); EssWriteU32(out + p + 8, (DWORD)y);
    p += 12;
    if (objectsLen) { memcpy(out + p, objects, objectsLen); p += objectsLen; }
    return p;
}

// SCPT-запись: NAME(id) + SCHD(52) + RNAM(4). delFlag/recFlag обнулены.
static DWORD BuildScptRecord(unsigned char out[160], const char* id,
                             const unsigned char schd[52], const unsigned char rnam[4])
{
    DWORD dataLen = (8 + (DWORD)strlen(id) + 1) + (8 + 52) + (8 + 4);
    DWORD p = 0;
    memcpy(out + p, "SCPT", 4); EssWriteU32(out + p + 4, dataLen); p += 8;
    EssWriteU32(out + p, 0); EssWriteU32(out + p + 4, 0); p += 8; // delFlag/recFlag
    memcpy(out + p, "NAME", 4); EssWriteU32(out + p + 4, (DWORD)strlen(id) + 1); p += 8;
    memcpy(out + p, id, strlen(id) + 1); p += (DWORD)strlen(id) + 1;
    memcpy(out + p, "SCHD", 4); EssWriteU32(out + p + 4, 52); p += 8;
    memcpy(out + p, schd, 52); p += 52;
    memcpy(out + p, "RNAM", 4); EssWriteU32(out + p + 4, 4); p += 8;
    memcpy(out + p, rnam, 4); p += 4;
    return p;
}

// Синтетический .ess: TES3(16, size=header-16) + HEDR(8+300, numRecords на 320) +
// MAST(cstring)+DATA(8) по каждому мастеру + записи. recCount пишется на смещение 320.
static unsigned char* BuildSave(const char* const mastNames[], int mastCount,
                                const unsigned char* records, DWORD recordsLen,
                                DWORD recCount, DWORD* pfsz)
{
    DWORD headerSize = 16 + 8 + 300;
    for (int i = 0; i < mastCount; ++i)
        headerSize += 8 + (DWORD)strlen(mastNames[i]) + 1 + 16; // MAST + DATA
    DWORD total = headerSize + recordsLen;
    unsigned char* b = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, total);
    if (!b) return NULL;
    DWORD p = 0;
    memcpy(b + p, "TES3", 4); p += 4;
    EssWriteU32(b + p, headerSize - 16); p += 4; // TES3.size = шапка после TES3
    EssWriteU32(b + p, 0); EssWriteU32(b + p + 4, 0); p += 8;
    memcpy(b + p, "HEDR", 4); EssWriteU32(b + p + 4, 300); p += 8;
    memset(b + p, 0, 300); p += 300;
    for (int i = 0; i < mastCount; ++i)
    {
        p += BuildMastEntry(b + p, mastNames[i]);
        memcpy(b + p, "DATA", 4); EssWriteU32(b + p + 4, 8); p += 8;
        memset(b + p, 0, 8); p += 8;
    }
    EssWriteU32(b + 320, recCount); // numRecords в последних 4 б HEDR-данных
    if (recordsLen) { memcpy(b + p, records, recordsLen); p += recordsLen; }
    *pfsz = p;
    return b;
}

// --- Мини-мастера (.esm): TES3(16) + HEDR(8+300) + записи (16+data) ---
// ВНИМАНИЕ: как в РЕАЛЬНЫХ .esm — у HEDR/MAST/DATA заголовки 8-б (type+size).
static bool WriteMiniMaster(const char* path, const char* tags[], const char* ids[], int n)
{
    unsigned char f[8192];
    DWORD p = 0;
    memcpy(f + p, "TES3", 4); p += 4;
    EssWriteU32(f + p, 0); p += 4;   // TES3.size (парсером не читается)
    EssWriteU32(f + p, 0); EssWriteU32(f + p + 4, 0); p += 8;
    memcpy(f + p, "HEDR", 4); EssWriteU32(f + p + 4, 300); p += 8; // 8-б заголовок
    memset(f + p, 0, 300); p += 300;
    for (int i = 0; i < n; ++i)
    {
        unsigned char rec[160];
        DWORD len = BuildNamedRecord(rec, tags[i], ids[i]);
        memcpy(f + p, rec, len);
        p += len;
    }
    return WriteAll(path, f, p);
}

int main(int argc, char** argv)
{
    remove("savecleaner_selftest.log");
    if (argc < 3)
    {
        printf("usage: savecleaner_selftest.exe <save.ess> <Data Files dir>\n");
        return 1;
    }

    DWORD fsz = 0;
    unsigned char* orig = LoadFile(argv[1], &fsz);
    if (!orig) { printf("FAIL: не смог прочитать %s\n", argv[1]); return 1; }
    printf("Файл: %s (%u байт)\n", argv[1], fsz);

    // 1) Исходный файл парсится.
    EssFile ef0;
    if (!EssParse(&ef0, orig, fsz)) { printf("FAIL: исходный файл не парсится\n"); return 1; }

    // --- ДИАГНОСТИКА БОЕВОГО ПРОГОНА (v1.1c): 4-й аргумент "--diag" ---
    if (argc >= 4 && strcmp(argv[3], "--diag") == 0)
    {
        printf("=== ДИАГНОСТИКА БОЕВОГО ПРОГОНА (вне игры) ===\n");
        static EsmDb dbD;
        EsmDbInit(&dbD, argv[2]);
        char errD[256] = { 0 };
        int loadedD = 0;
        EsmDbLoadFromSave(&dbD, ef0.mastNames, ef0.mastCount, errD, sizeof(errD), &loadedD, true, &ef0);
        printf("loaded=%d rematchValid=%d interestedCount=%u mastCount=%u\n",
               loadedD, dbD.rematchValid, dbD.rematch.interestedCount, ef0.mastCount);
        if (errD[0]) printf("errBuf: %s\n", errD);
        DWORD filled = 0, shown = 0;
        for (DWORD s = 0; s < ESM_REM_SLOTS; ++s)
            if (dbD.rematch.slots[s].combined != 0) ++filled;
        printf("СЛОТЫ: заполнено %u\n", filled);
        DWORD nc = 0;
        for (DWORD s = 0; s < ESM_REM_CELLS; ++s)
        {
            const EsmRemCell* c = &dbD.rematch.cells[s];
            if (c->nameHash == 0) continue;
            ++nc;
            if (nc <= 95)
                printf("  cells[%u]: hash=0x%X name='%s' interested=%u\n", s, c->nameHash,
                       dbD.rematch.strPool + c->nameOff, (unsigned int)c->interested);
        }
        printf("КЛЕТКИ В БАЗЕ: %u (cellCount=%u)\n", nc, dbD.rematch.cellCount);
        for (DWORD s = 0; s < ESM_REM_SLOTS && shown < 10; ++s)
        {
            const EsmRemSlot* sl = &dbD.rematch.slots[s];
            if (sl->combined == 0) continue;
            printf("  слот[%u]: cellIdx=%u combined=0x%X objId=%s\n", s, sl->cellIdx, sl->combined,
                   (sl->objIdOff && dbD.rematch.strPool) ? (dbD.rematch.strPool + sl->objIdOff) : "?");
            ++shown;
        }
        DWORD totalObjs = 0, foundObjs = 0, printed = 0, cellN = 0;
        for (DWORD i = 0; i < ef0.recCount; ++i)
        {
            const EssRecord* r = &ef0.recs[i];
            if (r->type != TYPE_CELL || r->delFlag) continue;
            ++cellN;
            const unsigned char* d = ef0.buf + r->dataOff;
            DWORD dataSize = r->size;
            char cellName[96] = { 0 };
            DWORD flags = 0; int gridX = 0, gridY = 0;
            DWORD pos = 0;
            while (pos + 8 <= dataSize)
            {
                if (!EssIsType(d + pos)) break;
                if (memcmp(d + pos, "FRMR", 4) == 0) break;
                DWORD sz = EssReadU32(d + pos + 4);
                if (pos + 8 + sz > dataSize) break;
                if (memcmp(d + pos, "NAME", 4) == 0 && sz < 96)
                { memcpy(cellName, d + pos + 8, sz); cellName[sz] = 0; }
                else if (memcmp(d + pos, "DATA", 4) == 0 && sz >= 12)
                { flags = EssReadU32(d + pos + 8); gridX = (int)EssReadU32(d + pos + 12); gridY = (int)EssReadU32(d + pos + 16); }
                pos += 8 + sz;
            }
            char cellId[128];
            if (flags & 1) _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "%s", cellName);
            else _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "[%d,%d]", gridX, gridY);
            unsigned int cx = EsmRemCellIdx(&dbD.rematch, cellId);
            if (cellN <= 15)
                printf("КЛЕТКА %u: '%s' flags=0x%X cellIdx=0x%X interested=%u\n", cellN, cellId, flags,
                       cx, (cx != 0xFFFFFFFFu) ? dbD.rematch.cells[cx].interested : 0u);
            DWORD cellTotal = 0, cellFound = 0;
            while (pos + 12 <= dataSize && memcmp(d + pos, "FRMR", 4) == 0)
            {
                DWORD iObj = d[pos + 8] | ((DWORD)d[pos + 9] << 8) | ((DWORD)d[pos + 10] << 16);
                DWORD iMod = d[pos + 11];
                pos += 12;
                while (pos + 8 <= dataSize && memcmp(d + pos, "FRMR", 4) != 0)
                {
                    if (!EssIsType(d + pos)) break;
                    DWORD sz = EssReadU32(d + pos + 4);
                    if (pos + 8 + sz > dataSize) break;
                    pos += 8 + sz;
                }
                if (iMod == 0) continue;
                ++totalObjs; ++cellTotal;
                const char* f = EsmRemFind(&dbD.rematch, cellId, iMod, iObj);
                if (f) { ++foundObjs; ++cellFound; }
                else if (printed < 20)
                { printf("NOT FOUND: клетка %s iMod=%u iObj=0x%X\n", cellId, iMod, iObj); ++printed; }
            }
            if (cellTotal && cellN <= 15)
                printf("  объектов iMod>0 в клетке: %u, найдено: %u\n", cellTotal, cellFound);
        }
        printf("ИТОГО клеток: %u, объектов iMod>0: %u, найдено в базе: %u\n", cellN, totalObjs, foundObjs);
        RepairRuleFlags rulesD;
        rulesD.badDeletes = false; rulesD.orphan = false;
        rulesD.debris = false; rulesD.overLists = false; rulesD.rematch = true;
        RepairPlan planD;
        bool collD = RepairCollect(&ef0, &rulesD, &planD, &dbD);
        printf("RepairCollect=%d cntRepaired=%d cntNoMaster=%d cntDoubled=%d cntDetached=%d patchCount=%u cutCount=%u\n",
               collD ? 1 : 0, planD.cntRepaired, planD.cntNoMaster, planD.cntDoubled, planD.cntDetached,
               planD.patchCount, planD.cutCount);
        EsmDbFree(&dbD);
        return 0;
    }

    DWORD origRecCount = ef0.recCount;
    DWORD origNum = ef0.numRecordsOld;
    int cellIdx = -1;
    for (DWORD i = 0; i < ef0.recCount; ++i)
        if (ef0.recs[i].type == TYPE_CELL) { cellIdx = (int)i; break; }
    CHECKF(ef0.recCount > 0, "исходный парсится: %u записей", ef0.recCount);
    CHECKF(cellIdx >= 0, "CELL найдена (индекс %d)", cellIdx);
    if (cellIdx < 0) return 1;
    DWORD cellSizeOld = ef0.recs[cellIdx].size;
    DWORD cellDataOff = ef0.recs[cellIdx].dataOff;
    DWORD cellDataEnd = cellDataOff + cellSizeOld;
    HeapFree(GetProcessHeap(), 0, ef0.recs);

    // 1.5) Мини-мастера для Debris/OverLists:
    //   mini1: LEVI "sc_live_levi", BOOK "sc_live_book", LEVC "sc_shared_levc"
    //   mini2: LEVC "sc_shared_levc" (тот же id!) -> masterCount=2.
    CreateDirectoryA("savecleaner_selftest_masters", NULL);
    {
        const char* t1[] = { "LEVI", "BOOK", "LEVC" };
        const char* i1[] = { "sc_live_levi", "sc_live_book", "sc_shared_levc" };
        const char* t2[] = { "LEVC" };
        const char* i2[] = { "sc_shared_levc" };
        CHECK(WriteMiniMaster("savecleaner_selftest_masters\\mini1.esm", t1, i1, 3), "мини-мастер mini1.esm записан");
        CHECK(WriteMiniMaster("savecleaner_selftest_masters\\mini2.esm", t2, i2, 1), "мини-мастер mini2.esm записан");
    }
    static EsmDb db; // ~7 МБ — в статике (.bss), НЕ на стеке!
    EsmDbInit(&db, "savecleaner_selftest_masters");
    bool scan1 = EsmScanMaster(&db, "mini1.esm", 1, NULL);
    bool scan2 = EsmScanMaster(&db, "mini2.esm", 2, NULL);
    db.masterLoaded = (scan1 ? 1 : 0) + (scan2 ? 1 : 0);
    CHECK(scan1 && scan2, "мини-мастера прочитаны EsmReader");
    CHECK(EsmDbHasId(&db, "sc_live_book", ESM_T_BOOK), "BOOK 'sc_live_book' есть в базе");
    CHECK(EsmDbHasId(&db, "sc_live_levi", ESM_T_LEVI), "LEVI 'sc_live_levi' есть в базе");
    CHECKF(EsmDbLevCount(&db, "sc_shared_levc") == 2, "LEVC 'sc_shared_levc' в %d мастерах (ожид. 2)",
           EsmDbLevCount(&db, "sc_shared_levc"));
    CHECK(!EsmDbHasId(&db, "sc_debris_book", ESM_T_BOOK), "BOOK 'sc_debris_book' в базе НЕТ (это грязь)");

    // 2) Негативный тест: на исходном файле план может быть НЕ пуст —
    // реальные сейвы слегка грязные (трупы: DELE-объекты iMod=0 + их CREC).
    // Это НЕ ошибка: ровно эту грязь и чистит Mash Repair All. Фиксируем базу.
    DWORD negDel = 0, negCuts = 0;
    {
        EssFile efn;
        if (!EssParse(&efn, orig, fsz)) { printf("FAIL: негатив: исходный не парсится\n"); return 1; }
        RepairRuleFlags rules0;
        rules0.badDeletes = true; rules0.orphan = true; rules0.debris = false; rules0.overLists = false;
        rules0.rematch = false;
        RepairPlan plan0;
        if (!RepairCollect(&efn, &rules0, &plan0, NULL)) { printf("FAIL: негатив: RepairCollect отказал\n"); return 1; }
        negDel = plan0.delRecordCount;
        negCuts = plan0.cutCount;
        printf("  info: негатив (реальная грязь в сейве): %u записей / %u вырезов\n",
               negDel, negCuts);
        HeapFree(GetProcessHeap(), 0, efn.recs);
    }

    // 3) Мутируем копию в памяти: bad delete + live + lvcr в конец данных CELL;
    // orphan + live + lvcr CREC + 4 named-записи (debris/live book, shared/live lev) в конец файла.
    unsigned char bad[128], crec[128], live[128], liveCrec[128], lvcr[128], lvcrCrec[128];
    unsigned char debrisBook[160], liveBook[160], sharedLevc[160], liveLevi[160];
    DWORD badLen = BuildBadDelete(bad);
    DWORD crecLen = BuildOrphanCrec(crec);
    DWORD liveLen = BuildLiveObject(live);
    DWORD liveCrecLen = BuildLiveCrec(liveCrec);
    DWORD lvcrLen = BuildLvcrObject(lvcr);
    DWORD lvcrCrecLen = BuildLvcrCrec(lvcrCrec);
    DWORD debrisBookLen = BuildNamedRecord(debrisBook, "BOOK", "sc_debris_book");
    DWORD liveBookLen = BuildNamedRecord(liveBook, "BOOK", "sc_live_book");
    DWORD sharedLevcLen = BuildNamedRecord(sharedLevc, "LEVC", "sc_shared_levc");
    DWORD liveLeviLen = BuildNamedRecord(liveLevi, "LEVI", "sc_live_levi");
    DWORD cellAdd = badLen + liveLen + lvcrLen;
    CHECKF(badLen == 53 && crecLen == 53, "размеры вставок %u/%u (ожид. 53/53)", badLen, crecLen);

    unsigned char* m = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, fsz + 1024);
    if (!m) { printf("FAIL: нет памяти\n"); return 1; }
    memcpy(m, orig, fsz);
    DWORD msz = fsz;
    m = InsertBytes(m, &msz, cellDataEnd, bad, badLen);            // bad delete
    if (!m) { printf("FAIL: нет памяти (2)\n"); return 1; }
    m = InsertBytes(m, &msz, cellDataEnd + badLen, live, liveLen); // живая пара
    if (!m) { printf("FAIL: нет памяти (3)\n"); return 1; }
    m = InsertBytes(m, &msz, cellDataEnd + badLen + liveLen, lvcr, lvcrLen); // LVCR-спавнер
    if (!m) { printf("FAIL: нет памяти (4)\n"); return 1; }
    EssWriteU32(m + cellDataOff - 16 + 4, cellSizeOld + cellAdd);  // CELL.size += все три
    m = InsertBytes(m, &msz, msz, crec, crecLen);                  // orphan CREC
    if (!m) { printf("FAIL: нет памяти (5)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, liveCrec, liveCrecLen);          // live CREC
    if (!m) { printf("FAIL: нет памяти (6)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, lvcrCrec, lvcrCrecLen);          // lvcr CREC
    if (!m) { printf("FAIL: нет памяти (7)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, debrisBook, debrisBookLen);      // debris BOOK (грязь)
    if (!m) { printf("FAIL: нет памяти (8)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, liveBook, liveBookLen);          // live BOOK (в mini1)
    if (!m) { printf("FAIL: нет памяти (9)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, sharedLevc, sharedLevcLen);      // LEVC в 2 мастерах (грязь)
    if (!m) { printf("FAIL: нет памяти (10)\n"); return 1; }
    m = InsertBytes(m, &msz, msz, liveLevi, liveLeviLen);          // live LEVI (в mini1)
    if (!m) { printf("FAIL: нет памяти (11)\n"); return 1; }

    // TES3.size не трогаем: это размер ЗАГОЛОВОЧНОЙ части (recStart-16),
    // шапка при мутации и пересборке не меняется.
    EssFile efm;
    if (!EssParse(&efm, m, msz)) { printf("FAIL: мутированный не парсится\n"); return 1; }
    EssWriteU32(m + efm.numRecordsOff, efm.numRecordsOld + 7);     // numRecords (+3 CREC +4 named)
    HeapFree(GetProcessHeap(), 0, efm.recs);
    if (!EssParse(&efm, m, msz)) { printf("FAIL: мутированный не парсится (2)\n"); return 1; }
    CHECKF(efm.recCount == origRecCount + 7, "после мутации записей %u (ожид. %u)",
           efm.recCount, origRecCount + 7);
    WriteAll("savecleaner_selftest.mut.ess", m, msz);

    // 4) Правила находят грязь: реальная (негатив) + РОВНО наш bad delete и
    // orphan CREC. Живые пары [live] и [lvcr] НЕ должны добавить ни удаления,
    // ни выреза.
    RepairRuleFlags rules;
    rules.badDeletes = true; rules.orphan = true; rules.debris = false; rules.overLists = false;
    rules.rematch = false;
    RepairPlan plan;
    if (!RepairCollect(&efm, &rules, &plan, NULL)) { printf("FAIL: RepairCollect отказал\n"); return 1; }
    CHECKF(plan.cutCount == negCuts + 1, "вырезов %u == негатив %u + 1 (только наш bad delete)",
           plan.cutCount, negCuts);
    CHECKF(plan.delRecordCount == negDel + 1, "удалений %u == негатив %u + 1 (только наш orphan CREC)",
           plan.delRecordCount, negDel);
    bool foundCut = false;
    for (DWORD c = 0; c < plan.cutCount; ++c)
    {
        const RepairCut* cu = &plan.cuts[c];
        if (cu->recIdx == (DWORD)cellIdx &&
            cu->r.end == cellSizeOld + badLen &&
            cu->r.start == cellSizeOld)
            foundCut = true;
    }
    CHECK(foundCut, "наш bad-delete вырез найден в плане (ровно по границам вставки)");

    // 4.5) Полный набор правил с базой мастеров: РЕАЛЬНЫЕ мастера сейва (Data Files)
    // + мини-мастера теста. Ожидание: + debris BOOK + LEVC из 2 мастеров (мини);
    // реальные записи сейва защищены реальной базой; живые sc_live_* защищены мини.
    static EsmDb dbAll; // ~7 МБ — в статике, НЕ на стеке
    EsmDbInit(&dbAll, argv[2]);
    char errBuf[200] = { 0 };
    int loadedReal = 0;
    if (!EsmDbLoadFromSave(&dbAll, efm.mastNames, efm.mastCount, errBuf, sizeof(errBuf), &loadedReal, false, NULL))
    { printf("FAIL: загрузка реальных мастеров: %s\n", errBuf[0] ? errBuf : "ошибка"); return 1; }
    CHECKF(loadedReal >= 1, "реальные мастера прочитаны: %d", loadedReal);
    bool mini1ok = EsmScanMaster(&dbAll, "savecleaner_selftest_masters\\mini1.esm", loadedReal + 1, NULL);
    bool mini2ok = EsmScanMaster(&dbAll, "savecleaner_selftest_masters\\mini2.esm", loadedReal + 2, NULL);
    CHECK(mini1ok && mini2ok, "мини-мастера добавлены в полную базу");
    dbAll.masterLoaded = loadedReal + (mini1ok ? 1 : 0) + (mini2ok ? 1 : 0);
    RepairRuleFlags rulesAll;
    rulesAll.badDeletes = true; rulesAll.orphan = true; rulesAll.debris = true; rulesAll.overLists = true;
    rulesAll.rematch = false;
    RepairPlan planAll;
    if (!RepairCollect(&efm, &rulesAll, &planAll, &dbAll)) { printf("FAIL: RepairCollect (с базой) отказал\n"); return 1; }
    CHECKF(planAll.cutCount == plan.cutCount, "вырезов (все правила) %u == %u (debris/overlists режут только записи)",
           planAll.cutCount, plan.cutCount);
    CHECKF(planAll.delRecordCount >= plan.delRecordCount + 2,
           "удалений (все правила) %u >= %u + 2 (debris BOOK + shared LEVC + возможная реальная грязь)",
           planAll.delRecordCount, plan.delRecordCount);
    CHECKF(planAll.removedByRule[2] >= 1, "по правилу Debris удалено %d (ожид. >= 1)", planAll.removedByRule[2]);
    CHECKF(planAll.removedByRule[3] >= 1, "по правилу OverLists удалено %d (ожид. >= 1)", planAll.removedByRule[3]);
    CHECKF(planAll.removedByRule[0] == plan.removedByRule[0], "bad deletes не пострадали: %d == %d",
           planAll.removedByRule[0], plan.removedByRule[0]);
    CHECKF(planAll.removedByRule[1] == plan.removedByRule[1], "orphan не пострадали: %d == %d",
           planAll.removedByRule[1], plan.removedByRule[1]);
    plan = planAll; // пересборка по полному плану
    EsmDbFree(&dbAll);

    // 5) Пересборка.
    DWORD outCap = msz;
    unsigned char* out = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, outCap);
    if (!out) { printf("FAIL: нет памяти (12)\n"); return 1; }
    DWORD outSize = 0;
    if (!RepairRebuildFile(&efm, &plan, m, msz, out, outCap, &outSize))
    { printf("FAIL: RepairRebuildFile не удалась\n"); return 1; }
    CHECKF(outSize == msz - plan.totalBytes, "размер пересборки %u == расчёт %u",
           outSize, msz - plan.totalBytes);

    // 6) Очищенный файл парсится начисто, грязи нет, счётчики сходятся,
    //    ЖИВЫЕ ПАРЫ ЦЕЛЫ (главный регресс бага 22.11!).
    EssFile efo;
    if (!EssParse(&efo, out, outSize)) { printf("FAIL: очищенный не парсится\n"); return 1; }
    CHECKF(efo.recCount == efm.recCount - plan.delRecordCount,
           "записей после чистки %u (ожид. %u)", efo.recCount, efm.recCount - plan.delRecordCount);
    long long k = (long long)efm.numRecordsOld - (long long)efm.recCount;
    long long expNum = (long long)efm.recCount - (long long)plan.delRecordCount + k;
    CHECKF((long long)efo.numRecordsOld == expNum, "numRecords пересчитан %u == %u",
           efo.numRecordsOld, (DWORD)expNum);
    CHECKF(EssReadU32(out + 4) == efm.tes3SizeOld, "TES3.size не тронут %u == %u",
           EssReadU32(out + 4), efm.tes3SizeOld);
    CHECK(!MemFind(out, outSize, "sc_selftest_dead_ref"), "bad-delete объект вырезан");
    CHECK(!MemFind(out, outSize, "sc_orphan_basket"), "orphan CREC удалён");
    CHECK(!MemFind(out, outSize, "sc_debris_book"), "debris BOOK удалён");
    CHECK(!MemFind(out, outSize, "sc_shared_levc"), "LEVC из 2 мастеров удалён (overLists)");
    CHECK(MemFind(out, outSize, "sc_live_creat0000000B"), "ЖИВАЯ ПАРА не тронута (реф 0B на месте)");
    CHECK(MemFind(out, outSize, "sc_live_creat0000000C"), "LVCR-спавнер не тронут (доп. NAME 0C на месте)");
    CHECK(MemFind(out, outSize, "sc_spawner_list"), "LVCR-спавнер не тронут (id списка на месте)");
    CHECK(MemFind(out, outSize, "sc_live_creat"), "CREC живых существ на месте (оба INDX 11 и 12)");
    CHECK(MemFind(out, outSize, "sc_live_book"), "BOOK из mini1 не тронут (debris не путает с грязью)");
    CHECK(MemFind(out, outSize, "sc_live_levi"), "LEVI из mini1 не тронут (overLists не путает с грязью)");
    for (DWORD i = 0; i < efo.recCount; ++i)
        if (efo.recs[i].type == TYPE_CELL)
        {
            CHECKF(efo.recs[i].size == cellSizeOld + liveLen + lvcrLen,
                   "CELL.size после чистки %u == исходный %u + живые пары %u",
                   efo.recs[i].size, cellSizeOld, liveLen + lvcrLen);
            break;
        }
    WriteAll("savecleaner_selftest.clean.ess", out, outSize);

    // 7) Уборка.
    HeapFree(GetProcessHeap(), 0, efo.recs);
    HeapFree(GetProcessHeap(), 0, out);
    HeapFree(GetProcessHeap(), 0, efm.recs);
    HeapFree(GetProcessHeap(), 0, m);
    HeapFree(GetProcessHeap(), 0, orig);
    EsmDbFree(&db);
    DeleteFileA("savecleaner_selftest_masters\\mini1.esm");
    DeleteFileA("savecleaner_selftest_masters\\mini2.esm");
    RemoveDirectoryA("savecleaner_selftest_masters");

    // ========================================================================
    // 8) v1.1 Rematch: мини-мастера sc_rt_mini1/2 + sc_rt_bad в Data Files
    //    (на время теста, удаляются в конце), синтетический сейв с битыми
    //    iMod — ожидания по rematch-design.md §10.
    // ========================================================================
    {
        printf("\n--- Rematch v1.1 ---\n");
        const char* df = argv[2];
        char m1path[600], m2path[600], bpath[600];

        // --- 8.1 Мини-мастера rematch в Data Files ---
        // mini1.esm: ПЕРВОЙ идёт НЕПОСЕЩЁННАЯ клетка "sc_unvisited_cell" (v1.1d
        // регресс-тест: фильтр interested должен пропустить её БЕЗ сдвига потока,
        // иначе скан "sc_rematch_cell" ниже сломается и проверки упадут).
        // Затем interior "sc_rematch_cell": FRMR(0,0x22)="sc_rem_beta",
        // FRMR(0,0x33)="sc_live_creat", FRMR(0,0x70)="sc_x".
        // (sc_x добавлен к дизайну §10: без него sc_x и sc_y дают оба NO MASTER,
        //  т.е. cntNoMaster=2; с ним sc_x — good, sc_y — DOUBLED прохода 1.)
        unsigned char m1cell[1024], m1obj[512];
        unsigned char m1uvcell[512], m1uvobj[64];
        DWORD m1uvobjLen = 0;
        m1uvobjLen += BuildCellObject(m1uvobj + m1uvobjLen, 0x99, 0, "sc_unvisited_obj", NULL, 0);
        DWORD m1uvcellLen = BuildCellRecord(m1uvcell, "sc_unvisited_cell", 1, 0, 0, m1uvobj, m1uvobjLen);
        DWORD m1objLen = 0;
        m1objLen += BuildCellObject(m1obj + m1objLen, 0x22, 0, "sc_rem_beta", NULL, 0);
        m1objLen += BuildCellObject(m1obj + m1objLen, 0x33, 0, "sc_live_creat", NULL, 0);
        m1objLen += BuildCellObject(m1obj + m1objLen, 0x70, 0, "sc_x", NULL, 0);
        DWORD m1cellLen = BuildCellRecord(m1cell, "sc_rematch_cell", 1, 0, 0, m1obj, m1objLen);
        unsigned char mini1f[4096];
        DWORD m1p = 0;
        memcpy(mini1f + m1p, "TES3", 4); m1p += 4;
        EssWriteU32(mini1f + m1p, 0); m1p += 4;
        EssWriteU32(mini1f + m1p, 0); EssWriteU32(mini1f + m1p + 4, 0); m1p += 8;
        memcpy(mini1f + m1p, "HEDR", 4); EssWriteU32(mini1f + m1p + 4, 300); m1p += 8; // 8-б заголовок
        memset(mini1f + m1p, 0, 300); m1p += 300;
        memcpy(mini1f + m1p, m1uvcell, m1uvcellLen); m1p += m1uvcellLen;
        memcpy(mini1f + m1p, m1cell, m1cellLen); m1p += m1cellLen;
        _snprintf_s(m1path, sizeof(m1path), _TRUNCATE, "%s\\sc_rt_mini1.esm", df);
        CHECK(WriteAll(m1path, mini1f, m1p), "sc_rt_mini1.esm записан в Data Files");

        // mini2.esm: MAST "sc_rt_mini1.esm" + DATA (8-б заголовки) + та же клетка:
        // FRMR(1,0x11)="sc_rem_alpha" (override), FRMR(0,0x11)="sc_rem_alpha",
        // FRMR(0,0x44)="sc_rem_gamma", FRMR(0,0x60)="sc_rem_dup", FRMR(0,0x13)="sc_rem_mvrf".
        unsigned char m2cell[2048], m2obj[1024];
        DWORD m2objLen = 0;
        m2objLen += BuildCellObject(m2obj + m2objLen, 0x11, 1, "sc_rem_alpha", NULL, 0);
        m2objLen += BuildCellObject(m2obj + m2objLen, 0x11, 0, "sc_rem_alpha", NULL, 0);
        m2objLen += BuildCellObject(m2obj + m2objLen, 0x44, 0, "sc_rem_gamma", NULL, 0);
        m2objLen += BuildCellObject(m2obj + m2objLen, 0x60, 0, "sc_rem_dup", NULL, 0);
        m2objLen += BuildCellObject(m2obj + m2objLen, 0x13, 0, "sc_rem_mvrf", NULL, 0);
        DWORD m2cellLen = BuildCellRecord(m2cell, "sc_rematch_cell", 1, 0, 0, m2obj, m2objLen);
        unsigned char mini2f[3072];
        DWORD m2p = 0;
        memcpy(mini2f + m2p, "TES3", 4); m2p += 4;
        EssWriteU32(mini2f + m2p, 0); m2p += 4;
        EssWriteU32(mini2f + m2p, 0); EssWriteU32(mini2f + m2p + 4, 0); m2p += 8;
        memcpy(mini2f + m2p, "HEDR", 4); EssWriteU32(mini2f + m2p + 4, 300); m2p += 8;
        memset(mini2f + m2p, 0, 300); m2p += 300;
        m2p += BuildMastEntry(mini2f + m2p, "sc_rt_mini1.esm");       // MAST 8-б
        memcpy(mini2f + m2p, "DATA", 4); EssWriteU32(mini2f + m2p + 4, 8); m2p += 8;
        memset(mini2f + m2p, 0, 8); m2p += 8;                          // DATA 8-б
        memcpy(mini2f + m2p, m2cell, m2cellLen); m2p += m2cellLen;
        _snprintf_s(m2path, sizeof(m2path), _TRUNCATE, "%s\\sc_rt_mini2.esm", df);
        CHECK(WriteAll(m2path, mini2f, m2p), "sc_rt_mini2.esm записан в Data Files");

        // --- 8.2 Синтетический сейв: MAST mini1+mini2; SCPT?2; CELL с объектами
        // в порядке §10. Ожидания: repaired=3, noMaster=1, doubled=2, detached=1,
        // патчей=5 (FRMR?3 + MVRF?1 + RNAM?1), вырезов=3.
        unsigned char sschd[52]; memset(sschd, 0, sizeof(sschd));
        unsigned char rnam1[4] = { 0x11, 0x00, 0x00, 0x01 }; // (1,0x11) -> rematch в (2,0x11)
        unsigned char rnamFF[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
        unsigned char scpt1[160], scpt2[160];
        DWORD scpt1Len = BuildScptRecord(scpt1, "sc_rem_script", sschd, rnam1);
        DWORD scpt2Len = BuildScptRecord(scpt2, "sc_detached", sschd, rnamFF);

        unsigned char cellObjs[2048];
        DWORD cellObjsLen = 0;
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x11, 1, "sc_rem_alpha", NULL, 0);   // №1 REMATCHED
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x44, 2, "sc_rem_gamma", NULL, 0);   // №2 good
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x77, 1, "sc_rem_nowhere", NULL, 0); // №3 NO MASTER
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x11, 2, "sc_rem_alpha", NULL, 0);   // №4 good
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x60, 1, "sc_rem_dup", NULL, 0);     // №5.1 REMATCHED
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x60, 1, "sc_rem_dup", NULL, 0);     // №5.2 DOUBLED
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x70, 1, "sc_x", NULL, 0);           // №6.1 good (в mini1)
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x70, 1, "sc_y", NULL, 0);           // №6.2 DOUBLED
        unsigned char mvrfSub[16];
        DWORD mvrfSubLen = BuildMvrf(mvrfSub, 0x13, 1);
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x13, 1, "sc_rem_mvrf", mvrfSub, mvrfSubLen); // №7 REMATCHED+MVRF
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x90, 0, "sc_local_obj", NULL, 0);   // №8 локальный
        cellObjsLen += BuildCellObject(cellObjs + cellObjsLen, 0x33, 1, "sc_live_creat0000000B", NULL, 0); // №9 good (суффикс)

        unsigned char remCell[4096];
        DWORD remCellLen = BuildCellRecord(remCell, "sc_rematch_cell", 1, 0, 0, cellObjs, cellObjsLen);
        unsigned char remRecs[6144];
        DWORD remRecsLen = 0;
        memcpy(remRecs + remRecsLen, scpt1, scpt1Len); remRecsLen += scpt1Len;
        memcpy(remRecs + remRecsLen, scpt2, scpt2Len); remRecsLen += scpt2Len;
        memcpy(remRecs + remRecsLen, remCell, remCellLen); remRecsLen += remCellLen;

        const char* remMasts[2] = { "sc_rt_mini1.esm", "sc_rt_mini2.esm" };
        DWORD synSize = 0;
        unsigned char* syn = BuildSave(remMasts, 2, remRecs, remRecsLen, 3, &synSize);
        CHECK(syn != NULL, "синтетический сейв собран");
        if (syn)
        {
            EssFile efSyn;
            if (!EssParse(&efSyn, syn, synSize)) { printf("FAIL: синтетический сейв не парсится\n"); return 1; }
            CHECKF(efSyn.recCount == 3, "синтетический сейв: %u записей (ожид. 3)", efSyn.recCount);
            CHECKF(efSyn.mastCount == 2, "синтетический сейв: %u мастера (ожид. 2)", efSyn.mastCount);

            // --- 8.3 База dbRem: мини-мастера из Data Files (buildRematch=1) ---
            static EsmDb dbRem; // ~7 МБ + rematch-пулы ~12.8 МБ — в статике
            EsmDbInit(&dbRem, df);
            char errRem[256] = { 0 };
            int loadedRem = 0;
            if (!EsmDbLoadFromSave(&dbRem, efSyn.mastNames, efSyn.mastCount, errRem, sizeof(errRem), &loadedRem, true, &efSyn))
            { printf("FAIL: rematch: загрузка мастеров: %s\n", errRem[0] ? errRem : "ошибка"); return 1; }
            CHECKF(loadedRem == 2, "rematch: прочитано мастеров %d (ожид. 2)", loadedRem);
            CHECK(dbRem.rematchValid == 1, "rematch: база rematch валидна");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x11) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x11), "sc_rem_alpha") == 0,
                  "база: (2,0x11) = 'sc_rem_alpha'");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x11) == NULL,
                  "база: (1,0x11) удалён override'ом mini2");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x22) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x22), "sc_rem_beta") == 0,
                  "база: (1,0x22) = 'sc_rem_beta'");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x33) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x33), "sc_live_creat") == 0,
                  "база: (1,0x33) = 'sc_live_creat'");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x70) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 1, 0x70), "sc_x") == 0,
                  "база: (1,0x70) = 'sc_x' (good-ветка sc_x)");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x60) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x60), "sc_rem_dup") == 0,
                  "база: (2,0x60) = 'sc_rem_dup'");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x13) != NULL &&
                  strcmp(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 2, 0x13), "sc_rem_mvrf") == 0,
                  "база: (2,0x13) = 'sc_rem_mvrf'");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_rematch_cell", 9, 0x11) == NULL,
                  "база: (9,0x11) нет (мастера 9 не существует)");
            CHECK(EsmRemFind(&dbRem.rematch, "sc_unvisited_cell", 1, 0x99) == NULL,
                  "база: непосещённая клетка mini1 пропущена фильтром interested (v1.1d регресс)");

            // --- 8.4 План Rematch=1 ---
            RepairRuleFlags rulesRem;
            rulesRem.badDeletes = false; rulesRem.orphan = false;
            rulesRem.debris = false; rulesRem.overLists = false; rulesRem.rematch = true;
            RepairPlan planRem;
            if (!RepairCollect(&efSyn, &rulesRem, &planRem, &dbRem))
            { printf("FAIL: rematch: RepairCollect(Rematch=1) отказал\n"); return 1; }
            CHECKF(planRem.cntRepaired == 3, "rematch: cntRepaired=%d (ожид. 3)", planRem.cntRepaired);
            CHECKF(planRem.cntNoMaster == 1, "rematch: cntNoMaster=%d (ожид. 1)", planRem.cntNoMaster);
            CHECKF(planRem.cntDoubled == 2, "rematch: cntDoubled=%d (ожид. 2)", planRem.cntDoubled);
            CHECKF(planRem.cntDetached == 1, "rematch: cntDetached=%d (ожид. 1)", planRem.cntDetached);
            CHECKF(planRem.patchCount == 5, "rematch: патчей %d (ожид. 5: FRMR?3+MVRF?1+RNAM?1)", planRem.patchCount);
            CHECKF(planRem.cutCount == 3, "rematch: вырезов %d (ожид. 3: №3,№5.2,sc_y)", planRem.cutCount);
            CHECKF(planRem.removedByRule[4] == 3, "rematch: removedByRule[4]=%d (ожид. 3)", planRem.removedByRule[4]);
            DWORD remCellIdx = 0xFFFFFFFF;
            for (DWORD i = 0; i < efSyn.recCount; ++i)
                if (efSyn.recs[i].type == TYPE_CELL) { remCellIdx = i; break; }
            CHECK(remCellIdx != 0xFFFFFFFF, "rematch: CELL найдена в синтетическом сейве");
            bool allPatchOk = true;
            int pCell = 0, pScpt = 0;
            for (int pi = 0; pi < planRem.patchCount; ++pi)
            {
                const RepairPatch* pp = &planRem.patches[pi];
                if (pp->oldByte != 1 || pp->newByte != 2) allPatchOk = false;
                DWORD absOff = efSyn.recs[pp->recIdx].dataOff - 16 + pp->offInRec;
                if (absOff >= synSize || syn[absOff] != pp->oldByte) allPatchOk = false;
                if (pp->recIdx == remCellIdx) pCell++; else pScpt++;
            }
            CHECK(allPatchOk, "rematch: все патчи 1->2 и сходятся с исходником");
            CHECKF(pCell == 4, "rematch: патчей в CELL %d (ожид. 4: FRMR?3+MVRF?1)", pCell);
            CHECKF(pScpt == 1, "rematch: патчей RNAM %d (ожид. 1)", pScpt);

            // --- 8.5 Rematch=0: план без rematch-правок ---
            RepairRuleFlags rulesOff;
            rulesOff.badDeletes = false; rulesOff.orphan = false;
            rulesOff.debris = false; rulesOff.overLists = false; rulesOff.rematch = false;
            RepairPlan planOff;
            if (!RepairCollect(&efSyn, &rulesOff, &planOff, &dbRem))
            { printf("FAIL: rematch: RepairCollect(Rematch=0) отказал\n"); return 1; }
            CHECKF(planOff.cutCount == 0 && planOff.delRecordCount == 0 && planOff.patchCount == 0,
                   "rematch: Rematch=0 -> план пуст (%u/%u/%u)",
                   planOff.cutCount, planOff.delRecordCount, planOff.patchCount);

            // --- 8.6 Пересборка и проверка результата ---
            DWORD outCap2 = synSize;
            unsigned char* out2 = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, outCap2);
            if (!out2) { printf("FAIL: rematch: нет памяти\n"); return 1; }
            DWORD outSize2 = 0;
            if (!RepairRebuildFile(&efSyn, &planRem, syn, synSize, out2, outCap2, &outSize2))
            { printf("FAIL: rematch: RepairRebuildFile не удалась\n"); return 1; }
            CHECKF(outSize2 == synSize - planRem.totalBytes, "rematch: размер пересборки %u == расчёт %u",
                   outSize2, synSize - planRem.totalBytes);
            EssFile efOut2;
            if (!EssParse(&efOut2, out2, outSize2)) { printf("FAIL: rematch: очищенный не парсится\n"); return 1; }
            CHECKF(efOut2.recCount == 3, "rematch: записей после чистки %u (ожид. 3)", efOut2.recCount);
            CHECKF(efOut2.numRecordsOld == 3, "rematch: numRecords %u (ожид. 3)", efOut2.numRecordsOld);
            CHECKF(EssReadU32(out2 + 4) == efSyn.tes3SizeOld, "rematch: TES3.size не тронут");

            // RNAM-проверки: sc_rem_script -> (2,0x11); sc_detached -> FF?4.
            bool scriptOk = false, detachedOk = false;
            for (DWORD i = 0; i < efOut2.recCount; ++i)
            {
                if (efOut2.recs[i].type != TYPE_SCPT) continue;
                const unsigned char* d = out2 + efOut2.recs[i].dataOff;
                DWORD rsz = 0;
                DWORD roff = EssFindSub(d, efOut2.recs[i].size, "RNAM", &rsz);
                if (roff == 0xFFFFFFFF || rsz < 4) continue;
                const unsigned char* rn = d + roff;
                if (rn[0] == 0xFF && rn[1] == 0xFF && rn[2] == 0xFF && rn[3] == 0xFF) detachedOk = true;
                else if (rn[0] == 0x11 && rn[1] == 0x00 && rn[2] == 0x00 && rn[3] == 0x02) scriptOk = true;
            }
            CHECK(scriptOk, "rematch: RNAM 'sc_rem_script' обновлён 1->2 (11 00 00 02)");
            CHECK(detachedOk, "rematch: RNAM 'sc_detached' = FF FF FF FF (не тронут)");

            // Обход клетки вывода: iMod'ы патчнуты, вырезанные исчезли, живые целы.
            bool cellChecked = false;
            for (DWORD i = 0; i < efOut2.recCount && !cellChecked; ++i)
            {
                if (efOut2.recs[i].type != TYPE_CELL) continue;
                const unsigned char* data = out2 + efOut2.recs[i].dataOff;
                DWORD dataSize = efOut2.recs[i].size;
                char cname[96] = { 0 };
                DWORD csz = 0;
                DWORD noff = EssFindSub(data, dataSize, "NAME", &csz);
                if (noff != 0xFFFFFFFF && csz > 0 && csz < 96)
                { memcpy(cname, data + noff, csz); cname[csz] = 0; }
                if (strcmp(cname, "sc_rematch_cell") != 0) continue;
                int nAlpha2 = 0, nDup2 = 0, nMvrf2 = 0, nX1 = 0, nLocal = 0, nCreat = 0, nGamma2 = 0;
                bool hasY = false, hasNowhere = false;
                DWORD pos = 0;
                while (pos + 8 <= dataSize && memcmp(data + pos, "FRMR", 4) != 0)
                {
                    if (!EssIsType(data + pos)) break;
                    DWORD sz = EssReadU32(data + pos + 4);
                    if (pos + 8 + sz > dataSize) break;
                    pos += 8 + sz;
                }
                while (pos + 12 <= dataSize && memcmp(data + pos, "FRMR", 4) == 0)
                {
                    DWORD iObj = data[pos + 8] | ((DWORD)data[pos + 9] << 8) | ((DWORD)data[pos + 10] << 16);
                    DWORD iMod = data[pos + 11];
                    pos += 12;
                    char objId[96] = { 0 };
                    bool firstSub = true;
                    bool mvrfFirst = false;
                    BYTE mvrfMod = 0xFF;
                    while (pos + 8 <= dataSize && memcmp(data + pos, "FRMR", 4) != 0)
                    {
                        if (!EssIsType(data + pos)) break;
                        DWORD sz = EssReadU32(data + pos + 4);
                        if (pos + 8 + sz > dataSize) break;
                        if (memcmp(data + pos, "NAME", 4) == 0)
                        {
                            if (firstSub && !objId[0] && sz < 96)
                            { memcpy(objId, data + pos + 8, sz); objId[sz] = 0; }
                        }
                        else if (!firstSub && memcmp(data + pos, "MVRF", 4) == 0 && sz >= 4)
                        {
                            mvrfFirst = true;
                            mvrfMod = data[pos + 8 + 3];
                        }
                        firstSub = false;
                        pos += 8 + sz;
                    }
                    if (iObj == 0x11 && iMod == 2 && strcmp(objId, "sc_rem_alpha") == 0) nAlpha2++;
                    if (iObj == 0x60 && iMod == 2 && strcmp(objId, "sc_rem_dup") == 0) nDup2++;
                    if (iObj == 0x13 && iMod == 2 && strcmp(objId, "sc_rem_mvrf") == 0 && mvrfFirst && mvrfMod == 2) nMvrf2++;
                    if (iObj == 0x70 && iMod == 1 && strcmp(objId, "sc_x") == 0) nX1++;
                    if (iObj == 0x70 && strcmp(objId, "sc_y") == 0) hasY = true;
                    if (iObj == 0x77 && strcmp(objId, "sc_rem_nowhere") == 0) hasNowhere = true;
                    if (iObj == 0x90 && iMod == 0 && strcmp(objId, "sc_local_obj") == 0) nLocal++;
                    if (iObj == 0x33 && iMod == 1 && strcmp(objId, "sc_live_creat0000000B") == 0) nCreat++;
                    if (iObj == 0x44 && iMod == 2 && strcmp(objId, "sc_rem_gamma") == 0) nGamma2++;
                }
                CHECKF(nAlpha2 == 2, "rematch: (2,0x11) 'sc_rem_alpha' объектов %d (ожид. 2: №1 rematch + №4 good)", nAlpha2);
                CHECKF(nDup2 == 1, "rematch: (2,0x60) 'sc_rem_dup' объектов %d (ожид. 1)", nDup2);
                CHECKF(nMvrf2 == 1, "rematch: (2,0x13) 'sc_rem_mvrf' с MVRF iMod=2 объектов %d (ожид. 1)", nMvrf2);
                CHECKF(nX1 == 1, "rematch: (1,0x70) 'sc_x' жив, объектов %d (ожид. 1)", nX1);
                CHECK(!hasY, "rematch: 'sc_y' вырезан (DOUBLED)");
                CHECK(!hasNowhere, "rematch: 'sc_rem_nowhere' вырезан (NO MASTER)");
                CHECKF(nLocal == 1, "rematch: локальный (0,0x90) жив, объектов %d (ожид. 1)", nLocal);
                CHECKF(nCreat == 1, "rematch: (1,0x33) 'sc_live_creat0000000B' жив, объектов %d (ожид. 1)", nCreat);
                CHECKF(nGamma2 == 1, "rematch: (2,0x44) 'sc_rem_gamma' жив, объектов %d (ожид. 1)", nGamma2);
                cellChecked = true;
            }
            CHECK(cellChecked, "rematch: клетка 'sc_rematch_cell' найдена в выводе");
            WriteAll("savecleaner_selftest.rematch.clean.ess", out2, outSize2);
            HeapFree(GetProcessHeap(), 0, efOut2.recs);
            HeapFree(GetProcessHeap(), 0, out2);

            // --- 8.7 Негатив: sc_rt_bad.esm с MAST "no_such.esm" ---
            unsigned char badCell[256];
            DWORD badCellLen = BuildCellRecord(badCell, "sc_bad_cell", 1, 0, 0, NULL, 0);
            unsigned char badf[1024];
            DWORD bp = 0;
            memcpy(badf + bp, "TES3", 4); bp += 4;
            EssWriteU32(badf + bp, 0); bp += 4;
            EssWriteU32(badf + bp, 0); EssWriteU32(badf + bp + 4, 0); bp += 8;
            memcpy(badf + bp, "HEDR", 4); EssWriteU32(badf + bp + 4, 300); bp += 8;
            memset(badf + bp, 0, 300); bp += 300;
            bp += BuildMastEntry(badf + bp, "no_such.esm");
            memcpy(badf + bp, "DATA", 4); EssWriteU32(badf + bp + 4, 8); bp += 8;
            memset(badf + bp, 0, 8); bp += 8;
            memcpy(badf + bp, badCell, badCellLen); bp += badCellLen;
            _snprintf_s(bpath, sizeof(bpath), _TRUNCATE, "%s\\sc_rt_bad.esm", df);
            CHECK(WriteAll(bpath, badf, bp), "sc_rt_bad.esm записан в Data Files");

            // (a) standalone EsmRemScanMaster -> 0 + "misordered"
            static EsmRemDb badDb;
            EsmRemInit(&badDb, efSyn.mastNames, efSyn.mastCount);
            char errBad[256] = { 0 };
            int badOk = EsmRemScanMaster(&badDb, bpath, 1, errBad, sizeof(errBad));
            CHECKF(badOk == 0, "негатив: EsmRemScanMaster(sc_rt_bad.esm) = %d (ожид. 0)", badOk);
            CHECK(strstr(errBad, "misordered") != NULL, "негатив: текст ошибки содержит 'misordered'");
            CHECK(badDb.valid == 0, "негатив: valid=0 после misordered");
            EsmRemFree(&badDb);

            // (b) конвейер: сейв с MAST=[sc_rt_bad.esm] -> rematchValid=0 ->
            //     RepairCollect(Rematch=1) == false.
            const char* badMasts[1] = { "sc_rt_bad.esm" };
            unsigned char badRec[160];
            DWORD badRecLen = BuildNamedRecord(badRec, "GLOB", "sc_dummy_glob");
            DWORD synBadSize = 0;
            unsigned char* synBad = BuildSave(badMasts, 1, badRec, badRecLen, 1, &synBadSize);
            CHECK(synBad != NULL, "негатив: синтетический сейв (bad master) собран");
            if (synBad)
            {
                EssFile efBad;
                if (!EssParse(&efBad, synBad, synBadSize)) { printf("FAIL: негатив: сейв не парсится\n"); return 1; }
                static EsmDb dbBad;
                EsmDbInit(&dbBad, df);
                char errBad2[256] = { 0 };
                int loadedBad = 0;
                EsmDbLoadFromSave(&dbBad, efBad.mastNames, efBad.mastCount, errBad2, sizeof(errBad2), &loadedBad, true, NULL);
                CHECKF(dbBad.rematchValid == 0, "негатив: rematchValid=%d (ожид. 0)", dbBad.rematchValid);
                CHECK(strstr(errBad2, "misordered") != NULL, "негатив: errBuf содержит 'misordered'");
                RepairRuleFlags rulesBad;
                rulesBad.badDeletes = false; rulesBad.orphan = false;
                rulesBad.debris = false; rulesBad.overLists = false; rulesBad.rematch = true;
                RepairPlan planBad;
                bool badCollect = RepairCollect(&efBad, &rulesBad, &planBad, &dbBad);
                CHECKF(!badCollect, "негатив: RepairCollect(Rematch=1) = %d (ожид. false)", badCollect ? 1 : 0);
                EsmDbFree(&dbBad);
                HeapFree(GetProcessHeap(), 0, efBad.recs);
                HeapFree(GetProcessHeap(), 0, synBad);
            }

            EsmDbFree(&dbRem);
            HeapFree(GetProcessHeap(), 0, efSyn.recs);
            HeapFree(GetProcessHeap(), 0, syn);
        }

        // Уборка rematch-мастеров из Data Files (безусловно).
        DeleteFileA(m1path);
        DeleteFileA(m2path);
        DeleteFileA(bpath);
    }

    if (g_failed == 0)
    {
        printf("PASS: %d проверок, 0 ошибок.\n", g_checked);
        DeleteFileA("savecleaner_selftest.mut.ess");
        DeleteFileA("savecleaner_selftest.clean.ess");
        return 0;
    }
    printf("FAIL: %d из %d проверок провалены (savecleaner_selftest.mut.ess / .clean.ess оставлены для разбора).\n",
           g_failed, g_checked);
    return 1;
}
