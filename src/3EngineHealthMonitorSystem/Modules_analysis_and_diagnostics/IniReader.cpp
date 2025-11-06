// src/3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/IniReader.cpp
#include "stdafx.h"
#include <windows.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/IniReader.h"
/////////////////////////////////////////////////////////////////////////////
// ReadMorrowindIni
// --------------------------------------------------------------------------
// Читает секцию [Game Files] из Morrowind.ini.
/////////////////////////////////////////////////////////////////////////////
std::vector<std::string> ReadMorrowindIni()
{
    std::vector<std::string> loadOrder;
    // Увеличили буфер для пути файла, чтобы избежать усечения при длинных путях или специфичных именах плагинов
    char fileNameBuffer[4096];
    DEEP_SCAN_LOG(
        "IniReader: Попытка прочитать порядок загрузки из Morrowind.ini...",
        "IniReader: Attempting to read load order from Morrowind.ini..."
    );
    // Считываем все ключи "GameFileX"
    for (int i = 0; i < 512; ++i) // Ограничимся 512 плагинами
    {
        char keyName[32];
        sprintf_s(keyName, "GameFile%d", i);
        DWORD result = GetPrivateProfileStringA("Game Files", keyName, "", fileNameBuffer, sizeof(fileNameBuffer), ".\\Morrowind.ini");
        if (result > 0)
        {
            loadOrder.push_back(fileNameBuffer);
            DEEP_SCAN_LOG(
                "IniReader:  -> Найден плагин [%d]: %s",
                "IniReader:  -> Found plugin [%d]: %s",
                i, fileNameBuffer
            );
            SecureZeroMemory(fileNameBuffer, sizeof(fileNameBuffer));
        }
        else
        {
            break; // Список закончился
        }
    }
    if (!loadOrder.empty()) {
        DEEP_SCAN_LOG(
            "IniReader: Порядок загрузки успешно прочитан. Всего плагинов: %zu",
            "IniReader: Load order successfully read. Total plugins: %zu",
            loadOrder.size()
        );
    } else {
        DEEP_SCAN_LOG(
            "IniReader: ПРЕДУПРЕЖДЕНИЕ: Не удалось прочитать порядок загрузки.",
            "IniReader: WARNING: Failed to read load order."
        );
    }
    return loadOrder;
}
/////////////////////////////////////////////////////////////////////////////