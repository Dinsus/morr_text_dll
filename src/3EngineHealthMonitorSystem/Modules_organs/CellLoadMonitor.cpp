// src/3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/CellLoadMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ModelMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.h"
#include "MinHook.h"
#include <intrin.h>

// Фаза G.3 (HealthEngine3.md §5.12): МОНИТОР ЗАГРУЗКИ КЛЕТОК.
//
// Что мониторим:
//   1. ИМЯ КЛЕТКИ — через виртуальный getName (vtable-слот +32) самого объекта клетки:
//      interior: 1 аргумент  (getName(cell));
//      exterior: 3 аргумента (getName(cell, cell[9], cell[10])) — клетка+36/+40.
//      Тип клетки: байт клетки+24 бит 1 = interior. Имя вызываем ПОД __try + IsBadReadPtr.
//      ВНИМАНИЕ: у interior-клеток поля +36/+40 — НЕ координаты (там мусор) — cx/cy = 0.
//   2. ВРЕМЯ ЗАГРУЗКИ — QPC вокруг оригинала (главный поток и фоновый стример).
//   3. РАЗМЕР — число референсов клетки (два IteratedList на клетке+48 и клетке+64,
//      на +4 от них лежит голова списка, а не счётчик — читаем *(cell+off+4) и идём
//      по node+32 (как sub_420FB0); смещения подтверждены в IDA только для 1.6 —
//      на 1.2/1.3 «?»).
//   4. СЧЁТЧИК НЕВЫГРУЖЕННЫХ КЛЕТОК — реестр по ИМЕНИ клетки; на shutdown список живых
//      клеток + ТОП-10 по входам и по загрузкам 3D + счётчик переиспользований адресов.
//
// ОТКРЫТИЕ ТЕСТА 21.11.2026 (стенд M): объекты клеток движок ПЕРЕСОЗДАЁТ, адреса
// переиспользуются (29 загрузок 3D легли в 8 адресов-слотов). Поэтому реестр ключуется
// ПО ИМЕНИ (+координаты+тип), а переиспользование адреса считаем отдельным счётчиком.
//
// ДВА ХУКА:
//   A. СМЕНА АКТИВНОЙ КЛЕТКИ (переход игрока; главный поток):
//        M  sub_4837A0 RVA 0x837A0 | MT sub_484800 RVA 0x84800 | MB sub_489050 RVA 0x89050
//        Прототип: int __thiscall(мир* this, int новаяКлетка, float* позиция).
//        this = глобальный мир (M 0x7B67A0 / MT 0x7BCE20 / MB 0x7C67E0);
//        активная клетка this[43], после смены this[40]=cellX, this[41]=cellY.
//        На 1.2 при входе в интерьер this[43] на входе = 0 (старая клетка уже обнулена).
//   B. ЗАГРУЗКА 3D КЛЕТКИ (все потоки: стример, смена клетки, загрузка сейва):
//        M  sub_4DB330 RVA 0xDB330 | MT sub_4DD4F0 RVA 0xDD4F0 | MB sub_4E2330 RVA 0xE2330
//        Прототип: int __thiscall(клетка* this).
//        Кэш 3D-узла: this+44 (1.6, байт 0xB0) / this+11 (1.2/1.3, байт 0x2C).
//        Если кэш на входе НЕ пуст — движок просто возвращает готовый узел,
//        мы такое НЕ логируем (только счётчик повторных вызовов).
//
// Источники загрузки 3D (карта call-сайтов, RVA call-инструкций):
//   смена клетки:  M 0x83A1E/0x83BAD | MT 0x84AE6/0x84C81 | MB 0x89336/0x894D1
//   фоновый стример: M 0x8A642 | MT 0x8B732 | MB 0x8FED2
//   загрузка сейва: M 0xBE663 | MT 0xC02B3 | MB 0xC4BCD
//
// AngelLogger потокобезопасен (критсекция) — логирование из стримера допустимо.
// Адрес возврата берём ПЕРВЫМ действием детура (до вызова оригинала), иначе
// получим адрес внутри нашего же детура (урок теста 21.11.2026).

// Сигнатура смены активной клетки (24 байта, начало функции, per-версия):
static const unsigned char kCellChangeSigM[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0xA1, 0xA0, 0x67, 0x7B,
    0x00, 0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x88, 0xF0, 0xB4, 0x00,
    0x00, 0x33, 0xDB, 0x3B
};
static const unsigned char kCellChangeSigMT[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x53, 0x56, 0x57, 0x8B,
    0x3D, 0x20, 0xCE, 0x7B, 0x00, 0x8D, 0x97, 0xF0, 0xB4, 0x00,
    0x00, 0x8B, 0xF1, 0x8B
};
// 1.4.1313 (мир 0x7BE120, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kCellChangeSigMT14[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x53, 0x56, 0x57, 0x8B,
    0x3D, 0x20, 0xE1, 0x7B, 0x00, 0x8D, 0x97, 0xF0, 0xB4, 0x00,
    0x00, 0x8B, 0xF1, 0x8B
};
static const unsigned char kCellChangeSigMB[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18, 0x53, 0x56, 0x57, 0x8B,
    0x3D, 0xE0, 0x67, 0x7C, 0x00, 0x8D, 0x97, 0xF0, 0xB4, 0x00,
    0x00, 0x8B, 0xF1, 0x8B
};

// Сигнатура загрузки 3D клетки (24 байта, per-версия; тело одинаковое):
static const unsigned char kCell3dSigM[24] = {
    0x6A, 0xFF, 0x68, 0xBB, 0x74, 0x71, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x51, 0x56, 0x8B
};
static const unsigned char kCell3dSigMT[24] = {
    0x6A, 0xFF, 0x68, 0xBB, 0x3D, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x51, 0x56, 0x8B
};
// 1.4.1313 (SEH 0x726C3B, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kCell3dSigMT14[24] = {
    0x6A, 0xFF, 0x68, 0x3B, 0x6C, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x51, 0x56, 0x8B
};
static const unsigned char kCell3dSigMB[24] = {
    0x6A, 0xFF, 0x68, 0x2B, 0xD2, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x51, 0x56, 0x8B
};

// Сигнатура смены ВНЕШНЕЙ активной клетки (24 байта, per-версия; телепорт по экстерьерам).
static const unsigned char kCellChangeExtSigM[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0x8B, 0x45, 0x08, 0x56,
    0x57, 0x50, 0x8B, 0xF1, 0x6A, 0x02, 0xE8, 0x5B, 0x5D, 0x00,
    0x00, 0xA1, 0xA0, 0x67
};
static const unsigned char kCellChangeExtSigMT[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0x8B, 0x45, 0x08, 0x56,
    0x57, 0x50, 0x8B, 0xF1, 0x6A, 0x02, 0xE8, 0x7B, 0x5D, 0x00,
    0x00, 0xA1, 0x20, 0xCE
};
// 1.4.1313 (мир 0x7BE120; хвост imm A1 20 CE -> A1 20 E1 И смещение вызова E8 7B 5D -> E8 FB 5D, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kCellChangeExtSigMT14[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0x8B, 0x45, 0x08, 0x56,
    0x57, 0x50, 0x8B, 0xF1, 0x6A, 0x02, 0xE8, 0xFB, 0x5D, 0x00,
    0x00, 0xA1, 0x20, 0xE1
};
static const unsigned char kCellChangeExtSigMB[24] = {
    0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0x8B, 0x45, 0x08, 0x56,
    0x57, 0x50, 0x8B, 0xF1, 0x6A, 0x02, 0xE8, 0xFB, 0x5D, 0x00,
    0x00, 0xA1, 0xE0, 0x67
};

// Сигнатура УНИВЕРСАЛЬНОГО переноса игрока (24 байта, начало функции, per-версия;
// развилка интерьер>хук A / экстерьер>хук A2 находится ВНУТРИ неё,
// docs/CellTransitionHookPlan.md §2.4, снято дампом и проверено на уникальность).
static const unsigned char kCellTransitionSigM[24] = {
    0x83, 0xEC, 0x7C, 0xA1, 0x9C, 0x67, 0x7B, 0x00, 0x8B, 0x48,
    0x5C, 0x56, 0xE8, 0xCF, 0xE4, 0x0F, 0x00, 0x8B, 0x0D, 0x9C,
    0x67, 0x7B, 0x00, 0xE8
};
static const unsigned char kCellTransitionSigMT[24] = {
    0x83, 0xEC, 0x7C, 0xA1, 0x1C, 0xCE, 0x7B, 0x00, 0x8B, 0x48,
    0x5C, 0x56, 0xE8, 0x6F, 0x3D, 0x10, 0x00, 0x8B, 0x0D, 0x1C,
    0xCE, 0x7B, 0x00, 0xE8
};
// 1.4.1313 (мир 0x7BE120, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kCellTransitionSigMT14[24] = {
    0x83, 0xEC, 0x7C, 0xA1, 0x1C, 0xE1, 0x7B, 0x00, 0x8B, 0x48,
    0x5C, 0x56, 0xE8, 0xFF, 0x44, 0x10, 0x00, 0x8B, 0x0D, 0x1C,
    0xE1, 0x7B, 0x00, 0xE8
};
static const unsigned char kCellTransitionSigMB[24] = {
    0x83, 0xEC, 0x7C, 0x8B, 0x0D, 0xDC, 0x67, 0x7C, 0x00, 0x56,
    0x6A, 0x01, 0xE8, 0xEF, 0x48, 0xFB, 0xFF, 0xA1, 0xDC, 0x67,
    0x7C, 0x00, 0x8B, 0x48
};

// Сигнатуры ДВЕРНОГО переноса (хук D, 24 байта, SEH-пролог): активация дверей
// идёт мимо C — из скрипт-тика и AI напрямую в D, который внутри зовёт A/A2.
static const unsigned char kDoorTransferSigM[24] = {
    0x6A, 0xFF, 0x68, 0x5E, 0x56, 0x71, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x81, 0xEC, 0x4C
};
static const unsigned char kDoorTransferSigMT[24] = {
    0x6A, 0xFF, 0x68, 0x2E, 0x1F, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x81, 0xEC, 0x4C
};
static const unsigned char kDoorTransferSigMT14[24] = {
    0x6A, 0xFF, 0x68, 0xAE, 0x4D, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x81, 0xEC, 0x4C
};
static const unsigned char kDoorTransferSigMB[24] = {
    0x6A, 0xFF, 0x68, 0x7E, 0xB3, 0x72, 0x00, 0x64, 0xA1, 0x00,
    0x00, 0x00, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00, 0x00, 0x00,
    0x00, 0x81, 0xEC, 0x4C
};

// Сигнатуры ПЕРЕНОСА-БЛИЗНЕЦА (хук E, 24 байта): тот же перенос игрока, но с
// PPL-предзагрузкой. Движок выбирает его при >1 ядра (fast travel, скриптовые
// телепорты) — на многоядерных машинах C для этих путей НЕ вызывается.
static const unsigned char kTwinTransferSigM[24] = {
    0xA1, 0x9C, 0x67, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC,
    0x84, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0x69,
    0xE9, 0x0F, 0x00, 0x8B
};
static const unsigned char kTwinTransferSigMT[24] = {
    0xA1, 0x1C, 0xCE, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC,
    0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0x99,
    0x42, 0x10, 0x00, 0x8B
};
static const unsigned char kTwinTransferSigMT14[24] = {
    0xA1, 0x1C, 0xE1, 0x7B, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC,
    0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0x29,
    0x4A, 0x10, 0x00, 0x8B
};
static const unsigned char kTwinTransferSigMB[24] = {
    0xA1, 0xDC, 0x67, 0x7C, 0x00, 0x8B, 0x48, 0x5C, 0x81, 0xEC,
    0x90, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0xE8, 0xD9,
    0x6F, 0x10, 0x00, 0x8B
};

