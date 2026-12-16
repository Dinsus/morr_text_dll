// src/4SaveCleaner/EsmRematch.cpp
// База ссылок (cellId, iMod, iObj) -> objId для правила Rematch (v1.1).
// Дизайн: docs/savecleaner/rematch-design.md §4.
//
// Память: slots 2^20 x 12 б + cells 2^16 x 8 б + strPool 256 КБ (~13 МБ),
// HeapAlloc в EsmRemInit; ошибки выделения > valid=0 (отказ без падения).
// Мини-хэш-таблицы строк и служебные буферы статические: модуль синхронный
// (сканы идут в основном потоке игры под g_scBusy, гонок нет).

#include "stdafx.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "EsmReader.h"   // EsmHashId (FNV-1a), ESM_FILE_PATH_LEN
#include "Headers_4SaveCleaner/EsmRematch.h"
#include "Headers_2HelperFunctions/AngelLogger.h"

// Мини-хэш интернирования строк: 2^16 слотов {hash, off}, линейное пробирование.
static unsigned int s_strHashKey[1u << 16];
static unsigned int s_strHashOff[1u << 16];

// MAST-имена ТЕКУЩЕГО файла + masterMap (строится лениво).
static char s_fileMast[ESM_REM_MAX_MASTS][ESM_FILE_PATH_LEN];
static int s_fileMastCount = 0;
static int s_masterMapBuilt = 0;
static int s_overrides = 0;

static char s_errBuf[512];

static unsigned int RemU32(const unsigned char* p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

const char* EsmRemErrorText(void)
{
    return s_errBuf;
}

void EsmRemSetErr(EsmRemDb* rd, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(s_errBuf, sizeof(s_errBuf), _TRUNCATE, fmt, ap);
    va_end(ap);
    if (rd) rd->valid = 0;
}

// ================= Интернирование строк =================

static unsigned int EsmRemIntern(EsmRemDb* rd, const char* s)
{
    unsigned int hash = EsmHashId(s);
    if (hash == 0) hash = 1; // 0 занят как «пустой слот»
    unsigned int mask = (1u << 16) - 1;
    unsigned int idx = hash & mask;
    for (;;)
    {
        unsigned int k = s_strHashKey[idx];
        if (k == 0) break;
        if (k == hash && lstrcmpA(rd->strPool + s_strHashOff[idx], s) == 0)
            return s_strHashOff[idx];
        idx = (idx + 1) & mask;
    }
    size_t len = strlen(s) + 1;
    if (rd->strUsed + len > rd->strCap)
    {
        unsigned int newCap = rd->strCap * 2;
        if (newCap < rd->strCap)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: переполнение строкового пула.", "EsmRemScanMaster: string pool overflow."));
            return 0;
        }
        char* np = (char*)HeapReAlloc(GetProcessHeap(), 0, rd->strPool, newCap);
        if (!np)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: нет памяти на рост строкового пула.", "EsmRemScanMaster: out of memory growing the string pool."));
            return 0;
        }
        rd->strPool = np;
        rd->strCap = newCap;
    }
    unsigned int off = rd->strUsed;
    memcpy(rd->strPool + off, s, len);
    rd->strUsed += (unsigned int)len;
    s_strHashKey[idx] = hash;
    s_strHashOff[idx] = off;
    return off;
}

// ================= Клетки (cells) =================

static unsigned int EsmRemCellFindIdx(const EsmRemDb* rd, const char* cellId)
{
    unsigned int hash = EsmHashId(cellId);
    if (hash == 0) hash = 1;
    unsigned int mask = ESM_REM_CELLS - 1;
    unsigned int idx = hash & mask;
    for (;;)
    {
        if (rd->cells[idx].nameHash == 0) return 0xFFFFFFFFu;
        if (rd->cells[idx].nameHash == hash &&
            lstrcmpA(rd->strPool + rd->cells[idx].nameOff, cellId) == 0)
            return idx;
        idx = (idx + 1) & mask;
    }
}

