// include/Headers_3EngineHealthMonitorSystem/Modules_analysis_and_diagnostics/CrashDumpSystem.h
#pragma once

// Функция для инициализации и активации Системы Аварийных Дампов
void InitCrashDumpSystem();

// Ловушка тихого выхода (HealthEngine3 G.3): хуки ExitProcess/TerminateProcess/
// msvcrt!exit/_exit. Вызывается в КОНЦЕ InitCoreScanner, ПОСЛЕ MinHook.
void InstallSilentExitTrap();
/////////////////////////////////////////////////////////////////////////////