// ---------------------------------------------------------------------------
// Раскладка по версиям.
// ---------------------------------------------------------------------------
struct CellLoadLayout
{
    DWORD changeRva;            // хук A: смена активной клетки
    DWORD changeSigLen;         // 24
    const unsigned char* changeSig;
    DWORD cell3dRva;            // хук B: загрузка 3D клетки
    DWORD cell3dSigLen;         // 24
    const unsigned char* cell3dSig;
    DWORD changeExtRva;         // хук A2: смена ВНЕШНЕЙ активной клетки (телепорт по экстерьерам)
    DWORD changeExtSigLen;      // 24
    const unsigned char* changeExtSig;
    DWORD transitionRva;        // хук C: универсальный перенос игрока (развилка A/A2 внутри)
    DWORD transitionSigLen;     // 24
    const unsigned char* transitionSig;
    DWORD worldDwordRva;        // RVA глобала world (активная клетка = *(world) + 0xAC)
    DWORD doorTransferRva;      // хук D: дверной перенос (скрипт-тик/AI, мимо C)
    DWORD doorTransferSigLen;   // 24
    const unsigned char* doorTransferSig;
    DWORD twinTransferRva;      // хук E: перенос-близнец C (PPL, >1 ядра)
    DWORD twinTransferSigLen;   // 24
    const unsigned char* twinTransferSig;
    DWORD cacheDwordOff;        // кэш 3D-узла в клетке (dword-индекс: 11 = байт 0x2C, 44 = байт 0xB0)
    DWORD refsOff1;             // байт-смещение первого реф-листа клетки (0 = неизвестно)
    DWORD refsOff2;             // байт-смещение второго реф-листа клетки (0 = неизвестно)
};

static const CellLoadLayout kLayoutM = {
    0x837A0, 24, kCellChangeSigM,
    0xDB330, 24, kCell3dSigM,
    0x83EC0, 24, kCellChangeExtSigM,
    0x58B90, 24, kCellTransitionSigM,
    0x3B67A0,
    0x87600, 24, kDoorTransferSigM,
    0x586F0, 24, kTwinTransferSigM,
    11, 0, 0
};
static const CellLoadLayout kLayoutMT = {
    0x84800, 24, kCellChangeSigMT,
    0xDD4F0, 24, kCell3dSigMT,
    0x84F90, 24, kCellChangeExtSigMT,
    0x58F20, 24, kCellTransitionSigMT,
    0x3BCE20,
    0x886E0, 24, kDoorTransferSigMT,
    0x589F0, 24, kTwinTransferSigMT,
    11, 0, 0
};
// 1.4.1313 (docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const CellLoadLayout kLayoutMT14 = {
    0x86B60, 24, kCellChangeSigMT14,
    0xDFA10, 24, kCell3dSigMT14,
    0x872F0, 24, kCellChangeExtSigMT14,
    0x5B150, 24, kCellTransitionSigMT14,
    0x3BE120,
    0x8AAA0, 24, kDoorTransferSigMT14,
    0x5AC20, 24, kTwinTransferSigMT14,
    11, 0, 0
};
static const CellLoadLayout kLayoutMB = {
    0x89050, 24, kCellChangeSigMB,
    0xE2330, 24, kCell3dSigMB,
    0x897E0, 24, kCellChangeExtSigMB,
    0x5CEF0, 24, kCellTransitionSigMB,
    0x3C67E0,
    0x8CFB0, 24, kDoorTransferSigMB,
    0x5C9B0, 24, kTwinTransferSigMB,
    44, 48, 64
};

static CellLoadLayout g_layout;

// Прототипы-эмуляция thiscall (fastcall: ecx, edx, стек).
typedef int(__fastcall* CELL_CHANGE_T)(void* self, void* edxUnused, int newCell, float* pos);
typedef int(__fastcall* CELL_3D_T)(void* self, void* edxUnused);
static CELL_CHANGE_T pOriginal_CellChange = NULL;
static CELL_3D_T    pOriginal_Cell3D = NULL;
typedef int(__fastcall* CELL_CHANGE_EXT_T)(void* self, void* edxUnused, float* pos);
static CELL_CHANGE_EXT_T pOriginal_CellChangeExt = NULL;
// Универсальный перенос игрока: int __cdecl C(int a1, int a2, int a3, int a4,
// float a5, int a6, int a7, char a8); a1 = &pos, a7 = новая клетка (0 = экстерьер).
// Развилка интерьер>A / экстерьер>A2 находится ВНУТРИ функции.
typedef int(__cdecl* CELL_TRANSITION_T)(int a1, int a2, int a3, int a4, float a5, int a6, int a7, char a8);
static CELL_TRANSITION_T pOriginal_CellTransition = NULL;
// Дверной перенос: char __thiscall D(void* self, int a2, int a3); self = активатор
// (дверь), вызывается из скрипт-тика и AI; внутри зовёт A/A2.
typedef char(__thiscall* DOOR_TRANSFER_T)(void* self, int a2, int a3);
static DOOR_TRANSFER_T pOriginal_CellDoorTransfer = NULL;
// Перенос-близнец C: int __cdecl E(int a1, int a2, float a3, float a4, float a5,
// int a6, int a7) — тот же перенос, но с PPL-предзагрузкой (выбор движка при >1 ядра).
typedef int(__cdecl* TWIN_TRANSFER_T)(int a1, int a2, float a3, float a4, float a5, int a6, int a7);
static TWIN_TRANSFER_T pOriginal_CellTwinTransfer = NULL;

// ---------------------------------------------------------------------------
// Состояние монитора.
// ---------------------------------------------------------------------------
static volatile bool  g_cellMonitorInitialized = false;
static volatile bool  g_inCellChangeDetour = false;
static volatile bool  g_inCell3dDetour = false;
static volatile bool  g_inCellChangeExtDetour = false;
static volatile bool  g_inCellTransitionDetour = false;
static volatile bool  g_inCellDoorTransferDetour = false;
static volatile bool  g_inCellTwinTransferDetour = false;

// Хук C: универсальный перенос игрока (docs/CellTransitionHookPlan.md).
static volatile LONG g_allCellTransitions = 0;   // настоящих смен активной клетки (old != new)
static volatile LONG g_transNested = 0;          // вложенных повторных входов C (old == new)
static volatile LONG g_transInteriorBranch = 0;  // ветка интерьер (a7 != 0 && (*(a7+24) & 1))
static volatile LONG g_transExteriorBranch = 0;  // ветка экстерьер (иначе)
static volatile LONG g_transUnclassified = 0;    // C сработал, а A/A2 внутри — нет (диагностика D3)
static volatile LONG g_transLogged = 0;
static volatile LONG g_pendingCClassified = 0;   // D3: 1 = A или A2 сработал внутри текущего C
// Хук D: дверной перенос (активация дверей мимо C).
static volatile LONG g_doorTransfers = 0;        // реальные переходы (со сменой world+0xAC)
static volatile LONG g_doorInitCalls = 0;        // шум: инициализация дверных объектов без смены клетки
static volatile LONG g_doorTransfersLogged = 0;
// Хук E: перенос-близнец (fast travel и скриптовые телепорты на многоядерных).
static volatile LONG g_twinTransfers = 0;
static volatile LONG g_twinTransfersLogged = 0;

static volatile LONG g_cellChanges = 0;      // вызовов смены клетки (хук A, интерьер)
static volatile LONG g_extCellChanges = 0; // вызовов смены ВНЕШНЕЙ клетки (хук A2, экстерьер)
static volatile LONG g_cellChangeSame = 0;   // повторный вход в ту же клетку
static volatile LONG g_cell3dCalls = 0;      // всего вызовов 3D (хук B)
static volatile LONG g_cell3dRepeats = 0;    // из них с уже готовым кэшем (не логируются)
static volatile LONG g_cell3dLoads = 0;      // реальных загрузок 3D
static volatile LONG g_cell3dLogged = 0;
static volatile LONG g_cellChangeLogged = 0;
static volatile LONG g_cellRefsTotal = 0;    // сумма референсов по реальным загрузкам 3D (1.6)
static volatile LONG g_cellPtrReuse = 0;     // переиспользований адреса клетки другой клеткой

// G.5 эксперимент: родная эвакуация кэша внешних клеток движковым сносом
// (sub_4BAB00, MB 1.6.1820). Гейт angel.ini [DeepScanner] NativeCellEvict=0.
static volatile LONG g_nativeEvictEnabled = 0;    // 1 = эксперимент включен
static volatile LONG g_nativeEvictCalls = 0;      // сколько раз запускалась петля
static volatile LONG g_nativeEvictedCells = 0;    // сколько клеток отдано на снос
static volatile LONG g_nativeEvictSkipped = 0;   // A6: пропущено — клетки в сетках 3x3/5x5 вокруг игрока
typedef void(__stdcall* NATIVE_UNLOAD_T)(void* cell);
static NATIVE_UNLOAD_T pNativeCellUnload = NULL;
// S8-диагностика: хуки-счётчики на регистратор клеток и родной снос (только MB 1.6.1820).
static const unsigned char kS8RegistrarSig[16] = { 0x83, 0xEC, 0x10, 0x53, 0x8B, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x8B, 0xF9, 0x8B, 0xCB, 0x89 };
static const unsigned char kS8UnloadSig[12] = { 0x8B, 0x44, 0x24, 0x04, 0x50, 0xE8, 0x06, 0x00, 0x00, 0x00, 0xC2, 0x04 };
typedef char(__fastcall* S8_REGISTRAR_T)(void* self, void* edxUnused, void* cell);
static S8_REGISTRAR_T pOriginal_Registrar = NULL;
static NATIVE_UNLOAD_T pOriginal_NativeUnloadS8 = NULL;
static volatile LONG g_s8RegistrarCalls = 0;
static volatile LONG g_s8NativeUnloads = 0;
static volatile LONG g_s8UnloadFromRegistrar = 0;
static volatile LONG g_s8UnloadFromOther = 0;
static volatile LONG g_nativeEvictDiag = 0;
// A7: LRU-возраст + бюджет + скип при загрузке сейва.
static LONG g_slotLastSeen[512] = { 0 };           // тик последнего «виденного» на слот буфера
static volatile LONG g_nativeEvictMinAge = 3;      // минимальный возраст для сноса (смен клеток)
static volatile LONG g_nativeEvictBudget = 2;      // максимум сносов за одну смену
static volatile LONG g_nativeEvictSkippedLoad = 0; // пропущено — идёт загрузка сейва
static volatile LONG g_nativeEvictTooYoung = 0;    // пропущено — клетка ещё «свежая»

static const LONG kCellChangeLogLimit = 100;
static const LONG kCell3dLogLimit = 100;
static const LONG kCellTransitionLogLimit = 100; // подробный лог первых 100 настоящих смен (хук C)
static const LONG kCellDoorTransferLogLimit = 100; // подробный лог первых 100 дверных переносов (хук D)
static const LONG kCellTwinTransferLogLimit = 100; // подробный лог первых 100 переносов-близнецов (хук E)

// ---------------------------------------------------------------------------
// Счётчики загрузок 3D ПО САЙТАМ (частота и время на источник). Только
// атомарные операции — детур B зовётся из всех потоков (стример, физика,
// смена клетки), никаких структур/строк в нём не пишем (исторические
// вылеты и «молчащие» записи на v10/v11).
// ---------------------------------------------------------------------------
#define K_MAX_SITES 32
static volatile LONG g_siteLoads[K_MAX_SITES];
static volatile LONG g_siteMs[K_MAX_SITES];
static volatile LONG g_siteUnknownLoads = 0;
static volatile LONG g_siteUnknownMs = 0;
static volatile LONG g_siteOutsideLoads = 0;
static volatile LONG g_siteOutsideMs = 0;

