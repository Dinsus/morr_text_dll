// include/Headers_3EngineHealthMonitorSystem/Core/EventStream.h
#pragma once
#include <windows.h>

// --- Фаза 1.5: ринг-буфер событий + consumer-поток ---
// События хранятся в фиксированных массивах: вставка (AddEventToStream)
// не выделяет память и не зовёт CRT - безопасна даже из горячих путей.
// Consumer-поток снимает события и пишет их батчами в text_DLL\eventstream\.

#define EVENT_RING_CAPACITY 8192  // слотов (степень двойки; индекс по маске)
#define EVENT_RING_MASK     8191
#define EVENT_NAME_MAX      96    // sourceModule / functionName
#define EVENT_TEXT_MAX      256   // текст сообщения

// Структура для описания одного события. Это - "кирпичик" нашей летописи.
// (Фаза 1.5: std::string заменён на фиксированные массивы - push без аллокаций.)
struct LogEvent {
    double timestamp;              // секунды от GetTickCount64 (без CRT)
    unsigned long threadId;
    int line;
    char sourceModule[EVENT_NAME_MAX];
    char functionName[EVENT_NAME_MAX];
    char message[EVENT_TEXT_MAX];
};

// Функция для инициализации "Хранителя Летописи" (ринг + consumer-поток)
void InitEventStream();

// Функция, которая добавляет новое событие в "летопись"
void AddEventToStream(const LogEvent& event);

// Функция, которая корректно завершает работу "Хранителя Летописи"
// (остановка потока + финальный сброс буфера в eventstream_<ts>.log)
void ShutdownEventStream();

// --- Фаза 3: публичное чтение для аналитиков (PatternMatcher и др.) ---
// Возвращает монотонный счётчик записей (можно использовать как курсор).
long GetEventCount();

// Копирует события с индекса sinceIndex (не старше EVENT_RING_CAPACITY)
// в out (максимум maxOut), НЕ трогая курсор потребителя. Возвращает число
// скопированных. Вызывающий продолжает с sinceIndex + count.
int SnapshotEventsSince(long sinceIndex, LogEvent* out, int maxOut);

// Флаг, указывающий что EventStream инициализирован и готов принимать события
extern volatile bool g_eventStreamInitialized;
/////////////////////////////////////////////////////////////////////////////
