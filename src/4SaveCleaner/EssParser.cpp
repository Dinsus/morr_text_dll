// src/4SaveCleaner/EssParser.cpp
// Структурный парсер .ess. Формат выверен по исходникам Wrye Mash
// (docs/savecleaner/wrye-mash-repair-notes.md) и IDA-карте сериализатора
// (docs/savecleaner/ida-ess-serializer.md).
//
// ПРИНЦИП: никакой эвристики. Не сошлись байты — возвращаем false,
// и вызывающий НЕ трогает файл.

#include "stdafx.h"
#include <windows.h>
#include <string.h>
#include "Headers_4SaveCleaner/EssParser.h"

DWORD EssReadU32(const unsigned char* p)
{
    return (DWORD)p[0] | ((DWORD)p[1] << 8) | ((DWORD)p[2] << 16) | ((DWORD)p[3] << 24);
}

float EssReadF32(const unsigned char* p)
{
    DWORD v = EssReadU32(p);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

void EssWriteU32(unsigned char* p, DWORD v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

int EssIsType(const unsigned char* t)
{
    for (int k = 0; k < 4; ++k)
    {
        unsigned char c = t[k];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return 0;
    }
    return 1;
}

// Пропускает подзапись/запись с 8-байтным заголовком: вернуть смещение после неё.
static bool SkipSub(const unsigned char* buf, DWORD fsz, DWORD* pos)
{
    if (*pos + 8 > fsz) return false;
    DWORD sz = EssReadU32(buf + *pos + 4);
    if (*pos + 8 + sz > fsz) return false;
    *pos += 8 + sz;
    return true;
}

bool EssParse(EssFile* ef, unsigned char* buf, DWORD fsz)
{
    memset(ef, 0, sizeof(*ef));
    ef->buf = buf;
    ef->fsz = fsz;

    if (fsz < 24 || memcmp(buf, "TES3", 4) != 0) return false;
    ef->tes3SizeOld = EssReadU32(buf + 4);

    DWORD pos = 16;

    // HEDR: строго 300 байт данных.
    if (pos + 8 > fsz || memcmp(buf + pos, "HEDR", 4) != 0) return false;
    if (EssReadU32(buf + pos + 4) != 300) return false;
    if (pos + 8 + 300 > fsz) return false;
    pos += 8 + 300;

    // MAST(cstring) + DATA(8) на каждый мастер.
    for (;;)
    {
        if (pos + 8 > fsz) return false;
        if (memcmp(buf + pos, "MAST", 4) != 0) break;
        DWORD sz = EssReadU32(buf + pos + 4);
        if (sz == 0 || pos + 8 + sz > fsz) return false;
        if (ef->mastCount < 64)
            ef->mastNames[ef->mastCount++] = (const char*)(buf + pos + 8);
        pos += 8 + sz;
        if (pos + 8 > fsz || memcmp(buf + pos, "DATA", 4) != 0) return false;
        pos += 8 + EssReadU32(buf + pos + 4);
    }

    // GMDT, SCRD, SCRS (опциональные по факту; идём по заголовкам).
    if (pos + 8 <= fsz && memcmp(buf + pos, "GMDT", 4) == 0)
        if (!SkipSub(buf, fsz, &pos)) return false;
    if (pos + 8 <= fsz && memcmp(buf + pos, "SCRD", 4) == 0)
        if (!SkipSub(buf, fsz, &pos)) return false;
    if (pos + 8 <= fsz && memcmp(buf + pos, "SCRS", 4) == 0)
        if (!SkipSub(buf, fsz, &pos)) return false;

    // Data-записи до конца файла.
    ef->recStart = pos;
    DWORD capacity = (fsz - pos) / 16 + 1; // G.10.73: запись может занимать ровно 16 б (пустые данные)
    if (capacity > 30000) capacity = 30000;
    EssRecord* recs = (EssRecord*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(EssRecord) * capacity);
    if (!recs) return false;
    ef->recs = recs;

    while (pos + 16 <= fsz)
    {
        if (!EssIsType(buf + pos)) break;
        DWORD sz = EssReadU32(buf + pos + 4);
        if (pos + 16 + sz > fsz) break;
        if (ef->recCount >= capacity) break;
        EssRecord* r = &recs[ef->recCount++];
        r->type = EssReadU32(buf + pos);
        r->size = sz;
        r->dataOff = pos + 16;
        r->delFlag = EssReadU32(buf + pos + 8);
        r->recFlag = EssReadU32(buf + pos + 12);
        pos += 16 + sz;
    }
    if (pos != fsz || ef->recCount == 0)
    {
        ef->recCount = 0;
        return false;
    }

    // Счётчик записей: HEDR.data[296] = файловое смещение 16+8+296 = 320.
    if (fsz >= 324)
    {
        ef->numRecordsOff = 320;
        ef->numRecordsOld = EssReadU32(buf + 320);
    }
    return true;
}

DWORD EssFindSub(const unsigned char* data, DWORD dataSize, const char tag[4], DWORD* outSize)
{
    DWORD pos = 0;
    while (pos + 8 <= dataSize)
    {
        if (!EssIsType(data + pos)) return 0xFFFFFFFF;
        DWORD sz = EssReadU32(data + pos + 4);
        if (pos + 8 + sz > dataSize) return 0xFFFFFFFF;
        if (data[pos] == (unsigned char)tag[0] && data[pos + 1] == (unsigned char)tag[1] &&
            data[pos + 2] == (unsigned char)tag[2] && data[pos + 3] == (unsigned char)tag[3])
        {
            if (outSize) *outSize = sz;
            return pos + 8;
        }
        pos += 8 + sz;
    }
    return 0xFFFFFFFF;
}

bool EssGetSubStr(const unsigned char* data, DWORD dataSize, const char tag[4], char* out, size_t outSize)
{
    DWORD sz = 0;
    DWORD off = EssFindSub(data, dataSize, tag, &sz);
    if (off == 0xFFFFFFFF || sz == 0) { out[0] = 0; return false; }
    size_t n = sz < outSize - 1 ? sz : outSize - 1;
    memcpy(out, data + off, n);
    out[n] = 0;
    return true;
}

bool EssFixupHeader(const EssFile* ef, unsigned char* out, DWORD outSize, const DWORD* delRecordIdx, DWORD delRecordCount)
{
    // 1. numRecords: выясняем, что считает счётчик. Если старое значение равно
    // числу data-записей — считаем только их; если больше на небольшое k —
    // значит, движок учитывает ещё k заголовочных записей (HEDR/MAST/DATA/GMDT...).
    long long k = (long long)ef->numRecordsOld - (long long)ef->recCount;
    if (ef->numRecordsOff != 0 && k >= 0 && k <= 64)
    {
        long long newCount = (long long)ef->recCount - (long long)delRecordCount + k;
        if (newCount < 0) return false;
        EssWriteU32(out + ef->numRecordsOff, (DWORD)newCount);
    }
    else if (ef->numRecordsOff != 0)
    {
        // Расхождение больше допустимого — не трогаем счётчик.
        EssWriteU32(out + ef->numRecordsOff, ef->numRecordsOld);
    }

    // 2. TES3.size (смещение 4): по IDA (sub_4B54A0, хвост: a1[150] = a1[154])
    // движок пишет сюда НАКОПЛЕННЫЙ РАЗМЕР ЗАГОЛОВОЧНОЙ ЧАСТИ (TES3+HEDR+MAST+
    // DATA+GMDT+SCRD+SCRS) — в реальных .ess это recStart-16 (66088 при
    // recStart=66104). Мы шапку НЕ перестраиваем, её размер не меняется —
    // поэтому значение ОСТАВЛЯЕМ КАК ЕСТЬ (пересчёт в fsz-8 был бы ЛОЖЬЮ
    // для загрузчика).
    EssWriteU32(out + 4, ef->tes3SizeOld);
    return true;
}