// V14: три независимых включателя чтений из клеток. v13-light доказал:
// хуки/trampoline НЕВИНОВНЫ — вылет «Инициализация данных» (загрузка из
// главного меню) даёт одно из чтений клеток. Дефолты = 1 (полный режим);
// эксперимент на стенде отключает их по одному через angel.ini:
//   CellLoadNames=1/0    — имя клетки через vtable+32 (GetCellInfoSafe)
//   CellLoadRefs=1/0     — обход ref-списков (CountRefNodes)
//   CellLoadRegistry=1/0 — реестр клеток (NoteCellEvent/NoteCellUnloaded)
static bool g_useNames = true;
static bool g_useRefs = true;
static bool g_useRegistry = true;

// ---------------------------------------------------------------------------
// Карта источников загрузки 3D: RVA call-инструкции -> роль.
// ---------------------------------------------------------------------------
struct Cell3dSiteInfo
{
    DWORD rva;
    const char* role;
    const char* roleEn; // та же роль по-английски (выбирается в рантайме через TEXT_RUEN)
};

static const Cell3dSiteInfo kSites3dM[] = {
    { 0x83A1E, "смена активной клетки", "active cell change" },
    { 0x83BAD, "смена активной клетки", "active cell change" },
    { 0x8A642, "фоновый стример", "background streamer" },
    { 0xBE663, "загрузка сейва", "save load" },
};
static const Cell3dSiteInfo kSites3dMT[] = {
    { 0x84AE6, "смена активной клетки", "active cell change" },
    { 0x84C81, "смена активной клетки", "active cell change" },
    { 0x8B732, "фоновый стример", "background streamer" },
    { 0xC02B3, "загрузка сейва", "save load" },
};
// 1.4.1313 (docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const Cell3dSiteInfo kSites3dMT14[] = {
    { 0x86E46, "смена активной клетки", "active cell change" },
    { 0x86FE1, "смена активной клетки", "active cell change" },
    { 0x8DB12, "фоновый стример", "background streamer" },
    { 0xC2843, "загрузка сейва", "save load" },
};
static const Cell3dSiteInfo kSites3dMB[] = {
    { 0x1C7B3, "обход клеток мира (обновление объектов)", "world cell traversal (object update)" },
    { 0x1C8F7, "обход клеток мира (обновление объектов)", "world cell traversal (object update)" },
    { 0x20FC1, "загрузка контента клетки", "cell content load" },
    { 0x212FD, "загрузка контента клетки", "cell content load" },
    { 0x83514, "создание/пересоздание мира", "world create/recreate" },
    { 0x84827, "перестройка 3x3 вокруг позиции", "3x3 rebuild around position" },
    { 0x858CD, "клетка по требованию (по координатам)", "on-demand cell (by coordinates)" },
    { 0x89336, "смена активной клетки", "active cell change" },
    { 0x894D1, "смена активной клетки", "active cell change" },
    { 0x89A26, "выгрузка старой клетки", "old cell unload" },
    { 0x8F30E, "событие мира", "world event" },
    { 0x8FED2, "фоновый стример", "background streamer" },
    { 0x90493, "клетка по требованию (по координатам)", "on-demand cell (by coordinates)" },
    { 0x9B1A4, "размещение объекта", "object placement" },
    { 0xC1178, "загрузка клетки по имени", "cell load by name" },
    { 0xC1874, "создание клетки (по координатам)", "cell create (by coordinates)" },
    { 0xC4BCD, "загрузка сейва", "save load" },
    { 0xC5214, "пост-загрузка сейва", "post-save load" },
    { 0xC688A, "переселение объектов между клетками", "object relocation between cells" },
    { 0xCFBBE, "создание объекта", "object create" },
    { 0xDC8A5, "обработка клетки", "cell processing" },
    { 0xEBCA4, "активация объекта", "object activation" },
    { 0x13B306, "физический запрос (луч/сфера)", "physics query (ray/sphere)" },
    { 0x13B38B, "физический запрос (луч/сфера)", "physics query (ray/sphere)" },
    { 0x1902E5, "бросок предмета (GetDropPlacement)", "item drop (GetDropPlacement)" },
};
static const Cell3dSiteInfo* g_sites3d = NULL;
static size_t g_sites3dCount = 0;

// ---------------------------------------------------------------------------
// Реестр клеток. Ключ — ИМЯ + координаты + тип (адреса движок переиспользует!).
// ---------------------------------------------------------------------------
#define K_MAX_CELLS 128
struct CellRec
{
    char  name[128];
    int   cx;
    int   cy;
    int   interior;
    volatile LONG visits;    // входов через смену клетки
    volatile LONG loads3d;   // реальных загрузок 3D
    volatile LONG alive;     // 1 = загружена и не помечена выгруженной
    DWORD lastPtr;           // последний адрес объекта клетки (для переиспользования)
};
static CellRec g_cells[K_MAX_CELLS];
static volatile LONG g_cellCount = 0;
static CRITICAL_SECTION g_cellLock;
static volatile bool g_cellLockReady = false;

