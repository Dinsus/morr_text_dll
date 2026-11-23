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
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <map>
#include <string>

static std::map<std::string, std::string> g_vanilla_topics;	// линки топиков
static std::map<std::string, std::string> g_vanilla_cells;		// имена €чеек

// ‘айловые словари .top/.cel (определены в Topic.cpp / DictStr.cpp).
// ‘аза B: в режиме M они в приоритете, .bin Ч fallback.
extern std::map<std::string, std::string> top_data;
extern std::map<std::string, std::string> cells;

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
		ReportFatalError(TEXT_RUEN("text.dll (режим M): не удалось открыть topdata.bin.\n"
			"Ётот файл об€зателен дл€ ванильного Morrowind 1.2.0722 (лежит в папке игры).",
			"text.dll (mode M): failed to open topdata.bin.\n"
			"This file is required for vanilla Morrowind 1.2.0722 (located in the game folder)."));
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
		ReportFatalError(TEXT_RUEN("topdata.bin повреждЄн или неверного формата (режим M).", "topdata.bin is corrupted or has an invalid format (mode M)."));
		return FALSE;
	}

	// --- celldata.bin: имена €чеек ---
	ok = FALSE;
	BYTE* cell = LoadWholeFile("celldata.bin", &size);
	if (!cell)
	{
		ReportFatalError(TEXT_RUEN("text.dll (режим M): не удалось открыть celldata.bin.\n"
			"Ётот файл об€зателен дл€ ванильного Morrowind 1.2.0722 (лежит в папке игры).",
			"text.dll (mode M): failed to open celldata.bin.\n"
			"This file is required for vanilla Morrowind 1.2.0722 (located in the game folder)."));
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
		ReportFatalError(TEXT_RUEN("celldata.bin повреждЄн или неверного формата (режим M).", "celldata.bin is corrupted or has an invalid format (mode M)."));
		return FALSE;
	}

	// ‘аза B (HealthEngine2 B.3, гибрид из docs\\phase-m\\1c-vanilla-analysis.md):
	// файловые словари .cel/.top/.mrk в приоритете, .bin Ч fallback.
	// ¬ режиме M файлы могут отсутствовать (чистые сборки без перевода модов) Ч м€гкий режим.
	InitFileLists();
	bool savedStrict = g_FileLoadersStrict;
	g_FileLoadersStrict = FALSE;
	LoadCellData();
	LoadTopicData();
	LoadMarkTopicData();
	g_FileLoadersStrict = savedStrict;

	return TRUE;
}

void PRIVATE FreeVanillaData()
{
	// ‘аза B: освобождаем и файловые словари, если они были загружены.
	FreeCellData();
	FreeTopicData();
	FreeMarkTopicData();
	gamefilelist.clear();
	g_vanilla_topics.clear();
	g_vanilla_cells.clear();
}

const char* PRIVATE VanillaLookupTopic(const char* key)
{
	if (!key) return NULL;
	// ‘аза B: файловые .top в приоритете, .bin Ч fallback.
	// Ќормализаци€ ключа Ч как в CopyTopicFromDialog (Topic.cpp):
	// '*'->0x7F, ®->≈, A-Z->a-z, 0xE0-0xFF->-0x20, \\n->' '.
	char norm[1024];
	int i = 0;
	for (; i < 1023 && key[i]; i++)
	{
		unsigned char c = (unsigned char)key[i];
		if (c == '*') c = 0x7F;
		else if (c == 168) c = 0xC5;			// ®->≈
		else if (c == 184) c = 0xE5;			// Є->е
		else if (c >= 'A' && c <= 'Z') c += 0x20;
		else if (c >= 0xE0 && c <= 0xFF) c -= 0x20;
		else if (c == 0x0A) c = ' ';
		norm[i] = (char)c;
	}
	norm[i] = 0;
	std::map<std::string, std::string>::const_iterator it = top_data.find(std::string(norm));
	if (it != top_data.end()) return it->second.c_str();
	std::map<std::string, std::string>::const_iterator it2 = g_vanilla_topics.find(std::string(key));
	if (it2 == g_vanilla_topics.end()) return NULL;
	return it2->second.c_str();
}

const char* PRIVATE VanillaLookupCell(const char* key)
{
	if (!key) return NULL;
	// ‘аза B: файловые .cel в приоритете, .bin Ч fallback.
	std::map<std::string, std::string>::const_iterator it = cells.find(std::string(key));
	if (it != cells.end()) return it->second.c_str();
	std::map<std::string, std::string>::const_iterator it2 = g_vanilla_cells.find(std::string(key));
	if (it2 == g_vanilla_cells.end()) return NULL;
	return it2->second.c_str();
}
