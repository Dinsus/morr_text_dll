// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.h"
#include <fstream>
#include <map>
#include <string>
#include <vector>
/////////////////////////////////////////////////////////////////////////////
// Фаза 3.5: "Археолог" расширен.
// --------------------------------------------------------------------------
// Раньше парсились только WEAP/ARMO/NPC_ и только подзапись NAME.
// Теперь: считаем ВСЕ типы записей TES3 (статистика), а ID объектов
// извлекаем из безопасного списка типов с честными подзаписями.
// Добавлены ограничения: не более kMaxRecordsPerMod записей на мод и
// защита от битых подзаписей.
/////////////////////////////////////////////////////////////////////////////
// Типы записей TES3 с честными подзаписями (ID хранится в подзаписи NAME).
// LAND/PGRD/SNDG и прочие бинарные типы НЕ входят: в их данных NAME может
// встретиться случайно и дать ложные ID.
static const char* kSubRecordTypes[] = {
    "WEAP", "ARMO", "NPC_", "CREA", "BODY", "CONT", "DOOR", "STAT", "ACTI",
    "LIGH", "ALCH", "APPA", "BOOK", "CLOT", "INGR", "LEVI", "LEVC", "LOCK",
    "MISC", "PROB", "REPA", "SCPT", "SOUN", "SPEL", "ENCH", "CLAS", "RACE",
    "FACT", "REGN", "GLOB", "GMST", "CELL"
};
static const int kSubRecordTypeCount = sizeof(kSubRecordTypes) / sizeof(kSubRecordTypes[0]);
static const size_t kMaxRecordsPerMod = 100000;  // защита от гигантских модов (TR и т.п.)