static unsigned int EsmRemCellGetIdx(EsmRemDb* rd, const char* cellId)
{
    unsigned int idx = EsmRemCellFindIdx(rd, cellId);
    if (idx != 0xFFFFFFFFu) return idx;
    if (rd->cellCount >= ESM_REM_CELLS)
    {
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: слишком много клеток (>%u).", "EsmRemScanMaster: too many cells (>%u)."), ESM_REM_CELLS);
        return 0xFFFFFFFFu;
    }
    unsigned int off = EsmRemIntern(rd, cellId);
    if (!rd->valid) return 0xFFFFFFFFu;
    unsigned int hash = EsmHashId(cellId);
    if (hash == 0) hash = 1;
    unsigned int mask = ESM_REM_CELLS - 1;
    idx = hash & mask;
    for (;;)
    {
        if (rd->cells[idx].nameHash == 0)
        {
            rd->cells[idx].nameHash = hash;
            rd->cells[idx].nameOff = off;
            rd->cells[idx].interested = 0;
            ++rd->cellCount;
            return idx;
        }
        idx = (idx + 1) & mask;
    }
}

// ================= v1.1b: разметка клеток сейва =================

void EsmRemSetInterested(EsmRemDb* rd, const char* cellId)
{
    if (!rd || !rd->valid || !cellId || !cellId[0]) return;
    unsigned int idx = EsmRemCellGetIdx(rd, cellId);
    if (idx == 0xFFFFFFFFu) return;
    if (!rd->cells[idx].interested)
    {
        rd->cells[idx].interested = 1;
        ++rd->interestedCount;
    }
}

// Разметить ВСЕ клетки сейва (CELL-записи ef) ДО скана мастеров.
// CELL: NAME -> cellName; DATA(flags,gridX,gridY); interior: cellId=NAME,
// exterior: "[%d,%d]". После успешной разметки EsmRemFileCell индексирует
// только отмеченные клетки (см. фильтр ниже).
int EsmRemMarkSaveCells(EsmRemDb* rd, const EssFile* ef)
{
    if (!rd || !ef || !ef->buf || !ef->recs)
    {
        if (rd) EsmRemSetErr(rd, TEXT_RUEN("EsmRemMarkSaveCells: нет данных сейва для разметки клеток.", "EsmRemMarkSaveCells: no save data to mark cells."));
        return 0;
    }
    for (DWORD i = 0; i < ef->recCount; ++i)
    {
        const EssRecord* r = &ef->recs[i];
        if (r->delFlag) continue;             // удалённая запись не в сейве
        if (r->type != 0x4C4C4543u) continue; // CELL
        const unsigned char* d = ef->buf + r->dataOff;
        DWORD left = r->size;
        char cellName[96] = { 0 };
        int haveName = 0, haveData = 0;
        unsigned int flags = 0;
        int gridX = 0, gridY = 0;
        while (left >= 8)
        {
            DWORD sz = RemU32(d + 4);
            // G.10.15: 8 байт заголовка подзаписи уже прочитаны — проверяем
            // sz против оставшихся left-8, иначе 8+sz переполняет DWORD.
            if (sz > left - 8) break;
            if (d[0] == 'F' && d[1] == 'R' && d[2] == 'M' && d[3] == 'R') break; // v1.1c: клеточные подзаписи — только до первого объекта (иначе NAME/DATA объектов портят cellId разметки)
            if (d[0] == 'N' && d[1] == 'A' && d[2] == 'M' && d[3] == 'E')
            {
                DWORD n = (sz < 95) ? sz : 95;
                memcpy(cellName, d + 8, n);
                cellName[n] = 0;
                haveName = 1;
            }
            else if (d[0] == 'D' && d[1] == 'A' && d[2] == 'T' && d[3] == 'A' && sz >= 12)
            {
                flags = RemU32(d + 8);
                gridX = (int)RemU32(d + 12);
                gridY = (int)RemU32(d + 16);
                haveData = 1;
            }
            d += 8 + sz;
            left -= 8 + sz;
        }
        char cellId[160];
        if (flags & 1)
        {
            if (!haveName || !cellName[0])
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemMarkSaveCells: interior CELL без NAME в сейве.", "EsmRemMarkSaveCells: interior CELL without NAME in the save."));
                return 0;
            }
            _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "%s", cellName);
        }
        else
        {
            if (!haveData)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemMarkSaveCells: exterior CELL без DATA в сейве.", "EsmRemMarkSaveCells: exterior CELL without DATA in the save."));
                return 0;
            }
            _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "[%d,%d]", gridX, gridY);
        }
        EsmRemSetInterested(rd, cellId);
        if (!rd->valid) return 0;
    }
    if (rd->interestedCount == 0)
    {
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemMarkSaveCells: в сейве нет ни одной CELL.", "EsmRemMarkSaveCells: the save contains no CELL records."));
        return 0;
    }
    return 1;
}

