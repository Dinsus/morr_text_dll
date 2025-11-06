// src/2HelperFunctions/MorrowindEngineNotCriticalWarnings.cpp - Реализация Монитора Здоровья
#include "stdafx.h"
#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>
#include <time.h>
#include <vector>
#include <string>
// --- Глобальные переменные для хранения оригинальных функций ---
// Нам нужно "запомнить" оригинальные функции, чтобы вызывать их после нашей работы.
void (*pOriginal_game_con_printf) (DWORD,char*,...);
void (*pOriginal_game_popup_print) (char*,DWORD ,DWORD );

// Глобальная переменная для хранения пути к лог-файлу
char g_notCriticalLogPath[MAX_PATH] = { 0 };
/////////////////////////////////////////////////////////////////////////////
// Angel_ConsolePrintf_Hook
// --------------------------------------------------------------------------
// НАШ ШПИОН, который перехватывает ВСЕ сообщения для ВНУТРИИГРОВОЙ КОНСОЛИ.
/////////////////////////////////////////////////////////////////////////////
static void Angel_ConsolePrintf_Hook(DWORD data, char* format, ...)
{
    // --- 1. Форматируем и записываем сообщение в НАШ лог ---
    // Используем динамический буфер вместо большого стекового массива
    std::vector<char> messageBufferVec(16384);
    va_list args;
    va_start(args, format);
    _vsnprintf_s(messageBufferVec.data(), messageBufferVec.size(), _TRUNCATE, format, args);
    va_end(args);
    const char* messageBuffer = messageBufferVec.data();
    FILE* logFile;
    if (g_notCriticalLogPath[0] != 0 && fopen_s(&logFile, g_notCriticalLogPath, "a") == 0)
    {
        // Получаем время
        time_t rawtime;
        struct tm timeinfo;
        time(&rawtime);
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        fprintf(logFile, "[%s] [%s] %s\n", timeBuffer, CONSOLE_TEXT(
            "Источник: Игровая консоль",
            "Source: Game console"
        ), messageBuffer);
        fflush(logFile); // Немедленно записываем на диск
        fclose(logFile);
    }

    // --- 2. ВЫЗЫВАЕМ ОРИГИНАЛЬНУЮ ФУНКЦИЮ ---
    // Это критически важно! Мы передаём сообщение дальше, чтобы оно всё равно
    // появилось в игровой консоли. Мы лишь "подслушали" его.
    // Отправим расширенное сообщение в буфер отладки Windows (без взаимодействия с игровым GUI)
    const size_t kMaxConsoleLen = 1024;
    std::string truncated;
    if (strlen(messageBuffer) > kMaxConsoleLen) {
        truncated.assign(messageBuffer, kMaxConsoleLen - 12);
        truncated += " ...(truncated)";
    } else {
        truncated = messageBuffer;
    }
    OutputDebugStringA(truncated.c_str());
    // В игровой консоли покажем только короткую заметку, чтобы не перегружать её большими блоками текста.
    if (pOriginal_game_con_printf) {
        va_list args;
        va_start(args, format);
        pOriginal_game_con_printf(data, format, args);
        va_end(args);
    }

    // OutputDebugString оставляем для отладки
    OutputDebugStringA(truncated.c_str());
    
    // Очистим буфер с полными данными
    SecureZeroMemory(messageBufferVec.data(), messageBufferVec.size());
}
/////////////////////////////////////////////////////////////////////////////
// Angel_PopupPrint_Hook
// --------------------------------------------------------------------------
// НАШ ШПИОН, который перехватывает ВСЕ всплывающие сообщения (MessageBox).
/////////////////////////////////////////////////////////////////////////////
static void Angel_PopupPrint_Hook(char* message, DWORD arg1, DWORD arg2)
{
    // --- 1. Записываем сообщение в НАШ лог ---
    FILE* logFile;
    if (g_notCriticalLogPath[0] != 0 && fopen_s(&logFile, g_notCriticalLogPath, "a") == 0)
    {
        time_t rawtime;
        struct tm timeinfo;
        time(&rawtime);
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        fprintf(logFile, "[%s] [%s] %s\n", timeBuffer, CONSOLE_TEXT(
            "Источник: Всплывающее сообщение",
            "Source: Popup message"
        ), message);
        fflush(logFile);
        fclose(logFile);
    }

    // --- 2. ВЫЗЫВАЕМ ОРИГИНАЛЬНУЮ ФУНКЦИЮ ---
    // Сообщение всё равно появится на экране, как и задумано игрой.
    if (pOriginal_game_popup_print) {
        pOriginal_game_popup_print(message, arg1, arg2);
    }
}
/////////////////////////////////////////////////////////////////////////////
// InitNotCriticalWarnings
// --------------------------------------------------------------------------
// Инициализация и активация "Монитора Здоровья"
/////////////////////////////////////////////////////////////////////////////
void InitNotCriticalWarnings()
{
    // --- 1. Подготовка лог-файла (аналогично "Патологоанатому") ---
    char dllPath[MAX_PATH];
    char logDirPath[MAX_PATH];
    extern HMODULE g_hModule; 
    GetModuleFileNameA(g_hModule, dllPath, MAX_PATH);
    PathRemoveFileSpecA(dllPath);
    PathCombineA(logDirPath, dllPath, "text_DLL\\text_DLL_logs");
    CreateDirectoryA(logDirPath, NULL);
    time_t rawtime;
    struct tm timeinfo;
    time(&rawtime);
    localtime_s(&timeinfo, &rawtime);
    char timeBuffer[80];
    strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d_%H-%M-%S", &timeinfo);
    sprintf_s(g_notCriticalLogPath, MAX_PATH, "%s\\log_session_Not_Critical_Warnings_%s.txt", logDirPath, timeBuffer);
    FILE* logFile;
    if (fopen_s(&logFile, g_notCriticalLogPath, "w") == 0)
    {
        fprintf(logFile, "%s\n", CONSOLE_TEXT(
            "=== Angel's Morrowind Engine Non-Critical Warnings Log ===",
            "=== Angel's Morrowind Engine Non-Critical Warnings Log ==="
        ));
        fprintf(logFile, "%s %s\n", CONSOLE_TEXT(
            "Лог создан:",
            "Log created:"
        ), timeBuffer);
        fprintf(logFile, "%s\n", CONSOLE_TEXT(
            "Монитор Здоровья активирован. Перехват сообщений движка...",
            "Health Monitor activated. Intercepting engine messages..."
        ));
        fprintf(logFile, "============================================================\n");
        fclose(logFile);
    }
    // --- 2. АКТИВАЦИЯ ШПИОНОВ (Установка хуков) ---
    // Мы не используем Intercept, а напрямую подменяем указатели функций,
    // которые мы уже нашли в `mw_layout.cpp`. Это элегантно и безопасно.
    // Сохраняем оригинальные адреса
    pOriginal_game_con_printf = game_con_printf;
    pOriginal_game_popup_print = game_popup_print;
    // Подменяем их нашими "шпионами"
    game_con_printf = Angel_ConsolePrintf_Hook;
    game_popup_print = Angel_PopupPrint_Hook;
}
/////////////////////////////////////////////////////////////////////////////