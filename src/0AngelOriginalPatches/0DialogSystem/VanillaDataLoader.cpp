/////////////////////////////////////////////////////////////////////////
// src\0AngelOriginalPatches\0DialogSystem\VanillaDataLoader.cpp
// ----------------------------------------------------------------------
// «агрузка бинарных словарей ванильной 1— text.dll (режим M).
//
// topdata.bin:
//   +0x00 u32 n_names     Ч количество имЄн топиков
//   +0x04 u32 off_names   Ч смещение массива указателей на имена
//   +0x08 u32 n_pairs     Ч количество пар
//   +0x0C u32 off_pairs   Ч смещение массива пар {key_offset, value_index}
//   имена:  top + names[i]             -> строка (нуль-терминированна€)
//   пары:   key   = top + pair[2i]
//           value = names[pair[2i+1]]  (индекс в массиве имЄн)
//
// celldata.bin:
//   +0x00 u32 count       Ч количество пар
//   +0x04 пары {key_offset, value_offset} по 8 байт
//   key   = top + pair[2i]
//   value = top + pair[2i+1]
//
// ¬се смещени€ в оригинале корректировались прибавлением базы файла.
/////////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_0DialogSystem/VanillaDataLoader.h"
#include <map>
#include <string>

static std::map<std::string, std::string> g_vanilla_topics;	// линки топиков
static std::map<std::string, std::string> g_vanilla_cells;		// имена €чеек

// „итает файл целиком; возвращает буфер (вызывающий освобождает) или NULL.
static BYTE* LoadWholeFile(const char* name, DWORD* size_out)
{
	FILE* f = fopen(name, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size <= 0) { fclose(f); return NULL; }
	BYTE* buf = (BYTE*)malloc((size_t)size);
	if (!buf) { fclose(f); return NULL; }
	if (fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); fclose(f); return NULL; }
	fclose(f);
	if (size_out) *size_out = (DWORD)size;
	return buf;
}

// „итает строку по смещению с проверкой границ файла; NULL = битый файл.
static const char* StrAt(const BYTE* base, DWORD size, DWORD off)
{
	if (off >= size) return NULL;
	const BYTE* p = base + off;
	while (p < base + size && *p) ++p;
	if (p >= base + size) return NULL;	// нет завершающего нул€
	return (const char*)(base + off);
}

BOOL PRIVATE InitVanillaData()
{
	DWORD size = 0;
	BOOL ok = FALSE;

	// --- topdata.bin: линки топиков ---
	BYTE* top = LoadWholeFile("topdata.bin", &size);
	if (!top)
	{
		ReportFatalError("text.dll (режим M): не удалось открыть topdata.bin.\n"
			"Ётот файл об€зателен дл€ ванильного Morrowind 1.2.0722 (лежит в папке игры).");
		return FALSE;
	}
	do
	{
		if (size < 16) break;
		DWORD n_names   = *(DWORD*)(top + 0);
		DWORD off_names = *(DWORD*)(top + 4);
		DWORD n_pairs   = *(DWORD*)(top + 8);
		DWORD off_pairs = *(DWORD*)(top + 12);
		if (off_names + 4 * n_names > size) break;
		if (off_pairs + 8 * n_pairs > size) break;
		ok = TRUE;
		for (DWORD i = 0; i < n_pairs; i++)
		{
			DWORD* pair = (DWORD*)(top + off_pairs + 8 * i);
			if (pair[1] >= n_names) { ok = FALSE; break; }
			const char* key = StrAt(top, size, pair[0]);
			const char* val = StrAt(top, size, *(DWORD*)(top + off_names + 4 * pair[1]));
			if (!key || !val) { ok = FALSE; break; }
			g_vanilla_topics[std::string(key)] = std::string(val);
		}
	} while (0);
	free(top);
	if (!ok)
	{
		ReportFatalError("topdata.bin повреждЄн или неверного формата (режим M).");
		return FALSE;
	}

	// --- celldata.bin: имена €чеек ---
	ok = FALSE;
	BYTE* cell = LoadWholeFile("celldata.bin", &size);
	if (!cell)
	{
		ReportFatalError("text.dll (режим M): не удалось открыть celldata.bin.\n"
			"Ётот файл об€зателен дл€ ванильного Morrowind 1.2.0722 (лежит в папке игры).");
		return FALSE;
	}
	do
	{
		if (size < 4) break;
		DWORD count = *(DWORD*)(cell + 0);
		if (4 + 8 * count > size) break;
		ok = TRUE;
		for (DWORD i = 0; i < count; i++)
		{
			DWORD* pair = (DWORD*)(cell + 4 + 8 * i);
			const char* key = StrAt(cell, size, pair[0]);
			const char* val = StrAt(cell, size, pair[1]);
			if (!key || !val) { ok = FALSE; break; }
			g_vanilla_cells[std::string(key)] = std::string(val);
		}
	} while (0);
	free(cell);
	if (!ok)
	{
		ReportFatalError("celldata.bin повреждЄн или неверного формата (режим M).");
		return FALSE;
	}

	return TRUE;
}

void PRIVATE FreeVanillaData()
{
	g_vanilla_topics.clear();
	g_vanilla_cells.clear();
}

const char* PRIVATE VanillaLookupTopic(const char* key)
{
	if (!key) return NULL;
	std::map<std::string, std::string>::const_iterator it = g_vanilla_topics.find(std::string(key));
	if (it == g_vanilla_topics.end()) return NULL;
	return it->second.c_str();
}

const char* PRIVATE VanillaLookupCell(const char* key)
{
	if (!key) return NULL;
	std::map<std::string, std::string>::const_iterator it = g_vanilla_cells.find(std::string(key));
	if (it == g_vanilla_cells.end()) return NULL;
	return it->second.c_str();
}
