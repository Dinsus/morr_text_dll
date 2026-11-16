// src/0DialogSystem/DataLoaders/FileListInitializer.cpp
#include "stdafx.h"
#include "Headers_0DialogSystem/DataLoadersMaster.h"
#include <string>
#include <vector>

//---------------------------------------------------------------------------
// --- ОПРЕДЕЛЕНИЕ ГЛОБАЛЬНЫХ ПЕРЕМЕННЫХ ---
//---------------------------------------------------------------------------

// Это "тело" нашего списка плагинов. Единственное место во всём проекте,
// где эта переменная физически создаётся в памяти.
std::vector<std::string> gamefilelist;
// Добавляем глобальную переменную по подгрузке русской локализации
bool g_EnableRussianLocalization = true;
// Реализация функции, перенесённой из DialogEngine.cpp
void InitFileLists()
{
    const size_t MAX_FNAME_LENGTH = 4096;   // Современные пути могут быть длинными
    const size_t MAX_GAME_FILES = 1024;     // Железный предел для абсолютной безопасности
    char fname[MAX_FNAME_LENGTH];

    // Предварительно резервируем память, чтобы избежать частых перераспределений
    gamefilelist.reserve(MAX_GAME_FILES);
    for (int i = 0; i < MAX_GAME_FILES; ++i)
    {
        // Создаём имя ключа современным и безопасным способом
        std::string keyName = "GameFile" + std::to_string(i);

		// Читаем значение из .ini файла с проверкой длины
        DWORD result = GetPrivateProfileString("Game Files", keyName.c_str(), "",
                                            fname, sizeof(fname), ".\\Morrowind.ini");

		// Если ключ не найден ИЛИ имя файла слишком длинное - прерываем цикл
        // Даже если в .ini будет GameFile5000 - мы остановимся на 1024
        if (result == 0 || result >= sizeof(fname) - 1)
            break; // Или когда ключи закончатся

        // Добавляем найденный файл в наш список
        gamefilelist.push_back(fname);
    }
}
/////////////////////////////////////////////////////////////////////////////////////