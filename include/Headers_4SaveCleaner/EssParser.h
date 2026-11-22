#pragma once
// EssParser: структурный парсер .ess (формат из docs/savecleaner/wrye-mash-repair-notes.md).
//
// —хема файла: TES3(4+4+8) -> HEDR(8+300) -> [MAST(cstring)+DATA(8)]* -> GMDT(8+124)
// -> SCRD(8+20) -> SCRS(8+65536) -> записи type(4)+size(4)+delFlag(4)+recFlag(4)+data
// до конца файла. ’востовых таблиц нет.

#include <windows.h>

typedef struct EssRecord {
    DWORD type;    // 4 байта типа записи
    DWORD size;    // размер данных (без 16-байтного заголовка)
    DWORD dataOff; // смещение данных записи в буфере
    DWORD delFlag; // флаг удалени€ (Mash не читает Ч сохран€ем как есть)
    DWORD recFlag; // 0x2000 Blocked, 0x400 Persistant
} EssRecord;

typedef struct EssFile {
    unsigned char* buf;  // буфер файла (владелец Ч вызывающий)
    DWORD fsz;           // размер буфера
    DWORD recStart;      // смещение первой data-записи
    DWORD recCount;      // число data-записей
    EssRecord* recs;     // массив записей (HeapAlloc внутри EssParse)
    DWORD tes3SizeOld;   // старое значение TES3.size (смещение 4)
    DWORD numRecordsOld; // старое значение счЄтчика записей (обычно смещение 320)
    DWORD numRecordsOff; // смещение счЄтчика записей
    const char* mastNames[64]; // имена мастеров из MAST (указатели в buf)
    int mastCount;             // число MAST-записей
} EssFile;

// LE u32 / float из буфера.
DWORD EssReadU32(const unsigned char* p);
float EssReadF32(const unsigned char* p);
void EssWriteU32(unsigned char* p, DWORD v);

// “ип записи валиден? (A-Z, 0-9, _)
int EssIsType(const unsigned char* t);

// ѕарсит .ess. true = полна€ сходимость (pos == fsz, хот€ бы одна запись).
// recs аллоцируетс€ HeapAlloc(GetProcessHeap()) Ч освобождать HeapFree.
bool EssParse(EssFile* ef, unsigned char* buf, DWORD fsz);

// »щет подзапись tag внутри данных записи (заголовки подзаписей: type(4)+size(4)).
// ¬озвращает смещение данных подзаписи (относительно data) или 0xFFFFFFFF.
DWORD EssFindSub(const unsigned char* data, DWORD dataSize, const char tag[4], DWORD* outSize);

// —трока из подзаписи (об€зана содержать \0) в буфер out.
bool EssGetSubStr(const unsigned char* data, DWORD dataSize, const char tag[4], char* out, size_t outSize);

// ќбновл€ет TES3.size (смещение 4) и numRecords в очищенном файле.
// delRecordIdx/delRecordCount Ч data-записи, удалЄнные целиком (индексы в ef->recs).
// true = заголовок обновлЄн (или мен€ть не нужно); false = расхождение, файл не трогать.
bool EssFixupHeader(const EssFile* ef, unsigned char* out, DWORD outSize, const DWORD* delRecordIdx, DWORD delRecordCount);
