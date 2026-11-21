// include/Headers_3EngineHealthMonitorSystem/Modules_organs/TextureMonitor.h
#pragma once

// Функция для инициализации и активации Монитора Текстур
void InitTextureMonitor();

// Функция для корректного отключения Монитора Текстур
void ShutdownTextureMonitor();

// Геттеры атомарных счётчиков для анализаторов (MemoryLeakAnalyzer).
long TextureMonitor_GetLoadRequests();
long TextureMonitor_GetReleased();
/////////////////////////////////////////////////////////////////////////////