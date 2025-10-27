// include/Headers_3EngineHealthMonitorSystem/Core/EventStream.h
#pragma once
#include <string>
#include <vector>

// Структура для описания одного события. Это - "кирпичик" нашей памяти.
struct LogEvent {
    double timestamp;
    unsigned long threadId;
    std::string sourceModule;
    std::string functionName;
    int line;
    std::string message;
};

// Функция для инициализации "Хранителя Летописи" (создаёт замок)
void InitEventStream();

// Функция, которая добавляет новое событие в "летопись"
void AddEventToStream(const LogEvent& event);

// Функция, которая корректно завершает работу "Хранителя Летописи" (освобождает ресурсы)
void ShutdownEventStream();

// Внешние переменные для доступа к "летописи" и её "стражу"
extern std::vector<LogEvent> g_eventStream;
extern CRITICAL_SECTION g_eventStreamLock;
/////////////////////////////////////////////////////////////////////////////