// src/2HelperFunctions/AngelLogger.cpp - Реализация универциального логгера

#include "stdafx.h"

#include <windows.h>

#include <shlwapi.h> // Для PathRemoveFileSpec

#include <stdio.h>

#include <stdarg.h>

#include <time.h>

#include <vector>

#include <string>

#include <map>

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



/////////////////////////////////////////////////////////////////////////////

// Буферизованный писатель (Фаза 1.1 HealthEngine)

// --------------------------------------------------------------------------

// Раньше КАЖДАЯ строка лога открывала файл, писала и закрывала

// (fopen_s + fprintf + fflush + fclose на каждый вызов) - это сильно

// тормозило горячие пути (хуки CreateFileA/VirtualAlloc и т.п.),

// а из-за обнуления буфера сообщений терялся сам текст (дефект 8).

// Теперь сообщения копятся в общей очереди и выписываются пакетом:

//  - при накоплении kLogFlushThreshold строк,

//  - по таймеру (kLogFlushIntervalMs),

//  - принудительно: FlushAngelLogs() (выгрузка DLL, краш-обработчик).

// Схема: одна блокировка, обмен (swap) очереди, запись вне блокировки -

// горячий путь только кладёт строку в вектор под критической секцией.

/////////////////////////////////////////////////////////////////////////////

static const size_t kLogFlushThreshold  = 16;    // строк до принудительной выписки

static const DWORD  kLogFlushIntervalMs = 2000;  // период выписки по таймеру (мс)



// Готовая к записи строка: куда писать и что писать (без перевода строки)

struct PendingLogLine

{

    std::string filePath;

    std::string line;

};



static CRITICAL_SECTION g_logQueueLock;      // защищает очередь и g_lastLogFlush

static volatile LONG  g_logQueueInitState = 0; // 0=нет, 1=инициализируется, 2=готов

static std::vector<PendingLogLine> g_pendingLogLines;

static DWORD g_lastLogFlush = 0;             // GetTickCount() последней выписки



// Ленивая инициализация очереди. Первый вызов LogAngel может случиться

// ещё ДО InitCoreScanner, поэтому полагаться на него нельзя.

static void EnsureLogQueueReady()

{

    if (g_logQueueInitState == 2)

    {

        return;

    }

    if (InterlockedCompareExchange(&g_logQueueInitState, 1, 0) == 0)

    {

        // Мы - первый поток: создаём замок и резервируем место.

        InitializeCriticalSection(&g_logQueueLock);

        g_pendingLogLines.reserve(64);

        g_lastLogFlush = GetTickCount();

        InterlockedExchange(&g_logQueueInitState, 2);

    }

    else

    {

        // Кто-то уже инициализирует - подождём готовности.

        while (g_logQueueInitState != 2)

        {

            Sleep(0);

        }

    }

}



// Дописывает одну строку в файл. Используется ТОЛЬКО в момент выписки,

// НЕ в горячем пути логирования.

static void WriteLogLineToFile(const char* filePath, const char* line)

{

    FILE* logFile = NULL;

    if (fopen_s(&logFile, filePath, "a") == 0)

    {

        fprintf(logFile, "%s\n", line);

        fclose(logFile);

    }

}



// Выписывает накопленные строки.

// crashSafe=true: режим краш-обработчика - без аллокаций кучи и без вечного

// ожидания чужого замка (TryEnterCriticalSection), чтобы не зависнуть в

// момент аварии; строки пишутся по одной.

void FlushAngelLogs(bool crashSafe)

{

    EnsureLogQueueReady();



    std::vector<PendingLogLine> batch;

    if (crashSafe)

    {

        if (TryEnterCriticalSection(&g_logQueueLock) == 0)

        {

            return; // замок у другого (возможно, упавшего) потока - не рискуем

        }

    }

    else

    {

        EnterCriticalSection(&g_logQueueLock);

    }

    g_pendingLogLines.swap(batch);

    g_lastLogFlush = GetTickCount();

    LeaveCriticalSection(&g_logQueueLock);



    if (batch.empty())

    {

        return;

    }



    if (crashSafe)

    {

        // Минимум действий: каждая строка - отдельный fopen/fclose,

        // зато ни одной аллокации кучи.

        for (size_t i = 0; i < batch.size(); ++i)

        {

            WriteLogLineToFile(batch[i].filePath.c_str(), batch[i].line.c_str());

        }

    }

    else

    {

        // Группируем строки по файлам: один fopen на файл на выписку.

        std::map<std::string, std::vector<std::string> > byFile;

        for (size_t i = 0; i < batch.size(); ++i)

        {

            byFile[batch[i].filePath].push_back(batch[i].line);

        }

        for (std::map<std::string, std::vector<std::string> >::iterator it = byFile.begin();

             it != byFile.end(); ++it)

        {

            FILE* logFile = NULL;

            if (fopen_s(&logFile, it->first.c_str(), "a") == 0)

            {

                const std::vector<std::string>& lines = it->second;

                for (size_t i = 0; i < lines.size(); ++i)

                {

                    fprintf(logFile, "%s\n", lines[i].c_str());

                }

                fclose(logFile);

            }

        }

    }

}



// Кладёт строку в очередь и, если накопилось достаточно или подошло время,

// запускает выписку (уже вне блокировки).

static void QueueLogLine(const char* filePath, const char* line)