static bool IsSafeType(const std::string& recType)
{
    for (int i = 0; i < kSubRecordTypeCount; i++) {
        if (recType == kSubRecordTypes[i]) {
            return true;
        }
    }
    return false;
}
/////////////////////////////////////////////////////////////////////////////
// ParseEspFile
/////////////////////////////////////////////////////////////////////////////
std::vector<std::string> ParseEspFile(const std::string& modName)
{
    std::vector<std::string> foundObjectIds;
    std::map<std::string, size_t> typeStats;  // Фаза 3.5: статистика типов
    std::string filePath = "Data Files\\" + modName;
    std::ifstream modFile(filePath, std::ios::binary);
    if (!modFile.is_open())
    {
        DEEP_SCAN_LOG(TEXT_RUEN("EspParser: ОШИБКА: Не удалось открыть файл мода: %s", "EspParser: ERROR: Failed to open mod file: %s"), filePath.c_str());
        return foundObjectIds; // Возвращаем пустой список
    }
    DEEP_SCAN_LOG(TEXT_RUEN("EspParser: --- Начало анализа мода: %s ---", "EspParser: --- Starting analysis of mod: %s ---"), modName.c_str());
    // Читаем заголовок TES3 для валидации.
    // ВАЖНО (Фаза 3.5): внутри записи TES3 лежит ПОДзапись HEDR (8 байт
    // заголовка + 300 байт данных), поэтому просто читаем RecordHeader,
    // проверяем сигнатуру "TES3" и ПРОПУСКАЕМ весь блок данных записи -
    // следующая позиция файла = начало первой настоящей записи.
    RecordHeader tes3;
    modFile.read(reinterpret_cast<char*>(&tes3), sizeof(RecordHeader));
    if (modFile.gcount() != sizeof(RecordHeader) || std::string(tes3.type, 4) != "TES3")
    {
        DEEP_SCAN_LOG(TEXT_RUEN("EspParser: ОШИБКА: Неверный формат файла: %s", "EspParser: ERROR: Invalid file format: %s"), modName.c_str());
        return foundObjectIds;
    }
    if (tes3.size > 64 * 1024 * 1024) {
        DEEP_SCAN_LOG(TEXT_RUEN("EspParser: ОШИБКА: подозрительный размер TES3-заголовка (%u) в %s", "EspParser: ERROR: suspicious TES3 header size (%u) in %s"), tes3.size, modName.c_str());
        return foundObjectIds;
    }
    modFile.seekg(sizeof(RecordHeader) + tes3.size, std::ios::beg);
    // --- ГЛАВНЫЙ ЦИКЛ: читаем ВСЕ записи файла ---
    size_t recordIndex = 0;
    while (modFile && recordIndex < kMaxRecordsPerMod)
    {
        RecordHeader recHeader;
        modFile.read(reinterpret_cast<char*>(&recHeader), sizeof(RecordHeader));
        if (modFile.gcount() != sizeof(RecordHeader)) break; // Конец файла
        if (recHeader.size == 0 || recHeader.size > 64 * 1024 * 1024) break;  // защита от цикла/мусора
        std::string recType(recHeader.type, 4);
        std::vector<char> recData(recHeader.size);
        modFile.read(recData.data(), recHeader.size);
        if (modFile.gcount() != recHeader.size) break; // Ошибка чтения
        recordIndex++;
        typeStats[recType]++;  // Фаза 3.5: считаем все типы
        // --- ID объекта: только для безопасных типов с подзаписями ---
        if (IsSafeType(recType))
        {
            // Проходим по подзаписям записи (type[4] + size[4] + данные).
            size_t i = 0;
            bool found = false;
            while (i + 8 <= recData.size() && !found)
            {
                char subType[5];
                memcpy(subType, &recData[i], 4);
                subType[4] = 0;
                uint32_t subSize = *reinterpret_cast<uint32_t*>(&recData[i + 4]);
                if (subSize > recData.size() - (i + 8)) {
                    break;  // повреждённая подзапись - останавливаемся
                }
                if (strcmp(subType, "NAME") == 0)
                {
                    // G.10.12: ID - строка после 8 байт заголовка подзаписи,
                    // ограниченная длиной subSize (битая NAME без NUL больше
                    // не читается за пределами подзаписи).
                    const char* idPtr = recData.data() + (i + 8);
                    size_t idLen = 0;
                    while (idLen < subSize && idPtr[idLen] != '\0') {
                        ++idLen;
                    }
                    std::string objectId(idPtr, idLen);
                    if (!objectId.empty()) {
                        foundObjectIds.push_back(objectId);
                        found = true;
                    }
                }
                i += 8 + subSize;
            }
        }
    }
    if (recordIndex >= kMaxRecordsPerMod) {
        DEEP_SCAN_LOG(TEXT_RUEN("EspParser: ПРЕДУПРЕЖДЕНИЕ: достигнут лимит %u записей для мода %s - анализ остановлен.", "EspParser: WARNING: reached the limit of %u records for mod %s - analysis stopped."), (unsigned)kMaxRecordsPerMod, modName.c_str());
    }
    // --- Фаза 3.5: статистика типов в лог ---
    {
        std::string statLine = TEXT_RUEN("EspParser: Статистика типов записей мода ", "EspParser: Record type statistics for mod ") + modName + ": ";
        bool first = true;
        for (std::map<std::string, size_t>::const_iterator it = typeStats.begin(); it != typeStats.end(); ++it) {
            char part[64];
            sprintf_s(part, sizeof(part), "%s%s=%u", first ? "" : ", ", it->first.c_str(), (unsigned)it->second);
            statLine += part;
            first = false;
        }
        DEEP_SCAN_LOG("%s", statLine.c_str());
    }
    DEEP_SCAN_LOG(TEXT_RUEN("EspParser: --- Анализ мода %s завершён. Найдено %zu объектов. ---", "EspParser: --- Analysis of mod %s complete. Found %zu objects. ---"), modName.c_str(), foundObjectIds.size());
    return foundObjectIds;
}
/////////////////////////////////////////////////////////////////////////////