// ================= Слоты ссылок =================

static int EsmRemSlotPut(EsmRemDb* rd, unsigned int cellIdx, unsigned int combined,
                         unsigned int objIdOff)
{
    unsigned int mask = ESM_REM_SLOTS - 1;
    unsigned int idx = (cellIdx ^ (combined * 0x1000193u)) & mask;
    for (unsigned int probes = 0; ; ++probes)
    {
        if (probes >= ESM_REM_SLOTS)
        {
            // v1.1b: таблица заполнена на 100% — отказ вместо вечного цикла
            // (именно это вешало игру на MFR при полной базе всех клеток).
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: переполнение базы ссылок rematch (>%u слотов).", "EsmRemScanMaster: rematch reference database overflow (>%u slots)."),
                         ESM_REM_SLOTS);
            return 0;
        }
        unsigned int c = rd->slots[idx].combined;
        if ((c == 0 && rd->slots[idx].objIdOff == 0) || c == 0xFFFFFFFFu)
        {
            rd->slots[idx].cellIdx = cellIdx;
            rd->slots[idx].combined = combined;
            rd->slots[idx].objIdOff = objIdOff;
            return 1;
        }
        if (c == combined && rd->slots[idx].cellIdx == cellIdx)
        {
            rd->slots[idx].objIdOff = objIdOff; // повторная вставка — последняя запись выигрывает
            return 1;
        }
        idx = (idx + 1) & mask;
    }
}

static void EsmRemSlotDel(EsmRemDb* rd, unsigned int cellIdx, unsigned int combined)
{
    unsigned int mask = ESM_REM_SLOTS - 1;
    unsigned int idx = (cellIdx ^ (combined * 0x1000193u)) & mask;
    for (unsigned int probes = 0; probes < ESM_REM_SLOTS; ++probes)
    {
        unsigned int c = rd->slots[idx].combined;
        if (c == 0 && rd->slots[idx].objIdOff == 0) return; // не найден — НЕ ошибка (§4.3 п.3)
        if (c == combined && rd->slots[idx].cellIdx == cellIdx)
        {
            rd->slots[idx].combined = 0xFFFFFFFFu; // tombstone
            return;
        }
        idx = (idx + 1) & mask;
    }
}

static const char* EsmRemSlotFind(const EsmRemDb* rd, unsigned int cellIdx, unsigned int combined)
{
    unsigned int mask = ESM_REM_SLOTS - 1;
    unsigned int idx = (cellIdx ^ (combined * 0x1000193u)) & mask;
    for (unsigned int probes = 0; probes < ESM_REM_SLOTS; ++probes)
    {
        unsigned int c = rd->slots[idx].combined;
        if (c == 0 && rd->slots[idx].objIdOff == 0) return NULL;
        if (c == combined && rd->slots[idx].cellIdx == cellIdx)
            return rd->strPool + rd->slots[idx].objIdOff;
        idx = (idx + 1) & mask;
    }
    return NULL;
}

// ================= masterMap =================

