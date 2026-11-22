#pragma once
// SaveLoadMonitor: мониторинг сохранения/загрузки игры (HealthEngine3 G.3).
// Перенос Load-части из MemoryMonitor по решению пользователя 21.11.2026.

void InitSaveLoadMonitor();
void ShutdownSaveLoadMonitor();
long SaveLoadMonitor_IsLoadInProgress(void);
