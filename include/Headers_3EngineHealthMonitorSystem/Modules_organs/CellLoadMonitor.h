// include/Headers_3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.h
#pragma once

// Функция для инициализации и активации Монитора Загрузки Клеток
void InitCellLoadMonitor();

// Функция для корректного отключения Монитора Загрузки Клеток
void ShutdownCellLoadMonitor();

// Геттеры атомарных счётчиков для анализаторов (MemoryLeakAnalyzer).
long CellLoadMonitor_GetChangeCount();
long CellLoadMonitor_Get3dLoadCount();
long CellLoadMonitor_GetAllTransitionCount();
/////////////////////////////////////////////////////////////////////////////
