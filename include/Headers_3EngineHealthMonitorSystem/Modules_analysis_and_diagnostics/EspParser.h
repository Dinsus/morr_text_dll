// include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/EspParser.h
#pragma once
#include <vector>
#include <string>
#include <cstdint> // Для uint32_t
/////////////////////////////////////////////////////////////////////////////
// --- Структуры данных для формата модов ---
// Мы переносим их сюда, потому что именно "Парсер" работает с ними напрямую.
/////////////////////////////////////////////////////////////////////////////
#pragma pack(push, 1)
struct RecordHeader {
    char type[4];
    uint32_t size;
    uint32_t unknown;
    uint32_t flags;
};
struct TES3Header {
    RecordHeader header;
    float version;
    uint32_t fileType;
    char companyName[32];
    char description[256];
    uint32_t recordCount;
};
#pragma pack(pop)

// Главная функция "Парсера".
// Принимает путь к моду и возвращает список всех ID объектов, которые он нашёл.
std::vector<std::string> ParseEspFile(const std::string& modName);
/////////////////////////////////////////////////////////////////////////////