{

    EnsureLogQueueReady();



    bool needFlush = false;

    EnterCriticalSection(&g_logQueueLock);

    PendingLogLine entry;

    entry.filePath = filePath;

    entry.line     = line;

    g_pendingLogLines.push_back(entry);

    if (g_pendingLogLines.size() >= kLogFlushThreshold ||

        (GetTickCount() - g_lastLogFlush) >= kLogFlushIntervalMs)

    {

        needFlush = true;

    }

    LeaveCriticalSection(&g_logQueueLock);



    if (needFlush)

    {

        FlushAngelLogs(false);

    }

}



// v1.1e: МАСТЕР-КЛЮЧ ТИШИНЫ [General] Logging (default 1).
// 0 = полная тишина: ни одна строка НЕ пишется и папка
// text_DLL\text_DLL_logs\ не создаётся вовсе. Читается один раз (ленивый кэш),
// GetPrivateProfileInt в горячем пути не вызывается.
static bool LoggingEnabled()
{
    static int s_loggingEnabled = -1; // -1 = ещё не читали
    if (s_loggingEnabled < 0)
    {
        s_loggingEnabled = GetPrivateProfileInt("General", "Logging", 1, ".\\Angel.ini") != 0;
    }
    return s_loggingEnabled != 0;
}
// Публичная запись произвольной строки в файл через общую очередь (Фаза 5.3:
// NotCriticalWarnings пишет в свой лог через ту же буферизацию, без fopen на
// каждое сообщение).
void AngelLogRaw(const char* filePath, const char* line)
{
    if (filePath == NULL || line == NULL) return;
    if (!LoggingEnabled()) return; // v1.1e: мастер-ключ тишины
    QueueLogLine(filePath, line);
}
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

    // --- ЭТАП 0: МАСТЕР-КЛЮЧ ТИШИНЫ (v1.1e) ---

    // [General] Logging=0 гасит ВСЁ: и мониторные, и обычные логи.

    if (!LoggingEnabled()) {

        return;

    }



    // --- ЭТАП 0.5: ФИЛЬТРАЦИЯ ЛОГОВ МОНИТОРИНГА ---

    // Если это лог из модулей мониторинга и сканер выключен - пропускаем

    if (IsMonitoringLog(sourceFile) && !g_scannerConfig.enableScanner) {

        return;

    }



    // --- ЭТАП 1: ПОДГОТОВКА ДАННЫХ ---

    // Фаза 1.6: стековый буфер вместо vector-аллокации на каждый вызов.

    // (Горячий путь: хуки мониторов зовут логгер тысячами строк - лишняя

    // аллокация кучи на строку сдвигала карту кучи игры.)

    char messageBuffer[4096];

    va_list args;

    va_start(args, format);

    _vsnprintf_s(messageBuffer, sizeof(messageBuffer), _TRUNCATE, format, args);

    va_end(args);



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

        // Фаза 1.5: заполняем фиксированные массивы (без std::string-копий).

        event.timestamp     = static_cast<double>(GetTickCount64()) / 1000.0;

        event.threadId      = GetCurrentThreadId();

        event.line          = line;

        _snprintf_s(event.sourceModule, EVENT_NAME_MAX, _TRUNCATE, "%s", cleanFileName);

        _snprintf_s(event.functionName, EVENT_NAME_MAX, _TRUNCATE, "%s", functionName);

        _snprintf_s(event.message, EVENT_TEXT_MAX, _TRUNCATE, "%s", messageBuffer);



        AddEventToStream(event);

        // ВАЖНО (дефект 8): буфер сообщения здесь НЕ обнуляем -

        // он нужен этапу 3 для записи в локальный файл.

    }



    // --- ЭТАП 3: ЗАПИСЬ В ЛОКАЛЬНЫЙ ФАЙЛ (БУФЕРИЗОВАННАЯ, Фаза 1.1) ---

    // Этот шаг остаётся, чтобы у каждого модуля был свой собственный,

    // легко читаемый журнал для быстрой отладки.

    // НО: при выключенном мониторе, для модулей мониторинга файлы создаваться не будут из-за фильтрации на этапе 0

    // Строка кладётся в общую очередь и выписывается пакетом (порог/таймер/FlushAngelLogs).

    char dllPath[MAX_PATH];

    char logDirPath[MAX_PATH];

    const char* finalMessage = messageBuffer;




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



    struct tm timeinfo;

    localtime_s(&timeinfo, &rawtime);

    char timeBuffer[80];

    strftime(timeBuffer, sizeof(timeBuffer), "%Y-%m-%d %H:%M:%S", &timeinfo);

    char head[160];

    sprintf_s(head, sizeof(head), "[%s] [Thread: %lu] [%s:%d] ", timeBuffer, GetCurrentThreadId(), functionName, line);

    // Фаза 1.6: стековый буфер вместо std::string-аллокации.

    char formattedLine[4096 + 160];

    sprintf_s(formattedLine, sizeof(formattedLine), "%s%s", head, finalMessage);

    QueueLogLine(finalLogPath, formattedLine);



    // 4.4d: OutputDebugStringA УДАЛЁН ИЗ ГОРЯЧЕГО ПУТИ - внутри себя он вызывает
    // RaiseException(0x40010006 = DBG_PRINTEXCEPTION_C); без отладчика это исключение
    // убивает процесс (дамп 25344: Detour_ScriptInterp -> LogAngel -> OutputDebugStringA -> RaiseException).
}

/////////////////////////////////////////////////////////////////////////////

