#ifndef MGE_FOOTPRINT_MONITOR_H
#define MGE_FOOTPRINT_MONITOR_H

// HealthEngine3 G.4 шаг 4: слепа€ зона ЂMGE d3d8 обЄрткаї.
// ќбнаружение MGE XE (shim d3d8.dll) + DXVK (d3d9.dll) и чтение
// собственного лога MGE (mgeXE.log) Ч отпечаток пам€ти дальнего ландшафта.
void InitMgeFootprintMonitor();
void ShutdownMgeFootprintMonitor();

#endif
