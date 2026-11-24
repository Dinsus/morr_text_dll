/////////////////////////////////////////////////////////////////////////
// src\0AngelOriginalPatches\0DialogSystem\VanillaDataLoader.cpp
// ----------------------------------------------------------------------
// Загрузка бинарных словарей ванильной 1С text.dll (режим M).
//
// topdata.bin:
//   +0x00 u32 n_names     — количество имён топиков
//   +0x04 u32 off_names   — смещение массива указателей на имена
//   +0x08 u32 n_pairs     — количество пар
//   +0x0C u32 off_pairs   — смещение массива пар {key_offset, value_index}
//   имена:  top + names[i]             -> строка (нуль-терминированная)
//   пары:   key   = top + pair[2i]
//           value = names[pair[2i+1]]  (индекс в массиве имён)
//
// celldata.bin:
//   +0x00 u32 count       — количество пар
//   +0x04 пары {key_offset, value_offset} по 8 байт
//   key   = top + pair[2i]
//   value = top + pair[2i+1]
//
// Все смещения в оригинале корректировались прибавлением базы файла.
/////////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Headers_0DialogSystem/VanillaDataLoader.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <map>
#include <string>

static std::map<std::string, std::string> g_vanilla_topics;	// линки топиков
static std::map<std::string, std::string> g_vanilla_cells;		// имена ячеек

// Файловые словари .top/.cel (определены в Topic.cpp / DictStr.cpp).
// Фаза B: в режиме M они в приоритете, .bin — fallback.
extern std::map<std::string, std::string> top_data;
extern std::map<std::string, std::string> cells;

// Читает файл целиком; возвращает буфер (вызывающий освобождает) или NULL.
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

// Читает строку по смещению с проверкой границ файла; NULL = битый файл.
static const char* StrAt(const BYTE* base, DWORD size, DWORD off)
{
	if (off >= size) return NULL;
	const BYTE* p = base + off;
	while (p < base + size && *p) ++p;
	if (p >= base + size) return NULL;	// нет завершающего нуля
	return (const char*)(base + off);
}

// ----------------------------------------------------------------------
// VanillaFileDictsPlan (24.11.2026, docs\VanillaFileDictsPlan.md):
// исход бинарного словаря при мягкой загрузке. Отсутствие файла — НЕ
// ошибка (решения D1/D4/D5), словарь просто остаётся пустым.
// ----------------------------------------------------------------------
typedef enum {
	VANILLA_BIN_OK = 0,        // файл есть и разобран
	VANILLA_BIN_NOT_FOUND = 1, // файла нет
	VANILLA_BIN_CORRUPT = 2    // файл есть, но битый — игнорируем
} VanillaBinStatus;

// Мягкая загрузка topdata.bin (линки топиков). Парсим во временную карту;
// в g_vanilla_topics переносим ТОЛЬКО полностью корректный результат.
static VanillaBinStatus TryLoadTopdataBin()
{
	DWORD size = 0;
	BYTE* top = LoadWholeFile("topdata.bin", &size);
	if (!top) return VANILLA_BIN_NOT_FOUND;

	std::map<std::string, std::string> parsed;
	VanillaBinStatus status = VANILLA_BIN_OK;
	do
	{
		if (size < 16) { status = VANILLA_BIN_CORRUPT; break; }
		DWORD n_names   = *(DWORD*)(top + 0);
		DWORD off_names = *(DWORD*)(top + 4);
		DWORD n_pairs   = *(DWORD*)(top + 8);
		DWORD off_pairs = *(DWORD*)(top + 12);
		if (off_names + 4 * n_names > size) { status = VANILLA_BIN_CORRUPT; break; }
		if (off_pairs + 8 * n_pairs > size) { status = VANILLA_BIN_CORRUPT; break; }
		for (DWORD i = 0; i < n_pairs; i++)
		{
			DWORD* pair = (DWORD*)(top + off_pairs + 8 * i);
			if (pair[1] >= n_names) { status = VANILLA_BIN_CORRUPT; break; }
			const char* key = StrAt(top, size, pair[0]);
			const char* val = StrAt(top, size, *(DWORD*)(top + off_names + 4 * pair[1]));
			if (!key || !val) { status = VANILLA_BIN_CORRUPT; break; }
			parsed[std::string(key)] = std::string(val);
		}
	} while (0);
	free(top);
	if (status == VANILLA_BIN_OK) g_vanilla_topics.swap(parsed);
	return status;
}

