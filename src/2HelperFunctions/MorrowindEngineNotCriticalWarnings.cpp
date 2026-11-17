// src/2HelperFunctions/MorrowindEngineNotCriticalWarnings.cpp - Реализация Монитора Здоровья
#include "stdafx.h"
#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>
#include <time.h>
#include <vector>
#include <string>
#include "Headers_2HelperFunctions/AngelLogger.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
#include "Headers_2HelperFunctions/AngelLogger.h"
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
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

    // Фаза 5.3: буферизованная запись через общую очередь логгера (без fopen
    // на каждое сообщение - дефект 3) + событие в EventStream для аналитиков.
    if (g_notCriticalLogPath[0] != 0)
    {
        time_t rawtime;
        struct tm timeinfo;
        time(&rawtime);
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        char line[4200];
        sprintf_s(line, sizeof(line), "[%s] [Источник: Игровая консоль] %s", timeBuffer, messageBuffer);
        AngelLogRaw(g_notCriticalLogPath, line);
    }
    if (g_eventStreamInitialized)
    {
        LogEvent ev;
        ev.timestamp = static_cast<double>(GetTickCount64()) / 1000.0;
        ev.threadId = GetCurrentThreadId();
        ev.line = 0;
        _snprintf_s(ev.sourceModule, sizeof(ev.sourceModule), _TRUNCATE, "%s", "NotCriticalWarnings");
        _snprintf_s(ev.functionName, sizeof(ev.functionName), _TRUNCATE, "%s", "ConsolePrintf");
        _snprintf_s(ev.message, sizeof(ev.message), _TRUNCATE, "%s", messageBuffer);
        AddEventToStream(ev);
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
}/////////////////////////////////////////////////////////////////////////////
// Angel_PopupPrint_Hook
// --------------------------------------------------------------------------
// НАШ ШПИОН, который перехватывает ВСЕ всплывающие сообщения (MessageBox).
/////////////////////////////////////////////////////////////////////////////
static void Angel_PopupPrint_Hook(char* message, DWORD arg1, DWORD arg2)
{
    // --- 1. Буферизованная запись в наш лог (Фаза 5.3) + событие EventStream ---
    if (g_notCriticalLogPath[0] != 0)
    {
        time_t rawtime;
        struct tm timeinfo;
        time(&rawtime);
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        char line[4200];
        sprintf_s(line, sizeof(line), "[%s] [Источник: Всплывающее сообщение] %s", timeBuffer, message);
        AngelLogRaw(g_notCriticalLogPath, line);
    }
    if (g_eventStreamInitialized)
    {
        LogEvent ev;
        ev.timestamp = static_cast<double>(GetTickCount64()) / 1000.0;
        ev.threadId = GetCurrentThreadId();
        ev.line = 0;
        _snprintf_s(ev.sourceModule, sizeof(ev.sourceModule), _TRUNCATE, "%s", "NotCriticalWarnings");
        _snprintf_s(ev.functionName, sizeof(ev.functionName), _TRUNCATE, "%s", "PopupPrint");
        _snprintf_s(ev.message, sizeof(ev.message), _TRUNCATE, "%s", message);
        AddEventToStream(ev);
    }

    // --- 2. ВЫЗЫВАЕМ ОРИГИНАЛЬНУЮ ФУНКЦИЮ ---
    // Сообщение всё равно появится на экране, как и задумано игрой.
    if (pOriginal_game_popup_print) {
        pOriginal_game_popup_print(message, arg1, arg2);
    }
}/////////////////////////////////////////////////////////////////////////////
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
        fprintf(logFile, "=== Angel's Morrowind Engine Non-Critical Warnings Log ===\n");
        fprintf(logFile, "Лог создан: %s\n", timeBuffer);
        fprintf(logFile, "Монитор Здоровья активирован. Перехват сообщений движка...\n");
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