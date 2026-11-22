// include/Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h
#pragma once

// Функция для инициализации и активации Монитора Памяти
void InitMemoryMonitor();

// Функция для корректного отключения Монитора Памяти
void ShutdownMemoryMonitor();

// G.5: снять запрос сторожа на внутриигровой попап (атомарно, зовёт ScriptMonitor).
long MemoryMonitor_ConsumeWatchdogPending(void);

// G.5: снять запрос сторожа на внутриигровой попап (атомарно, зовёт ScriptMonitor).
long MemoryMonitor_ConsumeWatchdogPending(void);
/////////////////////////////////////////////////////////////////////////////