// ---------------------------------------------------------------------------
// Полезные мелочи.
// ---------------------------------------------------------------------------
static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static double NowMs(void)
{
    LARGE_INTEGER c, f;
    if (!QueryPerformanceCounter(&c) || !QueryPerformanceFrequency(&f)) return 0.0;
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

// Копирует строку с защитой от битого указателя. Всегда завершает нулём.
static void SafeCopyStr(char* dst, size_t dstLen, const char* src)
{
    if (dst == NULL || dstLen == 0) return;
    dst[0] = 0;
    if (src == NULL) return;
    __try
    {
        size_t i = 0;
        for (; i + 1 < dstLen; ++i)
        {
            char ch = src[i];
            dst[i] = ch;
            if (ch == 0) return;
        }
        dst[dstLen - 1] = 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        dst[0] = 0;
    }
}

// ---------------------------------------------------------------------------
// GetCellInfoSafe — имя/тип/координаты клетки.
// Имя через виртуальный getName (vtable-слот +32):
//   interior: getName(cell) -> const char*
//   exterior: getName(cell, cell[9], cell[10]) -> const char*
// Всё под __try + IsBadReadPtr: битые указатели дают "(ошибка)".
// У interior-клеток координаты не читаем (в +36/+40 лежит не X/Y).
// ---------------------------------------------------------------------------
static void GetCellInfoSafe(DWORD cellPtr, char* nameBuf, size_t nameLen, int* interior, int* cx, int* cy)
{
    if (nameBuf == NULL || nameLen == 0) return;
    nameBuf[0] = 0;
    if (interior) *interior = 0;
    if (cx) *cx = 0;
    if (cy) *cy = 0;

    __try
    {
        if (cellPtr == 0 || IsBadReadPtr((void*)cellPtr, 0x48))
        {
            SafeCopyStr(nameBuf, nameLen, TEXT_RUEN("(клетка недоступна)", "(cell unavailable)"));
            return;
        }
        BYTE byte24 = *(BYTE*)(cellPtr + 24);
        int isInt = (byte24 & 1) ? 1 : 0;
        if (interior) *interior = isInt;
        if (!isInt)
        {
            if (cx) *cx = *(int*)(cellPtr + 36);
            if (cy) *cy = *(int*)(cellPtr + 40);
        }

        DWORD vtbl = *(DWORD*)cellPtr;
        if (vtbl == 0 || IsBadReadPtr((void*)vtbl, 36))
        {
            SafeCopyStr(nameBuf, nameLen, TEXT_RUEN("(нет vtable)", "(no vtable)"));
            return;
        }
        DWORD pfn = *(DWORD*)(vtbl + 32);
        if (pfn == 0 || IsBadReadPtr((void*)pfn, 8))
        {
            SafeCopyStr(nameBuf, nameLen, TEXT_RUEN("(нет getName)", "(no getName)"));
            return;
        }
        const char* got = NULL;
        if (isInt)
        {
            typedef const char* (__thiscall* GETNAME1)(void* self);
            got = ((GETNAME1)pfn)((void*)cellPtr);
        }
        else
        {
            int cellX = *(int*)(cellPtr + 36);
            int cellY = *(int*)(cellPtr + 40);
            typedef const char* (__thiscall* GETNAME3)(void* self, int x, int y);
            got = ((GETNAME3)pfn)((void*)cellPtr, cellX, cellY);
        }
        SafeCopyStr(nameBuf, nameLen, got);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        SafeCopyStr(nameBuf, nameLen, TEXT_RUEN("(исключение при чтении)", "(exception while reading)"));
    }
}

// ---------------------------------------------------------------------------
// Реестр клеток (ключ — имя+координаты+тип).
// ---------------------------------------------------------------------------
static LONG FindCellRec(const char* name, int interior, int cx, int cy)
{
    LONG n = g_cellCount;
    if (n > K_MAX_CELLS) n = K_MAX_CELLS;
    for (LONG i = 0; i < n; ++i)
    {
        if (g_cells[i].interior == interior &&
            g_cells[i].cx == cx &&
            g_cells[i].cy == cy &&
            strcmp(g_cells[i].name, name) == 0)
        {
            return i;
        }
    }
    return -1;
}

static void NoteCellEvent(DWORD cellPtr, const char* name, int interior, int cx, int cy, int is3d)
{
    if (cellPtr == 0 || !g_cellLockReady || name == NULL || name[0] == 0) return;
    EnterCriticalSection(&g_cellLock);

    LONG idx = FindCellRec(name, interior, cx, cy);
    if (idx >= 0)
    {
        // Адрес переиспользован другой клеткой? (адрес != наш прошлый адрес,
        // и этот адрес уже принадлежит другой записи).
        if (g_cells[idx].lastPtr != cellPtr)
        {
            LONG n = g_cellCount;
            if (n > K_MAX_CELLS) n = K_MAX_CELLS;
            for (LONG i = 0; i < n; ++i)
            {
                if (i != idx && g_cells[i].lastPtr == cellPtr)
                {
                    // старый жилец адреса мёртв — движок пересоздал объект клетки
                    InterlockedExchange(&g_cells[i].alive, 0);
                    InterlockedIncrement(&g_cellPtrReuse);
                    break;
                }
            }
            g_cells[idx].lastPtr = cellPtr;
        }
        if (is3d) InterlockedIncrement(&g_cells[idx].loads3d);
        else      InterlockedIncrement(&g_cells[idx].visits);
        InterlockedExchange(&g_cells[idx].alive, 1);
    }
    else
    {
        LONG n = g_cellCount;
        if (n < K_MAX_CELLS)
        {
            CellRec* r = &g_cells[n];
            SafeCopyStr(r->name, sizeof(r->name), name);
            r->cx = cx;
            r->cy = cy;
            r->interior = interior;
            r->visits = is3d ? 0 : 1;
            r->loads3d = is3d ? 1 : 0;
            r->alive = 1;
            r->lastPtr = cellPtr;
            InterlockedIncrement(&g_cellCount);
        }
    }
    LeaveCriticalSection(&g_cellLock);
}

static void NoteCellUnloaded(DWORD cellPtr)
{
    if (cellPtr == 0 || !g_cellLockReady) return;
    EnterCriticalSection(&g_cellLock);
    LONG n = g_cellCount;
    if (n > K_MAX_CELLS) n = K_MAX_CELLS;
    for (LONG i = 0; i < n; ++i)
    {
        if (g_cells[i].lastPtr == cellPtr)
        {
            InterlockedExchange(&g_cells[i].alive, 0);
        }
    }
    LeaveCriticalSection(&g_cellLock);
}

// Индекс сайта в g_sites3d (для таблицы частот в Shutdown), -1 если не найден.
static int FindSite3dIndex(DWORD siteRva)
{
    for (size_t i = 0; i < g_sites3dCount; ++i)
    {
        if (g_sites3d[i].rva == siteRva) return (int)i;
    }
    return -1;
}

#pragma intrinsic(_ReturnAddress)

// ---------------------------------------------------------------------------
// Детур A: смена активной клетки.
// ---------------------------------------------------------------------------
// Подсчёт узлов односвязного реф-списка клетки 1.6 (см. sub_420FB0/sub_4F1AB0/sub_4F1AA0):
// head = *(cell + off + 4) (указатель на первый узел), next = *(node + 32),
// сентинел конца = -40 (0xFFFFFFD8). Строго под защитой от битых указателей.
static long CountRefNodes(DWORD head)
{
    if (head == 0 || head == (DWORD)-40) return 0;
    long n = 0;
    DWORD node = head;
    while (node != 0 && node != (DWORD)-40 && n < 100000)
    {
        __try
        {
            if (IsBadReadPtr((void*)(node + 32), 4)) break;
            node = *(DWORD*)(node + 32);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            break;
        }
        n++;
    }
    return n;
}

static int __fastcall Detour_CellChange(void* self, void* edxUnused, int newCellArg, float* pos)
{
    // D3: отметили для хука C, что A сработал внутри универсального переноса.
    InterlockedExchange(&g_pendingCClassified, 1);

    if (g_inCellChangeDetour)
    {
        if (pOriginal_CellChange) return pOriginal_CellChange(self, NULL, newCellArg, pos);
        return 0;
    }
    g_inCellChangeDetour = true;

    LONG callNo = InterlockedIncrement(&g_cellChanges);

    DWORD oldCell = 0;
    __try
    {
        if (self != NULL) oldCell = ((DWORD*)self)[43];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        oldCell = 0;
    }

    double t0 = NowMs();
    int result = 0;
    if (pOriginal_CellChange) result = pOriginal_CellChange(self, NULL, newCellArg, pos);
    double t1 = NowMs();

    // v14: чтения из клеток управляются тройкой g_useNames/g_useRefs/
    // g_useRegistry (ищем виновника вылета «Инициализация данных»).

    DWORD newCell = 0;
    int cellX = 0, cellY = 0;
    __try
    {
        if (self != NULL)
        {
            newCell = ((DWORD*)self)[43];
            cellX = (int)((DWORD*)self)[40];
            cellY = (int)((DWORD*)self)[41];
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        newCell = 0;
    }

    char oldName[128] = { 0 };
    char newName[128] = { 0 };
    int oldInt = 0, newInt = 0, oldCx = 0, oldCy = 0;
    if (g_useNames)
    {
        if (oldCell == 0)
        {
            SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(нет активной клетки)", "(no active cell)"));
        }
        else
        {
            GetCellInfoSafe(oldCell, oldName, sizeof(oldName), &oldInt, &oldCx, &oldCy);
        }
        GetCellInfoSafe(newCell, newName, sizeof(newName), &newInt, &cellX, &cellY);
    }
    else
    {
        SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
        SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
        newInt = 0;
    }

    // Размер клетки: число референсов ЧЕСТНЫМ обходом списков (1.6).
    // На +off лежит не счётчик, а ГОЛОВА односвязного списка узлов —
    // поэтому читаем head и идём по node+32 (как sub_420FB0).
    long refs1 = -1, refs2 = -1;
    if (g_useRefs && newCell != 0 && g_layout.refsOff1 != 0 && g_layout.refsOff2 != 0)
    {
        __try
        {
            if (!IsBadReadPtr((void*)(newCell + g_layout.refsOff1 + 4), 4) &&
                !IsBadReadPtr((void*)(newCell + g_layout.refsOff2 + 4), 4))
            {
                DWORD h1 = *(DWORD*)(newCell + g_layout.refsOff1 + 4);
                DWORD h2 = *(DWORD*)(newCell + g_layout.refsOff2 + 4);
                refs1 = CountRefNodes(h1);
                refs2 = CountRefNodes(h2);
                if (refs1 >= 0 && refs2 >= 0 && refs1 < 100000 && refs2 < 100000)
                {
                    InterlockedExchangeAdd(&g_cellRefsTotal, refs1 + refs2);
                }
                else
                {
                    refs1 = -1;
                    refs2 = -1;
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            refs1 = -1;
            refs2 = -1;
        }
    }

    if (g_useRegistry)
    {
        if (oldCell != 0 && oldCell != newCell)
        {
            NoteCellUnloaded(oldCell);
        }
        if (newCell != 0)
        {
            NoteCellEvent(newCell, newName, newInt, cellX, cellY, 0);
        }
    }

    if (oldCell == newCell && newCell != 0)
    {
        InterlockedIncrement(&g_cellChangeSame);
    }

    if (callNo <= kCellChangeLogLimit)
    {
        InterlockedIncrement(&g_cellChangeLogged);
        char oldLoc[64] = { 0 };
        char newLoc[64] = { 0 };
        if (oldInt) wsprintfA(oldLoc, "(Interior)");
        else        wsprintfA(oldLoc, "(%d, %d, Exterior)", oldCx, oldCy);
        if (newInt) wsprintfA(newLoc, "(Interior)");
        else        wsprintfA(newLoc, "(%d, %d, Exterior)", cellX, cellY);
        if (refs1 >= 0)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Смена активной клетки #%d: \"%s\" %s -> \"%s\" %s, %.2f мс, референсов: %d + %d.",
                "Active cell change #%d: \"%s\" %s -> \"%s\" %s, %.2f ms, references: %d + %d."),
                (int)callNo, oldName, oldLoc, newName, newLoc, t1 - t0, (int)refs1, (int)refs2);
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Смена активной клетки #%d: \"%s\" %s -> \"%s\" %s, %.2f мс, референсов: ?.",
                "Active cell change #%d: \"%s\" %s -> \"%s\" %s, %.2f ms, references: ?."),
                (int)callNo, oldName, oldLoc, newName, newLoc, t1 - t0);
        }
    }

    g_inCellChangeDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// Детур B: загрузка 3D клетки (все потоки).
