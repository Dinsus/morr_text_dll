#pragma once

// EsmRematch — база ссылок (cellId, iMod, iObj) -> objId по ВСЕМ мастерам сейва
// для правила Rematch (SaveCleaner v1.1). Дизайн: docs/savecleaner/rematch-design.md §4.
//
// База:
//   slots   — 2^20 слотов, открытая адресация (линейное пробирование),
//             ключ = cellIdx ^ (combined * 0x1000193), tombstone = 0xFFFFFFFF;
//   cells   — 2^16 слотов {nameHash, nameOff}, открытая адресация по
//             FNV-1a(cellId); nameHash==0 = пустой слот (FNV-1a никогда не даёт 0);
//   strPool — интернированный пул строк (рост x2, оффсеты стабильны);
//             мини-хэш-таблица строк — статическая (модуль синхронен:
//             сканы только в основном потоке, гонок нет).
//
// КЛЮЧЕВАЯ СЕМАНТИКА: iMod В БАЗЕ = masterIndex мастера (1-based позиция в
// списке MAST СЕЙВА), НЕ байт из FRMR файла. Байт iMMod из FRMR ФАЙЛА нужен
// только для override: (masterMap[iMMod], iObj) удаляется (tombstone), затем
// вставляется (masterIndex, iObj). masterMap[k] = позиция k-го MAST файла
// в MAST сейва + 1.
//
// saveMast — массив указателей на имена мастеров СЕЙВА. Строки живут только
// на время EsmDbLoadFromSave (указывают в буфер текущего сейва), поэтому
// разыменовывать saveMast можно ТОЛЬКО внутри EsmDbLoadFromSave /
// EsmRemScanMaster; после завершения скана — никогда.

#include <windows.h>
#include "Headers_4SaveCleaner/EssParser.h"

#define ESM_REM_SLOTS      (1u << 20)
#define ESM_REM_CELLS      (1u << 16)
#define ESM_REM_STRCAP0    (256u * 1024u)
#define ESM_REM_MAX_MASTS  64

typedef struct EsmRemSlot
{
    unsigned int cellIdx;
    unsigned int combined;   /* (iMod<<24)|iObj; 0xFFFFFFFF = tombstone */
    unsigned int objIdOff;
} EsmRemSlot;

typedef struct EsmRemCell
{
    unsigned int nameHash;   /* FNV-1a(cellId); 0 = пустой слот */
    unsigned int nameOff;
    unsigned char interested; /* v1.1b: клетка присутствует в сейве (разметка ДО скана) */
} EsmRemCell;

typedef struct EsmRemDb
{
    EsmRemSlot* slots;
    EsmRemCell* cells;
    unsigned int cellCount;
    unsigned int interestedCount; /* v1.1b: 0 = разметки не было — индексировать ВСЕ клетки */
    char* strPool;
    unsigned int strUsed;
    unsigned int strCap;
    const char* saveMast[ESM_REM_MAX_MASTS];
    int saveMastCount;
    int valid;
    int masterMap[ESM_REM_MAX_MASTS];
} EsmRemDb;

// Инициализация (идемпотентна: старые блоки освобождаются). HeapAlloc-fail >
// valid=0 + текст в EsmRemErrorText().
void EsmRemInit(EsmRemDb* rd, const char* const* saveMast, int saveMastCount);
void EsmRemFree(EsmRemDb* rd);

// Полный скан ОДНОГО файла-мастера (требует ПОЛНЫЙ путь). 0 = ошибка
// (rd->valid=0, текст в errBuf + EsmRemErrorText()).
int EsmRemScanMaster(EsmRemDb* rd, const char* fileName, int masterIndex,
                     char* errBuf, int errSize);

// Поиск objId по (cellId, iMod, iObj). NULL = нет в базе / база не валидна.
const char* EsmRemFind(const EsmRemDb* rd, const char* cellId, unsigned int iMod,
                       unsigned int iObj);

// Индекс клетки в cells[] (0xFFFFFFFF = нет). Для полного скана slots по клетке.
unsigned int EsmRemCellIdx(const EsmRemDb* rd, const char* cellId);

// --- v1.1b: разметка клеток сейва (фильтр против переполнения базы на MFR) ---
// Отметить клетку как присутствующую в сейве. Вызывать ДО скана мастеров.
void EsmRemSetInterested(EsmRemDb* rd, const char* cellId);
// Разметить ВСЕ клетки сейва (CELL-записи ef). 0 = ошибка (rd->valid=0, текст
// в EsmRemErrorText()). После успешной разметки сканы индексируют ТОЛЬКО
// отмеченные клетки; interestedCount==0 означает «разметки не было» —
// индексируется ВСЁ (fallback для standalone-скана в селфтесте).
int EsmRemMarkSaveCells(EsmRemDb* rd, const EssFile* ef);

// --- Хуки общего прохода (вызываются из EsmReader::EsmScanMaster при rd!=NULL) ---
void EsmRemFileBegin(EsmRemDb* rd, int masterIndex);   // перед циклом записей файла
int  EsmRemFileMast(EsmRemDb* rd, const char* name);   // MAST-имя файла (0 = ошибка)
int  EsmRemFileCell(EsmRemDb* rd, HANDLE h, DWORD size, const char* fileName,
                    int masterIndex);                  // потоковый разбор CELL (0 = ошибка)
int  EsmRemFileEnd(EsmRemDb* rd, const char* fileName); // после записей файла (0 = ошибка)

const char* EsmRemErrorText(void);  // последняя ошибка (статический буфер)
void EsmRemSetErr(EsmRemDb* rd, const char* fmt, ...); // текст + rd->valid=0