static int EsmRemBuildMasterMap(EsmRemDb* rd, const char* fileName)
{
    if (s_masterMapBuilt) return 1;
    s_masterMapBuilt = 1;
    for (int k = 0; k < s_fileMastCount; ++k)
    {
        int found = 0;
        for (int j = 0; j < rd->saveMastCount; ++j)
        {
            if (rd->saveMast[j] && lstrcmpA(s_fileMast[k], rd->saveMast[j]) == 0)
            {
                rd->masterMap[k] = j + 1;
                found = 1;
                break;
            }
        }
        if (!found)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: мастер '%s' из '%s' отсутствует в списке MAST сейва (неверный порядок, misordered).", "EsmRemScanMaster: master '%s' of '%s' not in save MAST list (misordered)."),
                         s_fileMast[k], fileName);
            return 0;
        }
    }
    return 1;
}

// ================= Инициализация / освобождение =================

void EsmRemFree(EsmRemDb* rd)
{
    if (!rd) return;
    if (rd->slots) { HeapFree(GetProcessHeap(), 0, rd->slots); rd->slots = NULL; }
    if (rd->cells) { HeapFree(GetProcessHeap(), 0, rd->cells); rd->cells = NULL; }
    if (rd->strPool) { HeapFree(GetProcessHeap(), 0, rd->strPool); rd->strPool = NULL; }
    memset(rd, 0, sizeof(*rd));
}

void EsmRemInit(EsmRemDb* rd, const char* const* saveMast, int saveMastCount)
{
    EsmRemFree(rd); // идемпотентность
    memset(s_strHashKey, 0, sizeof(s_strHashKey));
    s_fileMastCount = 0;
    s_masterMapBuilt = 0;
    s_overrides = 0;
    s_errBuf[0] = 0;

    rd->slots = (EsmRemSlot*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                       ESM_REM_SLOTS * sizeof(EsmRemSlot));
    rd->cells = (EsmRemCell*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                       ESM_REM_CELLS * sizeof(EsmRemCell));
    rd->strPool = (char*)HeapAlloc(GetProcessHeap(), 0, ESM_REM_STRCAP0);
    rd->strCap = ESM_REM_STRCAP0;
    rd->strUsed = 0;
    rd->cellCount = 0;

    for (int i = 0; i < saveMastCount && i < ESM_REM_MAX_MASTS; ++i)
        rd->saveMast[i] = saveMast[i];
    rd->saveMastCount = (saveMastCount < ESM_REM_MAX_MASTS) ? saveMastCount : ESM_REM_MAX_MASTS;
    rd->valid = 1;

    if (!rd->slots || !rd->cells || !rd->strPool)
    {
        EsmRemFree(rd);
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemInit: не хватает памяти под базу Rematch (слоты/клетки/пул).", "EsmRemInit: not enough memory for the Rematch database (slots/cells/pool)."));
        return;
    }
}

// ================= Поиск =================

const char* EsmRemFind(const EsmRemDb* rd, const char* cellId, unsigned int iMod,
                       unsigned int iObj)
{
    if (!rd || !rd->valid || !cellId) return NULL;
    unsigned int cellIdx = EsmRemCellFindIdx(rd, cellId);
    if (cellIdx == 0xFFFFFFFFu) return NULL;
    return EsmRemSlotFind(rd, cellIdx, (iMod << 24) | (iObj & 0xFFFFFFu));
}

unsigned int EsmRemCellIdx(const EsmRemDb* rd, const char* cellId)
{
    if (!rd || !rd->valid || !cellId) return 0xFFFFFFFFu;
    return EsmRemCellFindIdx(rd, cellId);
}

// ================= Хуки общего прохода =================

void EsmRemFileBegin(EsmRemDb* rd, int masterIndex)
{
    (void)rd;
    (void)masterIndex;
    s_fileMastCount = 0;
    s_masterMapBuilt = 0;
    s_overrides = 0; // G.10.71: статистика overrides — по файлу, не кумулятивно
}

int EsmRemFileMast(EsmRemDb* rd, const char* name)
{
    if (!rd->valid) return 1; // v1.1b: база невалидна — не набиваем имена
    if (s_fileMastCount >= ESM_REM_MAX_MASTS)
    {
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: слишком много MAST (>%d) в файле.", "EsmRemScanMaster: too many MAST records (>%d) in the file."), ESM_REM_MAX_MASTS);
        return 0;
    }
    lstrcpynA(s_fileMast[s_fileMastCount], name, ESM_FILE_PATH_LEN);
    ++s_fileMastCount;
    return 1;
}