// ---------------------------------------------------------------------------
static int __fastcall Detour_Cell3D(void* self, void* edxUnused)
{
    if (g_inCell3dDetour)
    {
        if (pOriginal_Cell3D) return pOriginal_Cell3D(self, NULL);
        return 0;
    }
    if (self == NULL)
    {
        if (pOriginal_Cell3D) return pOriginal_Cell3D(self, NULL);
        return 0;
    }

    // ПЕРВЫМ делом — адрес возврата (на стеке ещё лежит ret коллера).
    DWORD ret = (DWORD)_ReturnAddress();

    InterlockedIncrement(&g_cell3dCalls);

    // Кэш 3D-узла уже заполнен? Тогда движок просто вернёт готовый узел —
    // это повторный вызов, не логируем.
    DWORD cached = 0;
    __try
    {
        cached = ((DWORD*)self)[g_layout.cacheDwordOff];
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        cached = 0;
    }
    if (cached != 0)
    {
        InterlockedIncrement(&g_cell3dRepeats);
        if (pOriginal_Cell3D) return pOriginal_Cell3D(self, NULL);
        return 0;
    }

    g_inCell3dDetour = true;
    LONG loadNo = InterlockedIncrement(&g_cell3dLoads);

    // Снимки ДО вызова оригинала (позже локальные/параметры в инлайненом
    // коде непредсказуемы — исторические мусорные siteRva/selfPtr).
    DWORD selfSnapshot = (DWORD)self;
    DWORD retSnapshot = ret;

    double t0 = NowMs();
    int result = 0;
    if (pOriginal_Cell3D) result = pOriginal_Cell3D(self, NULL);
    double t1 = NowMs();

    // Имя/координаты/реестр — ТОЛЬКО ПОСЛЕ оригинала: до загрузки 3D клетка
    // может быть в промежуточном состоянии (десериализация из сейва), и
    // вызов getName (vtable+32) на ней валит игру (вылет при Load, 13:09).
    // v14: имя под g_useNames, реестр под g_useRegistry.
    char name[128] = { 0 };
    int interior = 0, cellX = 0, cellY = 0;
    if (g_useNames)
    {
        GetCellInfoSafe((DWORD)self, name, sizeof(name), &interior, &cellX, &cellY);
    }
    else
    {
        SafeCopyStr(name, sizeof(name), TEXT_RUEN("(имена не читаем)", "(names not read)"));
    }
    if (g_useRegistry)
    {
        NoteCellEvent((DWORD)self, name, interior, cellX, cellY, 1);
    }

    // Референсы клетки здесь НЕ читаем: на этапе загрузки 3D контент ещё не
    // загружен (списки пусты/не готовы) — их читаем в детуре смены клетки.

    // Кто грузит: ret -> call-сайт (RVA) -> роль.
    DWORD siteRva = 0;
    HMODULE base = GetModuleHandleA(NULL);
    if (base != NULL && retSnapshot >= (DWORD)base && (retSnapshot - (DWORD)base) <= 0x3E5000)
    {
        DWORD retRva = retSnapshot - (DWORD)base;
        siteRva = (retRva >= 5) ? retRva - 5 : retRva;
    }

    // Частота и время ПО САЙТУ — только атомарные операции (детур B зовётся
    // из всех потоков; структуры/строки здесь исторически ненадёжны).
    LONG ms = (LONG)(t1 - t0);
    int si = FindSite3dIndex(siteRva);
    if (si >= 0)
    {
        InterlockedIncrement(&g_siteLoads[si]);
        InterlockedExchangeAdd(&g_siteMs[si], ms);
    }
    else if (siteRva != 0)
    {
        InterlockedIncrement(&g_siteUnknownLoads);
        InterlockedExchangeAdd(&g_siteUnknownMs, ms);
    }
    else
    {
        InterlockedIncrement(&g_siteOutsideLoads);
        InterlockedExchangeAdd(&g_siteOutsideMs, ms);
    }

    g_inCell3dDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// G.5 A6: клетка лежит в сетках вокруг игрока?
// Слоты world[1..9] (3x3) и world[10..34] (5x5) = указатели на пары {level, cell}.
// Их 3D теардаун мира релизит ОТДЕЛЬНЫМ проходом (sub_483410), поэтому
// двойной снос такой клетки даёт краш при выходе из игры.
static int CellIsInGrids(DWORD* world, DWORD cell)
{
    if (world == NULL) return 0;
    __try
    {
        for (int i = 1; i <= 34; ++i)
        {
            DWORD* pair = (DWORD*)world[i];
            if (pair != NULL && pair[1] == cell) return 1;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Детур A2: смена ВНЕШНЕЙ активной клетки (телепорт по экстерьерам).
// Только атомарный счётчик + лог: новая клетка грузится асинхронно стримером,
// поэтому реестр/имена здесь НЕ трогаем (их ведёт хук B, загрузка 3D).
// ---------------------------------------------------------------------------
static int __fastcall Detour_CellChangeExt(void* self, void* edxUnused, float* pos)
{
    // D3: отметили для хука C, что A2 сработал внутри универсального переноса.
    InterlockedExchange(&g_pendingCClassified, 1);

    if (g_inCellChangeExtDetour)
    {
        if (pOriginal_CellChangeExt) return pOriginal_CellChangeExt(self, NULL, pos);
        return 0;
    }
    g_inCellChangeExtDetour = true;

    LONG callNo = InterlockedIncrement(&g_extCellChanges);

        // G.6 дожимка: запомнить ПОКИДАЕМУЮ внешнюю клетку (self[43]) ДО оригинала.
    DWORD oldCell = 0;
    if (self != NULL)
    {
        __try { oldCell = *(DWORD*)((DWORD)self + 0xAC); }
        __except (EXCEPTION_EXECUTE_HANDLER) { oldCell = 0; }
    }

int result = 0;
    if (pOriginal_CellChangeExt) result = pOriginal_CellChangeExt(self, NULL, pos);

        // G.6 дожимка: честно пометить покинутую клетку выгруженной в реестре.
    if (g_useRegistry && oldCell != 0) NoteCellUnloaded(oldCell);

// G.5: после смены ВНЕШНЕЙ клетки — LRU-выселение вечного кэша моделей
    // (внутри no-op, пока angel.ini [DeepScanner] ModelCacheEvict=0).
    ModelMonitor_EvictLRU();

        // G.5 эксперимент A7: РОДНАЯ эвакуация кэша внешних клеток после телепорта.
    // Безопасность: (i) НЕ во время загрузки сейва; (ii) клетки моложе MinAge смен
    // не трогаем (вне очереди асинхронного 3D-стримера); (iii) бюджет сносов;
    // (iv) A6: клетки сеток 3x3/5x5 вокруг игрока не сносим (двойной релиз при выходе).
    if (g_nativeEvictEnabled && mw_version == MW_BLOODMOON && pNativeCellUnload != NULL)
    {
        if (!SaveLoadMonitor_IsLoadInProgress())
        {
            __try
            {
            HMODULE base2 = GetModuleHandleA(NULL);
            if (base2 != NULL)
            {
                DWORD world = (DWORD)self;
                DWORD vtable = *(DWORD*)world;
                if (world != 0 && vtable >= 0x400000 && vtable < 0x760000)
                {
                    DWORD active = *(DWORD*)(world + 0xAC);
                    DWORD cap = *(DWORD*)((unsigned char*)base2 + 0x3C9B48);
                    DWORD* buf = *(DWORD**)(world + 0xB4);
                    if (cap > 0 && cap < 2048 && buf != NULL)
                    {
                        LONG tick = (LONG)g_extCellChanges;
                        LONG minAge = g_nativeEvictMinAge;
                        LONG budget = g_nativeEvictBudget;
                        // проход 1: отметить «виденных» сейчас (активная + сетки)
                        for (DWORD i = 0; i < cap && i < 512; ++i)
                        {
                            DWORD cell = buf[i];
                            if (cell == 0) continue;
                            if (cell == active || CellIsInGrids((DWORD*)world, cell))
                            {
                                InterlockedExchange(&g_slotLastSeen[i], tick);
                            }
                        }
                        // проход 2: снос старых дальних, в пределах бюджета
                        for (DWORD i = 0; i < cap && i < 512; ++i)
                        {
                            DWORD cell = buf[i];
                            if (cell == 0 || cell == active) continue;
                            if (CellIsInGrids((DWORD*)world, cell))
                            {
                                InterlockedIncrement(&g_nativeEvictSkipped);
                                continue;
                            }
                            LONG seen = g_slotLastSeen[i];
                            if (tick - seen < minAge)
                            {
                                InterlockedIncrement(&g_nativeEvictTooYoung);
                                continue;
                            }
                            if (pOriginal_NativeUnloadS8 != NULL) pOriginal_NativeUnloadS8((void*)cell);
                            else pNativeCellUnload((void*)cell);
                            buf[i] = 0;
                            g_slotLastSeen[i] = 0;
                            InterlockedIncrement(&g_nativeEvictedCells);
                            if (--budget <= 0) break;
                        }
                        InterlockedIncrement(&g_nativeEvictCalls);
                    }
                }
            }
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
            }
        }
        else
        {
            InterlockedIncrement(&g_nativeEvictSkippedLoad);
        }
    }

    if (callNo <= kCellChangeLogLimit)
    {
        InterlockedIncrement(&g_cellChangeLogged);
        DEEP_SCAN_LOG(TEXT_RUEN("Смена ВНЕШНЕЙ активной клетки #%d (телепорт/переход по экстерьеру).", "EXTERIOR active cell change #%d (teleport/exterior transition)."), (int)callNo);
    }

    g_inCellChangeExtDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// Детур C: УНИВЕРСАЛЬНЫЙ перенос игрока (docs/CellTransitionHookPlan.md).
// Единственная точка, через которую идут ВСЕ смены активной клетки —
// интерьер (ветка внутри вызывает хук A), экстерьер (вызывает хук A2),
// загрузка сейва, телепорты. Схема G.6: старую клетку читаем ДО оригинала
// из world+0xAC, новую — ПОСЛЕ, единообразно для обеих веток (параметру a7
// не доверяем, как и в Detour_CellChange). Вложенный повторный вход
// (цепочка из A при AI/ресинке — смена уже идёт) переходом НЕ считаем:
// только счётчик g_transNested и вызов оригинала как есть.
// ---------------------------------------------------------------------------
static int __cdecl Detour_CellTransition(int a1, int a2, int a3, int a4, float a5, int a6, int a7, char a8)
{
    if (g_inCellTransitionDetour)
    {
        // Вложенный повторный вход (цепочка из A): новый переход не считаем,
        // оригинал зовём как есть — движку он нужен для своей логики.
        InterlockedIncrement(&g_transNested);
        if (pOriginal_CellTransition) return pOriginal_CellTransition(a1, a2, a3, a4, a5, a6, a7, a8);
        return 0;
    }
    g_inCellTransitionDetour = true;

    // D3: внутри оригинала детуры A/A2 взведут этот флаг.
    InterlockedExchange(&g_pendingCClassified, 0);

    // G.6: старая активная клетка ДО оригинала — только world+0xAC.
    DWORD worldPtr = 0;
    DWORD oldCell = 0;
    HMODULE base = GetModuleHandleA(NULL);
    if (base != NULL)
    {
        __try
        {
            DWORD* worldDword = (DWORD*)((unsigned char*)base + g_layout.worldDwordRva);
            worldPtr = *worldDword;
            if (worldPtr != 0)
            {
                oldCell = *(DWORD*)(worldPtr + 0xAC);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            worldPtr = 0;
            oldCell = 0;
        }
    }

    double t0 = NowMs();
    int result = 0;
    if (pOriginal_CellTransition) result = pOriginal_CellTransition(a1, a2, a3, a4, a5, a6, a7, a8);
    double t1 = NowMs();

    // Новая активная клетка ПОСЛЕ оригинала (тот же источник, что у детура A).
    DWORD newCell = 0;
    if (worldPtr != 0)
    {
        __try
        {
            newCell = *(DWORD*)(worldPtr + 0xAC);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            newCell = 0;
        }
    }

    // Ветка C: как в движке — a7 != 0 && (*(a7 + 24) & 1) > интерьер (внутри A),
    // иначе экстерьер (A2). Чтение байта типа клетки под __try.
    bool interiorBranch = false;
    if (a7 != 0)
    {
        __try
        {
            interiorBranch = (*(unsigned char*)(a7 + 24) & 1) != 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            interiorBranch = false;
        }
    }
    if (interiorBranch) InterlockedIncrement(&g_transInteriorBranch);
    else                InterlockedIncrement(&g_transExteriorBranch);

    if (oldCell == newCell && newCell != 0)
    {
        // Повторный вход в ту же клетку на верхнем уровне (coc в текущую и т.п.):
        // сменой не считаем, g_allCellTransitions не трогаем.
        InterlockedIncrement(&g_transNested);
        if (g_transNested <= 10)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Универсальный перенос: повторный вход в ту же клетку #%d (сменой не считаю), %.2f мс.",
                "Universal transfer: re-entry into the same cell #%d (not counted as a change), %.2f ms."),
                (int)g_transNested, t1 - t0);
        }
    }
    else
    {
        LONG callNo = InterlockedIncrement(&g_allCellTransitions);

        char oldName[128] = { 0 };
        char newName[128] = { 0 };
        int oldInt = 0, newInt = 0, oldCx = 0, oldCy = 0, newCx = 0, newCy = 0;
        if (g_useNames)
        {
            if (oldCell == 0)
            {
                SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(нет активной клетки)", "(no active cell)"));
            }
            else
            {
                GetCellInfoSafe(oldCell, oldName, sizeof(oldName), &oldInt, &oldCx, &oldCy);
            }
            if (newCell != 0)
            {
                GetCellInfoSafe(newCell, newName, sizeof(newName), &newInt, &newCx, &newCy);
            }
            else if (a7 != 0)
            {
                // D4: world+0xAC ещё не обновился (старт игры, загрузка сейва) —
                // берём имя из аргумента переноса a7 (та клетка, в которую летим).
                GetCellInfoSafe(a7, newName, sizeof(newName), &newInt, &newCx, &newCy);
            }
            else
            {
                SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(клетка недоступна)", "(cell unavailable)"));
            }
        }
        else
        {
            SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
            SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
        }

        if (callNo <= kCellTransitionLogLimit)
        {
            InterlockedIncrement(&g_transLogged);
            char oldLoc[64] = { 0 };
            char newLoc[64] = { 0 };
            if (oldInt) wsprintfA(oldLoc, "(Interior)");
            else        wsprintfA(oldLoc, "(%d, %d, Exterior)", oldCx, oldCy);
            if (newInt) wsprintfA(newLoc, "(Interior)");
            else        wsprintfA(newLoc, "(%d, %d, Exterior)", newCx, newCy);
            DEEP_SCAN_LOG(TEXT_RUEN("Любая смена активной клетки #%d: \"%s\" %s -> \"%s\" %s (ветка %s), %.2f мс.",
                "Any active cell change #%d: \"%s\" %s -> \"%s\" %s (branch %s), %.2f ms."),
                (int)callNo, oldName, oldLoc, newName, newLoc,
                TEXT_RUEN(interiorBranch ? "интерьер" : "экстерьер", interiorBranch ? "interior" : "exterior"), t1 - t0);
        }
    }

    // D3: если внутри оригинала не сработали ни A, ни A2 — хук C «повис»
    // без классификации: предупреждение + счётчик (наблюдение за живостью A/A2).
    if (g_pendingCClassified == 0)
    {
        InterlockedIncrement(&g_transUnclassified);
        if (g_transUnclassified <= 10)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ВНИМАНИЕ: найден неклассифицированный путь смены клетки (хуки A/A2 не сработали внутри C).",
                "WARNING: unclassified cell change path found (hooks A/A2 did not fire inside C)."));
        }
    }

    g_inCellTransitionDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// Хук D: «дверной перенос» — sub_487600 (M 1.2.0722), sub_4886E0 (MT 1.3.1029),
// sub_48AAA0 (MT14 1.4.1313), sub_48CFB0 (MB 1.6.1820). ПРИЁМКА 25.11.2026
// (стенд 1) показала: это НЕ переход игрока в дверь. Движок зовёт эту функцию
// из скрипт-тика/AI для инициализации/обновления дверных объектов загруженных
// клеток (13152 вызова на старте, все 0.00 мс, ни одной смены world+0xAC).
// Реальные дверные переходы на многоядерных идут через близнеца E, на
// одноядерных — через C (движок выбирает по числу ядер, как в консольном
// быстром переносе: <=1 ядра > C, иначе > E). Поэтому здесь стоит фильтр:
// переходом считаем только вызов, в котором активная клетка world+0xAC
// реально сменилась; остальное — g_doorInitCalls (шум).
// ---------------------------------------------------------------------------
static char __fastcall Detour_CellDoorTransfer(void* self, void* edxUnused, int a2, int a3)
{
    if (g_inCellDoorTransferDetour)
    {
        if (pOriginal_CellDoorTransfer) return pOriginal_CellDoorTransfer(self, a2, a3);
        return 0;
    }
    g_inCellDoorTransferDetour = true;

    DWORD worldPtr = 0;
    DWORD oldCell = 0;
    HMODULE base = GetModuleHandleA(NULL);
    if (base != NULL)
    {
        __try
        {
            DWORD* worldDword = (DWORD*)((unsigned char*)base + g_layout.worldDwordRva);
            worldPtr = *worldDword;
            if (worldPtr != 0)
            {
                oldCell = *(DWORD*)(worldPtr + 0xAC);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            worldPtr = 0;
            oldCell = 0;
        }
    }

    double t0 = NowMs();
    char result = 0;
    if (pOriginal_CellDoorTransfer) result = pOriginal_CellDoorTransfer(self, a2, a3);
    double t1 = NowMs();

    DWORD newCell = 0;
    if (worldPtr != 0)
    {
        __try
        {
            newCell = *(DWORD*)(worldPtr + 0xAC);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            newCell = 0;
        }
    }

    // Фильтр шума (приёмка 25.11.2026): движок гоняет через D все дверные
    // объекты загруженных клеток (13152 вызова на старте, смена world+0xAC
    // не происходит) — переходом считаем только реальную смену клетки.
    if (oldCell == newCell)
    {
        InterlockedIncrement(&g_doorInitCalls);
        if (g_doorInitCalls <= 5)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Дверной перенос: вызов без смены клетки #%d (инициализация дверных объектов, пропущен).",
                "Door transfer: call without cell change #%d (door object initialization, skipped)."),
                (int)g_doorInitCalls);
        }
        g_inCellDoorTransferDetour = false;
        return result;
    }

    LONG callNo = InterlockedIncrement(&g_doorTransfers);
    if (callNo <= kCellDoorTransferLogLimit)
    {
        InterlockedIncrement(&g_doorTransfersLogged);
        char oldName[128] = { 0 };
        char newName[128] = { 0 };
        int oldInt = 0, newInt = 0, oldCx = 0, oldCy = 0, newCx = 0, newCy = 0;
        if (g_useNames)
        {
            if (oldCell == 0)
            {
                SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(нет активной клетки)", "(no active cell)"));
            }
            else
            {
                GetCellInfoSafe(oldCell, oldName, sizeof(oldName), &oldInt, &oldCx, &oldCy);
            }
            if (newCell != 0)
            {
                GetCellInfoSafe(newCell, newName, sizeof(newName), &newInt, &newCx, &newCy);
            }
            else
            {
                SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(клетка недоступна)", "(cell unavailable)"));
            }
        }
        else
        {
            SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
            SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
        }
        char oldLoc[64] = { 0 };
        char newLoc[64] = { 0 };
        if (oldInt) wsprintfA(oldLoc, "(Interior)");
        else        wsprintfA(oldLoc, "(%d, %d, Exterior)", oldCx, oldCy);
        if (newInt) wsprintfA(newLoc, "(Interior)");
        else        wsprintfA(newLoc, "(%d, %d, Exterior)", newCx, newCy);
        DEEP_SCAN_LOG(TEXT_RUEN("Дверной перенос #%d: \"%s\" %s -> \"%s\" %s, %.2f мс.",
            "Door transfer #%d: \"%s\" %s -> \"%s\" %s, %.2f ms."),
            (int)callNo, oldName, oldLoc, newName, newLoc, t1 - t0);
    }

    g_inCellDoorTransferDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// Хук E: перенос-близнец C (int __cdecl E(int a1, int a2, float a3, float a4,
