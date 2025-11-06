// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.h"
#include <fstream>
/////////////////////////////////////////////////////////////////////////////
// ParseEspFile
// --------------------------------------------------------------------------
// "Археолог": вскрывает .esp/.esm файл и извлекает все ID объектов.
/////////////////////////////////////////////////////////////////////////////
std::vector<std::string> ParseEspFile(const std::string& modName)
{
    std::vector<std::string> foundObjectIds;
    std::string filePath = "Data Files\\" + modName;
    std::ifstream modFile(filePath, std::ios::binary);
    if (!modFile.is_open())
    {
        DEEP_SCAN_LOG(
            "EspParser: ОШИБКА: Не удалось открыть файл мода: %s",
            "EspParser: ERROR: Failed to open mod file: %s",
            filePath.c_str()
        );
        return foundObjectIds; // Возвращаем пустой список
    }
    DEEP_SCAN_LOG(
        "EspParser: --- Начало анализа мода: %s ---",
        "EspParser: --- Starting mod analysis: %s ---",
        modName.c_str()
    );
    // Читаем заголовок TES3 для валидации
    TES3Header tes3;
    modFile.read(reinterpret_cast<char*>(&tes3), sizeof(TES3Header));
    if (modFile.gcount() != sizeof(TES3Header) || std::string(tes3.header.type, 4) != "TES3")
    {
        DEEP_SCAN_LOG(
            "EspParser: ОШИБКА: Неверный формат файла: %s",
            "EspParser: ERROR: Invalid file format: %s",
            modName.c_str()
        );
        return foundObjectIds;
    }
    // --- ГЛАВНЫЙ ЦИКЛ: Читаем все записи в файле ---
    while (modFile)
    {
        RecordHeader recHeader;
        modFile.read(reinterpret_cast<char*>(&recHeader), sizeof(RecordHeader));
        if (modFile.gcount() != sizeof(RecordHeader)) break; // Конец файла
        std::string recType(recHeader.type, 4);
        std::vector<char> recData(recHeader.size);
        modFile.read(recData.data(), recHeader.size);
        if (modFile.gcount() != recHeader.size) break; // Ошибка чтения
        // --- ИЩЕМ ID ОБЪЕКТА (ПОКА ТОЛЬКО ДЛЯ WEAP, ARMO, NPC_) ---
        if (recType == "WEAP" || recType == "ARMO" || recType == "NPC_")
        {
            // Проходим по данным записи в поиске подзаписи "NAME"
            for (size_t i = 0; i < recData.size() - 8; ) { // -8 для безопасности
                char* subRecType = &recData[i];
                uint32_t subRecSize = *reinterpret_cast<uint32_t*>(&recData[i + 4]);
                if (std::string(subRecType, 4) == "NAME")
                {
                    // ID - это строка, идущая после 8 байт заголовка подзаписи
                    std::string objectId(&recData[i + 8]);
                    foundObjectIds.push_back(objectId); // Добавляем найденный ID в наш список
                    break; // Нашли ID, дальше эту запись не смотрим
                }
                if (subRecSize > recData.size()) {
                    DEEP_SCAN_LOG(
                        "EspParser: ОШИБКА: Повреждённая подзапись в моде %s. Анализ объекта прерван.",
                        "EspParser: ERROR: Corrupted subrecord in mod %s. Object analysis aborted.",
                        modName.c_str()
                    );
                    break;
                }
                i += 8 + subRecSize; // Переходим к следующей подзаписи
            }
        }
    }
    DEEP_SCAN_LOG(
        "EspParser: --- Анализ мода %s завершён. Найдено %zu объектов. ---",
        "EspParser: --- Mod analysis %s completed. Found %zu objects. ---",
        modName.c_str(), foundObjectIds.size()
    );
    return foundObjectIds;
}
/////////////////////////////////////////////////////////////////////////////