int EsmRemFileEnd(EsmRemDb* rd, const char* fileName)
{
    if (!rd->valid) return 1; // v1.1b: не затираем текст разметки/скана
    if (!EsmRemBuildMasterMap(rd, fileName)) return 0;
    if (s_overrides > 0)
        ANGEL_LOG("SAVECLEANER: rematch: overrides=%d (master '%s').", s_overrides, fileName);
    return 1;
}

// Потоковая обработка CELL: читаем подзаписи из h (ровно size байт).
// Первая NAME до FRMR — имя клетки; DATA — flags/gridX/gridY; объекты:
// FRMR (4 б: 3 б iObj LE + 1 б iMMod) > следующая NAME — objId > вставка.
int EsmRemFileCell(EsmRemDb* rd, HANDLE h, DWORD size, const char* fileName,
                   int masterIndex)
{
    if (!rd->valid)
    {
        // v1.1b: база уже невалидна (например, разметка клеток не удалась) —
        // пропускаем поток, ничего не индексируем.
        if (size > 0) SetFilePointer(h, size, NULL, FILE_CURRENT);
        return 1;
    }
    if (!EsmRemBuildMasterMap(rd, fileName)) return 0;

    unsigned char sub8[8];
    char nameBuf[128];
    char cellName[96] = { 0 };
    char objId[96] = { 0 };
    char cellId[160] = { 0 };
    int haveName = 0, haveData = 0, pendingObj = 0;
    unsigned int flags = 0;
    int gridX = 0, gridY = 0;
    unsigned int iObj = 0, iMMod = 0;
    unsigned int cellIdx = 0xFFFFFFFFu;

    DWORD left = size;
    while (left >= 8)
    {
        DWORD got = 0;
        if (!ReadFile(h, sub8, 8, &got, NULL) || got != 8)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (заголовок подзаписи).", "EsmRemScanMaster: CELL corrupt in '%s' (subrecord header)."), fileName);
            return 0;
        }
        left -= 8;
        DWORD sz = RemU32(sub8 + 4);
        if (sz > left)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (подзапись за границей данных).", "EsmRemScanMaster: CELL corrupt in '%s' (subrecord beyond data bounds)."), fileName);
            return 0;
        }
        if (sub8[0] == 'N' && sub8[1] == 'A' && sub8[2] == 'M' && sub8[3] == 'E')
        {
            DWORD n = (sz < 127) ? sz : 127;
            if (!ReadFile(h, nameBuf, n, &got, NULL) || got != n)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (NAME).", "EsmRemScanMaster: CELL corrupt in '%s' (NAME)."), fileName);
                return 0;
            }
            nameBuf[n] = 0;
            if (sz > n) SetFilePointer(h, sz - n, NULL, FILE_CURRENT);
            // v1.1d: клеточный NAME приходит только ДО первого FRMR (pendingObj==0).
            // Прежняя проверка !haveName съедала ПЕРВЫЙ ОБЪЕКТНЫЙ NAME у exterior-клеток
            // без собственного имени — первый объект клетки не индексировался.
            if (!pendingObj)
            {
                lstrcpynA(cellName, nameBuf, 96);
                haveName = 1;
            }
            else if (pendingObj)
            {
                lstrcpynA(objId, nameBuf, 96);
                pendingObj = 0;

                // Ленивое построение cellId при ПЕРВОМ объекте клетки.
                if (cellIdx == 0xFFFFFFFFu)
                {
                    if (flags & 1)
                    {
                        if (!haveName || !cellName[0])
                        {
                            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: interior CELL без NAME в '%s'.", "EsmRemScanMaster: interior CELL without NAME in '%s'."), fileName);
                            return 0;
                        }
                        _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "%s", cellName);
                    }
                    else
                    {
                        if (!haveData)
                        {
                            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: exterior CELL без DATA в '%s'.", "EsmRemScanMaster: exterior CELL without DATA in '%s'."), fileName);
                            return 0;
                        }
                        _snprintf_s(cellId, sizeof(cellId), _TRUNCATE, "[%d,%d]", gridX, gridY);
                    }
                    cellIdx = EsmRemCellGetIdx(rd, cellId);
                    if (!rd->valid) return 0;
                    if (rd->interestedCount > 0 && !rd->cells[cellIdx].interested)
                    {
                        // v1.1d: текущая NAME-подзапись уже прочитана, но её размер ещё
                        // не вычтен из left — без этого пропуск сдвигает поток на
                        // 8+sz байт и ломает весь дальнейший скан мастера.
                        left -= sz;
                        if (left > 0) SetFilePointer(h, left, NULL, FILE_CURRENT);
                        return 1;
                    }
                }

                unsigned int off = EsmRemIntern(rd, objId);
                if (!rd->valid) return 0;
                unsigned int combined = ((unsigned int)masterIndex << 24) | (iObj & 0xFFFFFFu);
                if (iMMod == 0)
                {
                    if (!EsmRemSlotPut(rd, cellIdx, combined, off)) return 0;
                }
                else
                {
                    if ((int)iMMod > s_fileMastCount)
                    {
                        EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: НЕТ ТАКОГО МАСТЕРА (iMod %u > %d мастеров в '%s').", "EsmRemScanMaster: NO SUCH MASTER (iMod %u > %d masters of '%s')."),
                                     iMMod, s_fileMastCount, fileName);
                        return 0;
                    }
                    unsigned int alt = ((unsigned int)rd->masterMap[iMMod - 1] << 24) | (iObj & 0xFFFFFFu);
                    EsmRemSlotDel(rd, cellIdx, alt); // «oldIdKey не найден» — НЕ ошибка
                    if (!EsmRemSlotPut(rd, cellIdx, combined, off)) return 0;
                    ++s_overrides;
                }
            }
        }
        else if (sub8[0] == 'D' && sub8[1] == 'A' && sub8[2] == 'T' && sub8[3] == 'A')
        {
            unsigned char d12[12];
            DWORD n = (sz < 12) ? sz : 12;
            if (!ReadFile(h, d12, n, &got, NULL) || got != n)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (DATA).", "EsmRemScanMaster: CELL corrupt in '%s' (DATA)."), fileName);
                return 0;
            }
            if (sz > n) SetFilePointer(h, sz - n, NULL, FILE_CURRENT);
            if (sz >= 12 && !pendingObj) // v1.1c: DATA клетки только до первого объекта (DATA(24) объекта не портит flags/grid)
            {
                flags = RemU32(d12);
                gridX = (int)RemU32(d12 + 4);
                gridY = (int)RemU32(d12 + 8);
                haveData = 1;
            }
        }
        else if (sub8[0] == 'F' && sub8[1] == 'R' && sub8[2] == 'M' && sub8[3] == 'R')
        {
            if (sz != 4)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: FRMR size %u != 4 в '%s'.", "EsmRemScanMaster: FRMR size %u != 4 in '%s'."), sz, fileName);
                return 0;
            }
            unsigned char fr4[4];
            if (!ReadFile(h, fr4, 4, &got, NULL) || got != 4)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (FRMR).", "EsmRemScanMaster: CELL corrupt in '%s' (FRMR)."), fileName);
                return 0;
            }
            iObj = (unsigned int)fr4[0] | ((unsigned int)fr4[1] << 8) | ((unsigned int)fr4[2] << 16);
            iMMod = (unsigned int)fr4[3];
            pendingObj = 1;
        }
        else
        {
            SetFilePointer(h, sz, NULL, FILE_CURRENT);
        }
        left -= sz;
    }
    if (left != 0 || pendingObj)
    {
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: CELL повреждён в '%s' (%s).", "EsmRemScanMaster: CELL corrupt in '%s' (%s)."), fileName,
                     pendingObj ? TEXT_RUEN("FRMR без NAME", "FRMR without NAME") : TEXT_RUEN("данные не сошлись", "data mismatch"));
        return 0;
    }
    return 1;
}

