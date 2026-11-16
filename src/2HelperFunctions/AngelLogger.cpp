// src/2HelperFunctions/AngelLogger.cpp - Реализация универциального логгера
#include "stdafx.h"
#include <windows.h>
#include <shlwapi.h> // Для PathRemoveFileSpec
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <vector>
#include <string>
#include "Headers_3EngineHealthMonitorSystem/Core/EventStream.h"
#include "Headers_2HelperFunctions/ErrorUtils.h"
/////////////////////////////////////////////////////////////////////////////
// AngelLogger
// --------------------------------------------------------------------------
// Универсальный логгер (наглядное применение смотрите в файле ByteFiller.cpp)
/////////////////////////////////////////////////////////////////////////////
// Объявление глобальной конфигурации сканера
extern ScannerConfig g_scannerConfig;
// Флаг инициализации EventStream
extern volatile bool g_eventStreamInitialized; 
// Объявляем внешнюю переменную для хранения хэндла нашей DLL
extern HMODULE g_hModule;
// Функция для проверки, относится ли лог к модулям мониторинга
bool IsMonitoringLog(const char* sourceFile) {
    // Определяет, относится ли лог к мониторинговой системе DeepScanner
    const char* monitoringPaths[] = {
        "3EngineHealthMonitorSystem",
        "CoreScanner",
        "EventStream", 
        "FileSystemMonitor",
        "MemoryMonitor",
        "GraphicsMonitor",
        "AudioMonitor",
        "ModelMonitor",
        "TextureMonitor",
        "ScriptMonitor", 
        "PhysicsMonitor",
        "ModConflictAnalyzer",
        "CorrelationEngine",
        "PatternMatcher",
        "TemporalAnalyzer"
    };
    
    for (const char* path : monitoringPaths) {
        if (strstr(sourceFile, path) != nullptr) {
            return true;
        }
    }
    return false;
}

// Ядро логгера
void PRIVATE LogAngel(const char* functionName, const char* sourceFile, int line, const char* format, ...)
{
    // --- ЭТАП 0: ФИЛЬТРАЦИЯ ЛОГОВ МОНИТОРИНГА ---
    // Если это лог из модулей мониторинга и сканер выключен - пропускаем
    if (IsMonitoringLog(sourceFile) && !g_scannerConfig.enableScanner) {
        return;
    }

    // --- ЭТАП 1: ПОДГОТОВКА ДАННЫХ ---
    // Форматируем сообщение в динамический буфер, чтобы не расходовать стек при глубоком сканировании
    // Увеличиваем размер динамического буфера логгера до 16K — может понадобиться при больших списках модов
    std::vector<char> messageBufferVec(16384);
    va_list args;
    va_start(args, format);
    _vsnprintf_s(messageBufferVec.data(), messageBufferVec.size(), _TRUNCATE, format, args);
    va_end(args);
    const char* messageBuffer = messageBufferVec.data();

    time_t rawtime;
    time(&rawtime);

    const char* lastSlash       = strrchr(sourceFile, '\\');
    const char* cleanFileName   = lastSlash ? lastSlash + 1 : sourceFile;

    // --- ЭТАП 2: ОТПРАВКА ДОКЛАДА "ПРОРОКУ" EventStream---
    // Мы создаём "пакет" с данными и отправляем его в центральную "Летопись".
    // ДОБАВЛЯЕМ ПРОВЕРКУ: отправляем в EventStream только если сканер включен
    if (g_eventStreamInitialized && g_scannerConfig.enableScanner)
    {
        LogEvent event;
        event.timestamp     = static_cast<double>(rawtime);
        event.threadId      = GetCurrentThreadId();
        event.sourceModule  = cleanFileName;
        event.functionName  = functionName;
        event.line          = line;
        event.message       = messageBuffer;

        AddEventToStream(event);
        // Очищаем временный буфер
        SecureZeroMemory(messageBufferVec.data(), messageBufferVec.size());
    }

    // --- ЭТАП 3: ЗАПИСЬ В ЛОКАЛЬНЫЙ ФАЙЛ ---
    // Этот шаг остаётся, чтобы у каждого модуля был свой собственный,
    // легко читаемый журнал для быстрой отладки.
    // НО: при выключенном мониторе, для модулей мониторинга файлы создаваться не будут из-за фильтрации на этапе 0
    char dllPath[MAX_PATH];
    char logDirPath[MAX_PATH];
    const char* finalMessage = messageBuffer;
    const size_t kMaxConsoleLen = 4096;
    std::string truncatedForConsole;
    if (strlen(finalMessage) > kMaxConsoleLen) {
        truncatedForConsole.assign(finalMessage, kMaxConsoleLen - 16);
        truncatedForConsole += " ...(truncated)";
    } else {
        truncatedForConsole = finalMessage;
    }

    GetModuleFileNameA(g_hModule, dllPath, MAX_PATH);
    PathRemoveFileSpecA(dllPath);
    PathCombineA(logDirPath, dllPath, "text_DLL");
    CreateDirectoryA(logDirPath, NULL);
    PathCombineA(logDirPath, logDirPath, "text_DLL_logs");
    CreateDirectoryA(logDirPath, NULL);
    char finalLogPath[MAX_PATH];
    char dotReplacedName[MAX_PATH];
    strcpy_s(dotReplacedName, MAX_PATH, cleanFileName);
    char* dot = strrchr(dotReplacedName, '.');
    if (dot) { *dot = '_'; }
    sprintf_s(finalLogPath, MAX_PATH, "%s\\log_%s.txt", logDirPath, dotReplacedName);
    FILE* logFile = NULL;
    if (fopen_s(&logFile, finalLogPath, "a") == 0)
    {
        struct tm timeinfo;
        localtime_s(&timeinfo, &rawtime);
        char timeBuffer[80];
        strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
        fprintf(logFile, "[%s] [Thread: %lu] [%s:%d] %s\n", timeBuffer, GetCurrentThreadId(), functionName, line, finalMessage);
        fflush(logFile);
        fclose(logFile);
    }

    // Выводим сокращённую версию в буфер отладки Windows
    OutputDebugStringA(truncatedForConsole.c_str());

    // Очистка дополнительная (на всякий случай)
    SecureZeroMemory(messageBufferVec.data(), messageBufferVec.size());
}
/////////////////////////////////////////////////////////////////////////////