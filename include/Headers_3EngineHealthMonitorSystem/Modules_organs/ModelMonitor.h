// include/Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h
#pragma once

// Функция для инициализации и активации Монитора Моделей
void InitModelMonitor();

// Функция для корректного отключения Монитора Моделей
void ShutdownModelMonitor();

// G.5: LRU-выселение вечного кэша моделей (зовётся из CellLoadMonitor
// после смены ВНЕШНЕЙ клетки; no-op если angel.ini ModelCacheEvict=0).
void ModelMonitor_EvictLRU();
/////////////////////////////////////////////////////////////////////////////