// Мягкая загрузка celldata.bin (имена ячеек) — тот же контракт.
static VanillaBinStatus TryLoadCelldataBin()
{
	DWORD size = 0;
	BYTE* cell = LoadWholeFile("celldata.bin", &size);
	if (!cell) return VANILLA_BIN_NOT_FOUND;

	std::map<std::string, std::string> parsed;
	VanillaBinStatus status = VANILLA_BIN_OK;
	do
	{
		if (size < 4) { status = VANILLA_BIN_CORRUPT; break; }
		DWORD count = *(DWORD*)(cell + 0);
		if (4 + 8 * count > size) { status = VANILLA_BIN_CORRUPT; break; }
		for (DWORD i = 0; i < count; i++)
		{
			DWORD* pair = (DWORD*)(cell + 4 + 8 * i);
			const char* key = StrAt(cell, size, pair[0]);
			const char* val = StrAt(cell, size, pair[1]);
			if (!key || !val) { status = VANILLA_BIN_CORRUPT; break; }
			parsed[std::string(key)] = std::string(val);
		}
	} while (0);
	free(cell);
	if (status == VANILLA_BIN_OK) g_vanilla_cells.swap(parsed);
	return status;
}

BOOL PRIVATE InitVanillaData()
{
	// Решения D1-D6 (docs\VanillaFileDictsPlan.md, подтверждены пользователем
	// 24.11.2026): файловые словари .top/.cel/.mrk (мастер + плагины) — в
	// приоритете; topdata.bin/celldata.bin — фолбэк ПО ТИПУ (вариант A);
	// отсутствие всех источников — НЕ ошибка: тихое сообщение и продолжение
	// загрузки. Ни одного ReportFatalError — все три исхода запускают игру.
	InitFileLists();
	bool savedStrict = g_FileLoadersStrict;
	g_FileLoadersStrict = FALSE;
	// Ключи angel.ini теперь послушны и в M (решение пользователя 24.11.2026,
	// m02092 — D3 пересмотрено): каждый тип файловых словарей грузится только
	// при своём ключе = 1 (мастер + плагины); при 0 тип пропускается целиком
	// с логом. LoadTopdataForPlugins > .top, LoadMarkTopicForPlugins > .mrk,
	// LoadCellsForPlugins > .cel. Поведение MT/MB не меняется.
	int loadTopics = GetPrivateProfileInt( "General", "LoadTopdataForPlugins", 0, ".\\angel.ini" );
	int loadMarks  = GetPrivateProfileInt( "General", "LoadMarkTopicForPlugins", 0, ".\\angel.ini" );
	int loadCells  = GetPrivateProfileInt( "General", "LoadCellsForPlugins", 0, ".\\angel.ini" );
	if (loadTopics)
		LoadTopicData();
	else
		CreateFirstLightLog(TEXT_RUEN("Initialize: LoadTopdataForPlugins=0 - файловые словари .top пропущены.", "Initialize: LoadTopdataForPlugins=0 - .top file dictionaries skipped."));
	if (loadMarks)
		LoadMarkTopicData();
	else
		CreateFirstLightLog(TEXT_RUEN("Initialize: LoadMarkTopicForPlugins=0 - файловые словари .mrk пропущены.", "Initialize: LoadMarkTopicForPlugins=0 - .mrk file dictionaries skipped."));
	if (loadCells)
		LoadCellData();
	else
		CreateFirstLightLog(TEXT_RUEN("Initialize: LoadCellsForPlugins=0 - файловые словари .cel пропущены.", "Initialize: LoadCellsForPlugins=0 - .cel file dictionaries skipped."));
	g_FileLoadersStrict = savedStrict;

	// D1 (вариант A): .bin подключается только для тех типов, которые
	// файловые словари не покрыли.
	VanillaBinStatus topStatus = VANILLA_BIN_NOT_FOUND;
	if (top_data.empty())
		topStatus = TryLoadTopdataBin();
	VanillaBinStatus cellStatus = VANILLA_BIN_NOT_FOUND;
	if (cells.empty())
		cellStatus = TryLoadCelldataBin();

	// Логирование источников в 00_text_dll_first_light.log (D6).
	if (!top_data.empty())
		CreateFirstLightLog(TEXT_RUEN("Initialize: топики — из файловых словарей .top.", "Initialize: topics - from .top file dictionaries."));
	else if (topStatus == VANILLA_BIN_OK)
		CreateFirstLightLog(TEXT_RUEN("Initialize: топики — из topdata.bin.", "Initialize: topics - from topdata.bin."));
	else if (topStatus == VANILLA_BIN_CORRUPT)
		CreateFirstLightLog(TEXT_RUEN("Initialize: topdata.bin повреждён, словарь топиков пуст.", "Initialize: topdata.bin is corrupt, the topic dictionary is empty."));
	else
		CreateFirstLightLog(TEXT_RUEN("Initialize: источник топиков не найден.", "Initialize: no topic source found."));

	if (!cells.empty())
		CreateFirstLightLog(TEXT_RUEN("Initialize: ячейки — из файловых словарей .cel.", "Initialize: cells - from .cel file dictionaries."));
	else if (cellStatus == VANILLA_BIN_OK)
		CreateFirstLightLog(TEXT_RUEN("Initialize: ячейки — из celldata.bin.", "Initialize: cells - from celldata.bin."));
	else if (cellStatus == VANILLA_BIN_CORRUPT)
		CreateFirstLightLog(TEXT_RUEN("Initialize: celldata.bin повреждён, словарь ячеек пуст.", "Initialize: celldata.bin is corrupt, the cell dictionary is empty."));
	else
		CreateFirstLightLog(TEXT_RUEN("Initialize: источник ячеек не найден.", "Initialize: no cell source found."));

	// D5: пустые словари — тихое сообщение, игра продолжает работу
	// (текст останется непереведённым, как у оригинальной 1С-DLL без словарей).
	if (top_data.empty() && g_vanilla_topics.empty() && cells.empty() && g_vanilla_cells.empty())
		CreateFirstLightLog(TEXT_RUEN("Initialize: Файлы перевода не найдены. Игра продолжит работу с непереведённым текстом.", "Initialize: Translation files not found. The game will continue with untranslated text."));

	return TRUE;
}

void PRIVATE FreeVanillaData()
{
	// Фаза B: освобождаем и файловые словари, если они были загружены.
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
	// Фаза B: файловые .top в приоритете, .bin — fallback.
	// Нормализация ключа — как в CopyTopicFromDialog (Topic.cpp):
	// '*'->0x7F, Ё->Е, A-Z->a-z, 0xE0-0xFF->-0x20, \\n->' '.
	char norm[1024];
	int i = 0;
	for (; i < 1023 && key[i]; i++)
	{
		unsigned char c = (unsigned char)key[i];
		if (c == '*') c = 0x7F;
		else if (c == 168) c = 0xC5;			// Ё->Е
		else if (c == 184) c = 0xE5;			// ё->е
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
	// Фаза B: файловые .cel в приоритете, .bin — fallback.
	std::map<std::string, std::string>::const_iterator it = cells.find(std::string(key));
	if (it != cells.end()) return it->second.c_str();
	std::map<std::string, std::string>::const_iterator it2 = g_vanilla_cells.find(std::string(key));
	if (it2 == g_vanilla_cells.end()) return NULL;
	return it2->second.c_str();
}