// float a5, int a6, int a7)). Движок выбирает его при >1 ядра для fast travel
// и скриптовых телепортов — на многоядерных машинах C эти пути пропускает.
// ПРИЁМКА 25.11.2026 (стенд 1): через E прошли ВСЕ дверные переходы игрока,
// гильд-гид и силтстрайдер (6/6), C получил только старт игры и F9-загрузку.
// ---------------------------------------------------------------------------
static int __cdecl Detour_CellTwinTransfer(int a1, int a2, float a3, float a4, float a5, int a6, int a7)
{
    if (g_inCellTwinTransferDetour)
    {
        if (pOriginal_CellTwinTransfer) return pOriginal_CellTwinTransfer(a1, a2, a3, a4, a5, a6, a7);
        return 0;
    }
    g_inCellTwinTransferDetour = true;

    DWORD worldPtr = 0;
    DWORD oldCell = 0;
    HMODULE base = GetModuleHandleA(NULL);
    if (base != NULL)
    {
        __try
        {
            DWORD* worldDword = (DWORD*)((unsigned char*)base + g_layout.worldDwordRva);
            worldPtr = *worldDword;
            if (worldPtr != 0)
            {
                oldCell = *(DWORD*)(worldPtr + 0xAC);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            worldPtr = 0;
            oldCell = 0;
        }
    }

    double t0 = NowMs();
    int result = 0;
    if (pOriginal_CellTwinTransfer) result = pOriginal_CellTwinTransfer(a1, a2, a3, a4, a5, a6, a7);
    double t1 = NowMs();

    DWORD newCell = 0;
    if (worldPtr != 0)
    {
        __try
        {
            newCell = *(DWORD*)(worldPtr + 0xAC);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            newCell = 0;
        }
    }

    LONG callNo = InterlockedIncrement(&g_twinTransfers);
    if (callNo <= kCellTwinTransferLogLimit)
    {
        InterlockedIncrement(&g_twinTransfersLogged);
        char oldName[128] = { 0 };
        char newName[128] = { 0 };
        int oldInt = 0, newInt = 0, oldCx = 0, oldCy = 0, newCx = 0, newCy = 0;
        if (g_useNames)
        {
            if (oldCell == 0)
            {
                SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(нет активной клетки)", "(no active cell)"));
            }
            else
            {
                GetCellInfoSafe(oldCell, oldName, sizeof(oldName), &oldInt, &oldCx, &oldCy);
            }
            if (newCell != 0)
            {
                GetCellInfoSafe(newCell, newName, sizeof(newName), &newInt, &newCx, &newCy);
            }
            else
            {
                SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(клетка недоступна)", "(cell unavailable)"));
            }
        }
        else
        {
            SafeCopyStr(oldName, sizeof(oldName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
            SafeCopyStr(newName, sizeof(newName), TEXT_RUEN("(имена не читаем)", "(names not read)"));
        }
        char oldLoc[64] = { 0 };
        char newLoc[64] = { 0 };
        if (oldInt) wsprintfA(oldLoc, "(Interior)");
        else        wsprintfA(oldLoc, "(%d, %d, Exterior)", oldCx, oldCy);
        if (newInt) wsprintfA(newLoc, "(Interior)");
        else        wsprintfA(newLoc, "(%d, %d, Exterior)", newCx, newCy);
        DEEP_SCAN_LOG(TEXT_RUEN("Перенос-близнец #%d: \"%s\" %s -> \"%s\" %s, %.2f мс.",
            "Twin transfer #%d: \"%s\" %s -> \"%s\" %s, %.2f ms."),
            (int)callNo, oldName, oldLoc, newName, newLoc, t1 - t0);
    }

    g_inCellTwinTransferDetour = false;
    return result;
}

// ---------------------------------------------------------------------------
// SetupLayout
// ---------------------------------------------------------------------------
static bool SetupLayout(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND:
        g_layout = kLayoutM;
        g_sites3d = kSites3dM;
        g_sites3dCount = sizeof(kSites3dM) / sizeof(kSites3dM[0]);
        return true;
    case MW_TRIBUNAL:
        g_layout = kLayoutMT;
        g_sites3d = kSites3dMT;
        g_sites3dCount = sizeof(kSites3dMT) / sizeof(kSites3dMT[0]);
        return true;
    case MW_TRIBUNAL14:
        g_layout = kLayoutMT14;
        g_sites3d = kSites3dMT14;
        g_sites3dCount = sizeof(kSites3dMT14) / sizeof(kSites3dMT14[0]);
        return true;
    case MW_BLOODMOON:
        g_layout = kLayoutMB;
        g_sites3d = kSites3dMB;
        g_sites3dCount = sizeof(kSites3dMB) / sizeof(kSites3dMB[0]);
        return true;
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// S8: детур регистратора клеток (зовётся ПОТОКОМ СТРИМЕРА после каждой успешной загрузки 3D).
static char __fastcall Detour_Registrar(void* self, void* edxUnused, void* cell)
{
    InterlockedIncrement(&g_s8RegistrarCalls);
    return pOriginal_Registrar(self, edxUnused, cell);
}

// S8: детур родного сноса клетки (sub_4BAAF0). Классифицируем, КТО сносит.
static void __stdcall Detour_NativeUnloadS8(void* cell)
{
    InterlockedIncrement(&g_s8NativeUnloads);
    DWORD_PTR ret = (DWORD_PTR)_ReturnAddress();
    if (ret >= 0x489EC0 && ret < 0x489F80)
        InterlockedIncrement(&g_s8UnloadFromRegistrar);
    else
        InterlockedIncrement(&g_s8UnloadFromOther);
    pOriginal_NativeUnloadS8(cell);
}

// InitCellLoadMonitor
// ---------------------------------------------------------------------------
void InitCellLoadMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Загрузки Клеток...", "Initializing Cell Load Monitor..."));
    if (g_cellMonitorInitialized || pOriginal_CellChange != NULL || pOriginal_Cell3D != NULL || pOriginal_CellChangeExt != NULL || pOriginal_CellTransition != NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    if (!SetupLayout())
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хуки не установлены.", "  -> ERROR: unknown engine version (mw_version=%d), hooks not installed."), (int)mw_version);
        return;
    }

    // V14: независимые включатели чтений из клеток (ищем виновника вылета
    // «Инициализация данных» при загрузке из главного меню; v13-light
    // доказал, что хуки невиновны). Дефолты = 1 (полный режим).
    g_useNames    = (GetPrivateProfileIntA("DeepScanner", "CellLoadNames", 1, ".\\Angel.ini") != 0);
    g_useRefs     = (GetPrivateProfileIntA("DeepScanner", "CellLoadRefs", 1, ".\\Angel.ini") != 0);
    g_useRegistry = (GetPrivateProfileIntA("DeepScanner", "CellLoadRegistry", 1, ".\\Angel.ini") != 0);
    if (!g_useNames || !g_useRefs || !g_useRegistry)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Чтения клеток: имена=%d refs=%d реестр=%d.", "  -> Cell reads: names=%d refs=%d registry=%d."), (int)g_useNames, (int)g_useRefs, (int)g_useRegistry);
    }

    HMODULE base = GetModuleHandleA(NULL);
    if (base == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: GetModuleHandleA(NULL) = NULL, хуки не установлены.", "  -> ERROR: GetModuleHandleA(NULL) = NULL, hooks not installed."));
        return;
    }

    // G.5: родная эвакуация клеток - только MB (адреса выверены для 1.6.1820).
    g_nativeEvictEnabled = (GetPrivateProfileIntA("DeepScanner", "NativeCellEvict", 0, ".\\Angel.ini") != 0);
    if (g_nativeEvictEnabled && mw_version == MW_BLOODMOON)
    {
        pNativeCellUnload = (NATIVE_UNLOAD_T)((unsigned char*)base + 0x0BAAF0);
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Родная эвакуация клеток ВКЛЮЧЕНА (снос = 0x%p).", "  -> Native cell eviction ENABLED (unload = 0x%p)."), (void*)pNativeCellUnload);
    }
    else
    {
        pNativeCellUnload = NULL;
        g_nativeEvictEnabled = 0;
    }
    if (g_nativeEvictEnabled)
    {
        g_nativeEvictMinAge = GetPrivateProfileIntA("DeepScanner", "NativeCellEvictMinAge", 3, ".\\Angel.ini");
        if (g_nativeEvictMinAge < 0) g_nativeEvictMinAge = 0;
        g_nativeEvictBudget = GetPrivateProfileIntA("DeepScanner", "NativeCellEvictBudget", 2, ".\\Angel.ini");
        if (g_nativeEvictBudget < 1) g_nativeEvictBudget = 1;
        if (g_nativeEvictBudget > 8) g_nativeEvictBudget = 8;
        DEEP_SCAN_LOG(TEXT_RUEN("  -> A7: MinAge=%d смен, бюджет=%d клеток/смену.", "  -> A7: MinAge=%d changes, budget=%d cells/change."), (int)g_nativeEvictMinAge, (int)g_nativeEvictBudget);
    }
    g_nativeEvictDiag = (GetPrivateProfileIntA("DeepScanner", "NativeCellEvictDiag", 0, ".\\Angel.ini") != 0);
    unsigned char* fnChange = (unsigned char*)base + g_layout.changeRva;
    unsigned char* fn3d = (unsigned char*)base + g_layout.cell3dRva;
    unsigned char* fnChangeExt = (unsigned char*)base + g_layout.changeExtRva;
    unsigned char* fnTransition = (unsigned char*)base + g_layout.transitionRva;
    unsigned char* fnDoorTransfer = (unsigned char*)base + g_layout.doorTransferRva;
    unsigned char* fnTwinTransfer = (unsigned char*)base + g_layout.twinTransferRva;

    if (!VerifyEngineBytes(fnChange, g_layout.changeSig, g_layout.changeSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (смена клетки): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (cell change): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fnChange, g_layout.changeRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (смена клетки, RVA 0x%X).", "  -> Byte verification passed (cell change, RVA 0x%X)."), g_layout.changeRva);

    if (!VerifyEngineBytes(fn3d, g_layout.cell3dSig, g_layout.cell3dSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (загрузка 3D): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (3D load): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fn3d, g_layout.cell3dRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (загрузка 3D, RVA 0x%X).", "  -> Byte verification passed (3D load, RVA 0x%X)."), g_layout.cell3dRva);

    if (!VerifyEngineBytes(fnChangeExt, g_layout.changeExtSig, g_layout.changeExtSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (смена ВНЕШНЕЙ клетки): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (EXTERIOR cell change): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fnChangeExt, g_layout.changeExtRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (смена ВНЕШНЕЙ клетки, RVA 0x%X).", "  -> Byte verification passed (EXTERIOR cell change, RVA 0x%X)."), g_layout.changeExtRva);

    if (!VerifyEngineBytes(fnTransition, g_layout.transitionSig, g_layout.transitionSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (универсальный перенос): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (universal transfer): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fnTransition, g_layout.transitionRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (универсальный перенос, RVA 0x%X).", "  -> Byte verification passed (universal transfer, RVA 0x%X)."), g_layout.transitionRva);

    if (!VerifyEngineBytes(fnDoorTransfer, g_layout.doorTransferSig, g_layout.doorTransferSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (дверной перенос): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (door transfer): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fnDoorTransfer, g_layout.doorTransferRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (дверной перенос, RVA 0x%X).", "  -> Byte verification passed (door transfer, RVA 0x%X)."), g_layout.doorTransferRva);

    if (!VerifyEngineBytes(fnTwinTransfer, g_layout.twinTransferSig, g_layout.twinTransferSigLen))
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (перенос-близнец): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (twin transfer): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), (void*)fnTwinTransfer, g_layout.twinTransferRva);
        return;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена (перенос-близнец, RVA 0x%X).", "  -> Byte verification passed (twin transfer, RVA 0x%X)."), g_layout.twinTransferRva);

    MH_STATUS st1 = MH_CreateHook((LPVOID)fnChange, (LPVOID)&Detour_CellChange, (LPVOID*)&pOriginal_CellChange);
    if (st1 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (смена клетки) = %d", "  -> ERROR: MH_CreateHook (cell change) = %d"), (int)st1);
        return;
    }
    MH_STATUS st2 = MH_CreateHook((LPVOID)fn3d, (LPVOID)&Detour_Cell3D, (LPVOID*)&pOriginal_Cell3D);
    if (st2 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (загрузка 3D) = %d", "  -> ERROR: MH_CreateHook (3D load) = %d"), (int)st2);
        return;
    }
    MH_STATUS st3 = MH_CreateHook((LPVOID)fnChangeExt, (LPVOID)&Detour_CellChangeExt, (LPVOID*)&pOriginal_CellChangeExt);
    if (st3 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (смена ВНЕШНЕЙ клетки) = %d", "  -> ERROR: MH_CreateHook (EXTERIOR cell change) = %d"), (int)st3);
        return;
    }
    MH_STATUS st4 = MH_CreateHook((LPVOID)fnTransition, (LPVOID)&Detour_CellTransition, (LPVOID*)&pOriginal_CellTransition);
    if (st4 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (универсальный перенос) = %d", "  -> ERROR: MH_CreateHook (universal transfer) = %d"), (int)st4);
        return;
    }
    MH_STATUS st5 = MH_CreateHook((LPVOID)fnDoorTransfer, (LPVOID)&Detour_CellDoorTransfer, (LPVOID*)&pOriginal_CellDoorTransfer);
    if (st5 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (дверной перенос) = %d", "  -> ERROR: MH_CreateHook (door transfer) = %d"), (int)st5);
        return;
    }
    MH_STATUS st6 = MH_CreateHook((LPVOID)fnTwinTransfer, (LPVOID)&Detour_CellTwinTransfer, (LPVOID*)&pOriginal_CellTwinTransfer);
    if (st6 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook (перенос-близнец) = %d", "  -> ERROR: MH_CreateHook (twin transfer) = %d"), (int)st6);
        return;
    }
    st1 = MH_EnableHook((LPVOID)fnChange);
    st2 = MH_EnableHook((LPVOID)fn3d);
    st3 = MH_EnableHook((LPVOID)fnChangeExt);
    st4 = MH_EnableHook((LPVOID)fnTransition);
    st5 = MH_EnableHook((LPVOID)fnDoorTransfer);
    st6 = MH_EnableHook((LPVOID)fnTwinTransfer);
    if (st1 != MH_OK || st2 != MH_OK || st3 != MH_OK || st4 != MH_OK || st5 != MH_OK || st6 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook = %d / %d / %d / %d / %d / %d", "  -> ERROR: MH_EnableHook = %d / %d / %d / %d / %d / %d"), (int)st1, (int)st2, (int)st3, (int)st4, (int)st5, (int)st6);
        return;
    }

    if (!g_cellLockReady)
    {
        InitializeCriticalSection(&g_cellLock);
        g_cellLockReady = true;
    }

    InterlockedExchange(&g_cellChanges, 0);
    InterlockedExchange(&g_extCellChanges, 0);
    InterlockedExchange(&g_cellChangeSame, 0);
    InterlockedExchange(&g_cell3dCalls, 0);
    InterlockedExchange(&g_cell3dRepeats, 0);
    InterlockedExchange(&g_cell3dLoads, 0);
    InterlockedExchange(&g_cell3dLogged, 0);
    InterlockedExchange(&g_cellChangeLogged, 0);
    InterlockedExchange(&g_cellRefsTotal, 0);
    InterlockedExchange(&g_cellPtrReuse, 0);
    InterlockedExchange(&g_allCellTransitions, 0);
    InterlockedExchange(&g_transNested, 0);
    InterlockedExchange(&g_transInteriorBranch, 0);
    InterlockedExchange(&g_transExteriorBranch, 0);
    InterlockedExchange(&g_transUnclassified, 0);
    InterlockedExchange(&g_transLogged, 0);
    InterlockedExchange(&g_pendingCClassified, 0);
    InterlockedExchange(&g_doorTransfers, 0);
    InterlockedExchange(&g_doorInitCalls, 0);
    InterlockedExchange(&g_doorTransfersLogged, 0);
    InterlockedExchange(&g_twinTransfers, 0);
    InterlockedExchange(&g_twinTransfersLogged, 0);
    InterlockedExchange(&g_nativeEvictCalls, 0);
    InterlockedExchange(&g_nativeEvictedCells, 0);
    InterlockedExchange(&g_nativeEvictSkipped, 0);
    InterlockedExchange(&g_nativeEvictSkippedLoad, 0);
    InterlockedExchange(&g_nativeEvictTooYoung, 0);
    for (int i = 0; i < 512; ++i) g_slotLastSeen[i] = 0;
    InterlockedExchange(&g_s8RegistrarCalls, 0);
    InterlockedExchange(&g_s8NativeUnloads, 0);
    InterlockedExchange(&g_s8UnloadFromRegistrar, 0);
    InterlockedExchange(&g_s8UnloadFromOther, 0);
    InterlockedExchange(&g_cellCount, 0);
    for (int i = 0; i < K_MAX_SITES; ++i)
    {
        InterlockedExchange(&g_siteLoads[i], 0);
        InterlockedExchange(&g_siteMs[i], 0);
    }
    InterlockedExchange(&g_siteUnknownLoads, 0);
    InterlockedExchange(&g_siteUnknownMs, 0);
    InterlockedExchange(&g_siteOutsideLoads, 0);
    InterlockedExchange(&g_siteOutsideMs, 0);

    g_cellMonitorInitialized = true;
        if ((g_nativeEvictEnabled || g_nativeEvictDiag) && mw_version == MW_BLOODMOON)
    {
        unsigned char* fnReg = (unsigned char*)base + 0x89EC0;
        unsigned char* fnUnload = (unsigned char*)base + 0xBAAF0;
        if (VerifyEngineBytes(fnReg, kS8RegistrarSig, 16) && VerifyEngineBytes(fnUnload, kS8UnloadSig, 12))
        {
            MH_STATUS s8a = MH_CreateHook((LPVOID)fnReg, (LPVOID)&Detour_Registrar, (LPVOID*)&pOriginal_Registrar);
            MH_STATUS s8b = MH_CreateHook((LPVOID)fnUnload, (LPVOID)&Detour_NativeUnloadS8, (LPVOID*)&pOriginal_NativeUnloadS8);
            if (s8a == MH_OK && s8b == MH_OK)
            {
                MH_EnableHook((LPVOID)fnReg);
                MH_EnableHook((LPVOID)fnUnload);
                DEEP_SCAN_LOG(TEXT_RUEN("  -> S8-диагностика ВКЛЮЧЕНА (регистратор 0x%X, снос 0x%X).", "  -> S8 diagnostics ENABLED (registrar 0x%X, unload 0x%X)."), 0x89EC0, 0xBAAF0);
            }
            else
            {
                DEEP_SCAN_LOG(TEXT_RUEN("  -> S8-диагностика: ошибка хука = %d/%d.", "  -> S8 diagnostics: hook error = %d/%d."), (int)s8a, (int)s8b);
            }
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> S8-диагностика: сигнатуры не совпали, хуки НЕ установлены.", "  -> S8 diagnostics: signatures did not match, hooks NOT installed."));
        }
    }

    DEEP_SCAN_LOG(TEXT_RUEN("  -> 6 хуков установлены (смена клетки 0x%X, загрузка 3D 0x%X, смена ВНЕШНЕЙ клетки 0x%X, универсальный перенос 0x%X, дверной перенос 0x%X, перенос-близнец 0x%X). Монитор Загрузки Клеток активен.", "  -> 6 hooks installed (cell change 0x%X, 3D load 0x%X, EXTERIOR cell change 0x%X, universal transfer 0x%X, door transfer 0x%X, twin transfer 0x%X). Cell Load Monitor active."), g_layout.changeRva, g_layout.cell3dRva, g_layout.changeExtRva, g_layout.transitionRva, g_layout.doorTransferRva, g_layout.twinTransferRva);
}

// ---------------------------------------------------------------------------
// ShutdownCellLoadMonitor
// ---------------------------------------------------------------------------
void ShutdownCellLoadMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Загрузки Клеток...", "Shutting down Cell Load Monitor..."));
    if (g_cellMonitorInitialized)
    {
        HMODULE base = GetModuleHandleA(NULL);
        if (base != NULL)
        {
            LPVOID fnChange = (LPVOID)((unsigned char*)base + g_layout.changeRva);
            LPVOID fn3d = (LPVOID)((unsigned char*)base + g_layout.cell3dRva);
            LPVOID fnChangeExt = (LPVOID)((unsigned char*)base + g_layout.changeExtRva);
            LPVOID fnTransition = (LPVOID)((unsigned char*)base + g_layout.transitionRva);
            LPVOID fnDoorTransfer = (LPVOID)((unsigned char*)base + g_layout.doorTransferRva);
            LPVOID fnTwinTransfer = (LPVOID)((unsigned char*)base + g_layout.twinTransferRva);
            MH_DisableHook(fnChange);
            MH_RemoveHook(fnChange);
            MH_DisableHook(fn3d);
            MH_RemoveHook(fn3d);
            MH_DisableHook(fnChangeExt);
            MH_RemoveHook(fnChangeExt);
            MH_DisableHook(fnTransition);
            MH_RemoveHook(fnTransition);
            MH_DisableHook(fnDoorTransfer);
            MH_RemoveHook(fnDoorTransfer);
            MH_DisableHook(fnTwinTransfer);
            MH_RemoveHook(fnTwinTransfer);
            if (pOriginal_Registrar != NULL)
            {
                MH_DisableHook((LPVOID)((unsigned char*)base + 0x89EC0));
                MH_RemoveHook((LPVOID)((unsigned char*)base + 0x89EC0));
                pOriginal_Registrar = NULL;
            }
            if (pOriginal_NativeUnloadS8 != NULL)
            {
                MH_DisableHook((LPVOID)((unsigned char*)base + 0xBAAF0));
                MH_RemoveHook((LPVOID)((unsigned char*)base + 0xBAAF0));
                pOriginal_NativeUnloadS8 = NULL;
            }
        }
        pOriginal_CellChange = NULL;
        pOriginal_Cell3D = NULL;
        pOriginal_CellChangeExt = NULL;
        pOriginal_CellTransition = NULL;
        pOriginal_CellDoorTransfer = NULL;
        pOriginal_CellTwinTransfer = NULL;
        pNativeCellUnload = NULL;
        g_cellMonitorInitialized = false;
    }

    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ КЛЕТОЧНОЙ СЕССИИ: смен активной клетки (интерьер) = %d, смен ВНЕШНЕЙ клетки = %d (повторный вход в ту же = %d), вызовов 3D = %d (повторных с готовым кэшем = %d), реальных загрузок 3D = %d, уникальных клеток = %d, переиспользований адреса = %d, сумма референсов = %d. Родная эвакуация (G.5): запусков = %d, выгружено клеток = %d, пропущено (в сетке) = %d, пропущено (молодые) = %d, пропущено (загрузка) = %d.",
        "CELL SESSION SUMMARY: active cell changes (interior) = %d, EXTERIOR cell changes = %d (re-entries into same cell = %d), 3D calls = %d (repeats with ready cache = %d), real 3D loads = %d, unique cells = %d, address reuses = %d, total references = %d. Native eviction (G.5): runs = %d, cells evicted = %d, skipped (in grid) = %d, skipped (too young) = %d, skipped (loading) = %d."),
        (int)g_cellChanges, (int)g_extCellChanges, (int)g_cellChangeSame,
        (int)g_cell3dCalls, (int)g_cell3dRepeats, (int)g_cell3dLoads,
        (int)g_cellCount, (int)g_cellPtrReuse, (int)g_cellRefsTotal,
        (int)g_nativeEvictCalls, (int)g_nativeEvictedCells, (int)g_nativeEvictSkipped,
        (int)g_nativeEvictTooYoung, (int)g_nativeEvictSkippedLoad);
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ УНИВЕРСАЛЬНОГО ПЕРЕНОСА (хук C): всего смен клетки = %d (ветка интерьер = %d, ветка экстерьер = %d), вложенных/повторных входов = %d, неклассифицированных = %d.",
        "UNIVERSAL TRANSITION SUMMARY (hook C): total cell changes = %d (interior branch = %d, exterior branch = %d), nested/re-entry calls = %d, unclassified = %d."),
        (int)g_allCellTransitions, (int)g_transInteriorBranch, (int)g_transExteriorBranch,
        (int)g_transNested, (int)g_transUnclassified);
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ ДВЕРНОГО ПЕРЕНОСА (хук D): переходов = %d, инициализаций дверных объектов (шум) = %d, залогировано = %d.",
        "DOOR TRANSFER SUMMARY (hook D): transitions = %d, door object initializations (noise) = %d, logged = %d."),
        (int)g_doorTransfers, (int)g_doorInitCalls, (int)g_doorTransfersLogged);
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ ПЕРЕНОСА-БЛИЗНЕЦА (хук E): всего = %d, залогировано = %d.",
        "TWIN TRANSFER SUMMARY (hook E): total = %d, logged = %d."),
        (int)g_twinTransfers, (int)g_twinTransfersLogged);
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГО ПЕРЕХОДОВ (C+D+E): %d (C = %d, D = %d, E = %d).",
        "TOTAL TRANSITIONS (C+D+E): %d (C = %d, D = %d, E = %d)."),
        (int)(g_allCellTransitions + g_doorTransfers + g_twinTransfers),
        (int)g_allCellTransitions, (int)g_doorTransfers, (int)g_twinTransfers);
    DEEP_SCAN_LOG(TEXT_RUEN("S8-диагностика: регистратор вызовов = %d, родных сносов = %d (из регистратора = %d, из прочих путей = %d).",
        "S8 diagnostics: registrar calls = %d, native unloads = %d (from registrar = %d, from other paths = %d)."),
        (int)g_s8RegistrarCalls, (int)g_s8NativeUnloads, (int)g_s8UnloadFromRegistrar, (int)g_s8UnloadFromOther);

    // Частота загрузок 3D ПО САЙТАМ. Счётчики детур B наполнял атомарно
    // (прямые логи оттуда ненадёжны — печатаем отсюда, из главного потока).
    if ((int)g_cell3dLoads > 0)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  Источники загрузок 3D (сайт: загрузок, суммарно мс, в среднем мс):", "  3D load sources (site: loads, total ms, average ms):"));
        for (size_t i = 0; i < g_sites3dCount && i < K_MAX_SITES; ++i)
        {
            LONG loads = g_siteLoads[i];
            LONG msSum = g_siteMs[i];
            if (loads > 0)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("    RVA 0x%X %s: %d, %d мс, ~%d мс/шт", "    RVA 0x%X %s: %d, %d ms, ~%d ms/item"),
                    g_sites3d[i].rva, TEXT_RUEN(g_sites3d[i].role, g_sites3d[i].roleEn), (int)loads, (int)msSum,
                    (int)(msSum / loads));
            }
        }
        if (g_siteUnknownLoads > 0)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("    прочие сайты (вне карты): %d, %d мс, ~%d мс/шт", "    other sites (off the map): %d, %d ms, ~%d ms/item"),
                (int)g_siteUnknownLoads, (int)g_siteUnknownMs,
                (int)(g_siteUnknownMs / g_siteUnknownLoads));
        }
        if (g_siteOutsideLoads > 0)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("    вне образа игры (сайт не определён): %d, %d мс, ~%d мс/шт", "    outside the game image (site unknown): %d, %d ms, ~%d ms/item"),
                (int)g_siteOutsideLoads, (int)g_siteOutsideMs,
                (int)(g_siteOutsideMs / g_siteOutsideLoads));
        }
    }

    // ТОП-10 по входам.
    LONG n = g_cellCount;
    if (n > K_MAX_CELLS) n = K_MAX_CELLS;
    int order[K_MAX_CELLS];
    for (LONG i = 0; i < n; ++i) order[i] = (int)i;
    for (LONG i = 0; i < n; ++i)
    {
        for (LONG j = i + 1; j < n; ++j)
        {
            if (g_cells[order[j]].visits > g_cells[order[i]].visits)
            {
                int t = order[i]; order[i] = order[j]; order[j] = t;
            }
        }
    }
    LONG topN = (n > 10) ? 10 : n;
    DEEP_SCAN_LOG(TEXT_RUEN("  Клетки по входам (ТОП-%d из %d):", "  Cells by visits (TOP-%d of %d):"), (int)topN, (int)n);
    for (LONG i = 0; i < topN; ++i)
    {
        CellRec* r = &g_cells[order[i]];
        DEEP_SCAN_LOG(TEXT_RUEN("    \"%s\" (%d, %d, %s): входов = %d, загрузок 3D = %d, %s", "    \"%s\" (%d, %d, %s): visits = %d, 3D loads = %d, %s"),
            r->name, r->cx, r->cy, r->interior ? "Interior" : "Exterior",
            (int)r->visits, (int)r->loads3d, r->alive ? TEXT_RUEN("ЖИВА", "ALIVE") : TEXT_RUEN("выгружена", "unloaded"));
    }

    // Список невыгруженных (живых) клеток на момент выхода.
    LONG aliveCount = 0;
    for (LONG i = 0; i < n; ++i)
    {
        if (g_cells[i].alive) ++aliveCount;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  НЕВЫГРУЖЕННЫХ КЛЕТОК НА МОМЕНТ ВЫХОДА: %d (первые 20):", "  CELLS NOT UNLOADED AT EXIT: %d (first 20):"), (int)aliveCount);
    LONG shown = 0;
    for (LONG i = 0; i < n && shown < 20; ++i)
    {
        if (g_cells[i].alive)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("    ЖИВА: \"%s\" (%d, %d, %s), входов = %d, загрузок 3D = %d", "    ALIVE: \"%s\" (%d, %d, %s), visits = %d, 3D loads = %d"),
                g_cells[i].name, g_cells[i].cx, g_cells[i].cy,
                g_cells[i].interior ? "Interior" : "Exterior",
                (int)g_cells[i].visits, (int)g_cells[i].loads3d);
            ++shown;
        }
    }

    if (g_cellLockReady)
    {
        DeleteCriticalSection(&g_cellLock);
        g_cellLockReady = false;
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Загрузки Клеток отключен.", "Cell Load Monitor shut down."));
}
/////////////////////////////////////////////////////////////////////////////

// ---------------------------------------------------------------------------
// Геттеры атомарных счётчиков для анализаторов (MemoryLeakAnalyzer).
// ---------------------------------------------------------------------------
long CellLoadMonitor_GetChangeCount()
{
    return (long)g_cellChanges;
}

long CellLoadMonitor_Get3dLoadCount()
{
    return (long)g_cell3dLoads;
}

long CellLoadMonitor_GetAllTransitionCount()
{
    return (long)(g_allCellTransitions + g_doorTransfers + g_twinTransfers);
}