// ================= Полный скан одного мастера (standalone) =================

int EsmRemScanMaster(EsmRemDb* rd, const char* fileName, int masterIndex,
                     char* errBuf, int errSize)
{
    if (errBuf && errSize > 0) errBuf[0] = 0;
    if (!rd || !rd->valid)
    {
        if (errBuf && errSize > 0)
            _snprintf_s(errBuf, errSize, _TRUNCATE, TEXT_RUEN("EsmRemScanMaster: база не готова.", "EsmRemScanMaster: database not ready."));
        return 0;
    }

    EsmRemFileBegin(rd, masterIndex);

    HANDLE h = CreateFileA(fileName, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: не могу открыть '%s'.", "EsmRemScanMaster: cannot open '%s'."), fileName);
        goto fail;
    }

    {
        unsigned char head[16];
        DWORD got = 0;
        if (!ReadFile(h, head, 16, &got, NULL) || got != 16 || RemU32(head) != 0x33534554u)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: '%s' не TES3-файл.", "EsmRemScanMaster: '%s' is not a TES3 file."), fileName);
            CloseHandle(h);
            goto fail;
        }
        unsigned char hed[8];
        if (!ReadFile(h, hed, 8, &got, NULL) || got != 8)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: '%s' повреждён (HEDR).", "EsmRemScanMaster: '%s' is corrupt (HEDR)."), fileName);
            CloseHandle(h);
            goto fail;
        }
        DWORD hedSize = RemU32(hed + 4);
        if (hedSize > 1024)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: HEDR слишком большой в '%s'.", "EsmRemScanMaster: HEDR too large in '%s'."), fileName);
            CloseHandle(h);
            goto fail;
        }
        SetFilePointer(h, hedSize, NULL, FILE_CURRENT);
    }

    for (;;)
    {
        unsigned char rec8[8];
        DWORD got = 0;
        BOOL r = ReadFile(h, rec8, 8, &got, NULL);
        if (!r || got != 8)
        {
            if (!r && got == 0) break; // EOF
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: '%s' повреждён (запись оборвана).", "EsmRemScanMaster: '%s' is corrupt (truncated record)."), fileName);
            CloseHandle(h);
            goto fail;
        }
        DWORD tag = RemU32(rec8);
        DWORD size = RemU32(rec8 + 4);
        if (tag == 0x5453414Du) // MAST: имя файла
        {
            char name[ESM_FILE_PATH_LEN];
            DWORD n = (size < ESM_FILE_PATH_LEN - 1) ? size : ESM_FILE_PATH_LEN - 1;
            if (!ReadFile(h, name, n, &got, NULL) || got != n)
            {
                EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: '%s' повреждён (MAST).", "EsmRemScanMaster: '%s' is corrupt (MAST)."), fileName);
                CloseHandle(h);
                goto fail;
            }
            name[n] = 0;
            if (size > n) SetFilePointer(h, size - n, NULL, FILE_CURRENT);
            if (!EsmRemFileMast(rd, name))
            {
                CloseHandle(h);
                goto fail;
            }
            continue;
        }
        if (tag == 0x41544144u) // DATA: 8 б
        {
            SetFilePointer(h, size, NULL, FILE_CURRENT);
            continue;
        }
        unsigned char extra[8];
        if (!ReadFile(h, extra, 8, &got, NULL) || got != 8)
        {
            EsmRemSetErr(rd, TEXT_RUEN("EsmRemScanMaster: '%s' повреждён (заголовок записи).", "EsmRemScanMaster: '%s' is corrupt (record header)."), fileName);
            CloseHandle(h);
            goto fail;
        }
        if (tag == 0x4C4C4543u) // CELL
        {
            if (!EsmRemFileCell(rd, h, size, fileName, masterIndex))
            {
                CloseHandle(h);
                goto fail;
            }
        }
        else
        {
            SetFilePointer(h, size, NULL, FILE_CURRENT);
        }
    }

    CloseHandle(h);
    if (!EsmRemFileEnd(rd, fileName)) goto fail;
    return 1;

fail:
    if (errBuf && errSize > 0)
        _snprintf_s(errBuf, errSize, _TRUNCATE, "%s", s_errBuf);
    return 0;
}
