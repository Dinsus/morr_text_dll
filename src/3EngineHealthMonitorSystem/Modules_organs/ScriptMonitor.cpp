// src/3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include "mw_layout.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/ScriptMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/MemoryMonitor.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/SaveLoadMonitor.h"
#include "MinHook.h"

// Фаза 4.4e: хук ТИКА скрипт-машины (а не входа интерпретатора).
// Карта адресов - docs/health-engine/04-engine-map.md.
//
// ИСТОРИЯ (крахи 4.4-4.4d на загрузке сейва, MTB 1.6.1820):
//  4.4a/b: хук входа interp 0x4FDB00 с 4 лишними push -> разъезд стека (retn 0). ФИКС: bare-вызов.
//  4.4c: имя скрипта читалось как указатель слота this+16, а там ИНЛАЙН-буфер имени
//        (в дампе 11232 слот содержал ASCII "alum" = 0x6C756D61) -> AV. ФИКС: инлайн-чтение.
//  4.4d: LogAngel -> OutputDebugStringA -> RaiseException(0x40010006) в потоке загрузки
//        без SEH убивал процесс. ФИКС: OutputDebugStringA убран из логгера.
//  4.4e: даже ГОЛЫЙ прокси-детур на входе interp валил игру в call sub_47E720 цикла
//        0x40FC40 (дампы 16928/24508: eip=0x40FC6A, esp=0x1B0004, 0xC0000409; вторичные
//        дампы: eip=0x1B0004 - прыжок в стек). Патч САМОЙ горячей функции VM небезопасен.
// РЕШЕНИЕ 4.4e: хук перенесён НА ВХОД ФУНКЦИИ-ТИКА:
//  - интерпретатор НЕ патчится вообще (никакого трамплина на горячем коде);
//  - замеряется ЦЕЛЫЙ прогон (тик) скрипт-машины - ровно то, что нужно для
//    детекции зависаний скриптов (цель 4.4 «бесконечные циклы»).
// this = глобальный объект скрипт-машины.
// ВАЖНО (исправлено 21.11.2026, после геймплей-теста MTB 10:32: 1 тик за 4 мин):
//  - 1.6.1820: настоящий мировой тик = sub_40F610 (VA 0x40F610, RVA 0xF610),
//    вызывается ИЗ ГЛАВНОГО ЦИКЛА sub_41AAF0 (0x41aba5) каждый активный кадр;
//    локальные скрипты крутит через ПОЛНЫЙ интерпретатор sub_5028A0.
//    Прежняя цель sub_40FC40 = НЕ тик, а редкий резолв-цикл (продолжение пауз
//    через sub_4FDB00 + резолв ссылок глобальных sub_4B9180) - отсюда 1 срабатывание.
//  - 1.2.0722 = sub_40F5E0 (VA 0x40F5E0, RVA 0xF5E0)
//  - 1.3.1029 = sub_40F5F0 (VA 0x40F5F0, RVA 0xF5F0)
//  - 1.4.1313 = sub_40F630 (VA 0x40F630, RVA 0xF630)
//
// ================== ФАЗА G.2 (HealthEngine3, принято к расширению) ==================
// §5.7: «Расширить: имя скрипта, имя команды/инструкции, число активных скриптов
//       в тике, детект скриптов не выгруженных при Load».
// ИНТЕРПРЕТАТОР НЕ ПАТЧИТСЯ (урок 4.4e). Вместо него добавлены ТРИ НЕ-ГОРЯЧИХ хука
// (все адреса/сигнатуры валидированы в IDA 1.2.0722/1.3.1029/1.4.1313/1.6.1820 21.11.2026):
//
// 1) ИНИЦИАЛИЗАТОР КОНТЕКСТА (запуск скрипта; вызывается при СТАРТЕ, не на каждый кадр):
//    - 1.2.0722: sub_4F4C30 (VA 0x4F4C30, RVA 0xF4C30), thiscall(this=контекст, hdr, lenCode, data, runNow)
//    - 1.3.1029: sub_4F85D0 (VA 0x4F85D0, RVA 0xF85D0)
//    - 1.4.1313: sub_4FACA0 (VA 0x4FACA0, RVA 0xFACA0)
//    - 1.6.1820: sub_4FDA40 (VA 0x4FDA40, RVA 0xFDA40)
//    Сигнатура входа ОБЩАЯ (16 б): 53 55 8B E9 8B 45 50 56 8B 74 24 10 57 8D 7D 10
//    Внутри: qmemcpy(this+4, a2, 0x34) - после оригинала имя скрипта лежит ИНЛАЙН на
//    this+0x10 (ScriptHeader.name[32], первое поле). Читается КОПИРОВАНИЕМ (урок 4.4c).
//    Из него: имя запускаемого скрипта + счётчик запусков на имя (частота).
//
// 2) ОБРАБОТЧИК ОШИБОК СКРИПТОВ (вызывается ТОЛЬКО при ошибке; не горячий):
//    - 1.2.0722: sub_4F4BB0 (VA 0x4F4BB0, RVA 0xF4BB0)
//    - 1.3.1029: sub_4F8550 (VA 0x4F8550, RVA 0xF8550)
//    - 1.4.1313: sub_4FAC20 (VA 0x4FAC20, RVA 0xFAC20)
//    - 1.6.1820: sub_4FD9C0 (VA 0x4FD9C0, RVA 0xFD9C0)
//    Сигнатура входа ОБЩАЯ (16 б): 8B 4C 24 08 81 EC 04 01 00 00 8D 84 24 10 01 00
//    cdecl varargs: (int a1=контекст, const char* fmt, ...) - vsprintf+печать, *(a1+60)=0,
//    флаг ошибки byte_* = 1. В 1.6 все 5 коллеров зовут ровно с 4 аргументами
//    (контекст, fmt, id, имя). Детур объявлен с 8 аргументами и пересылает все 8:
//    vsprintf читает ровно столько, сколько спецификаторов в fmt, лишние не читаются.
//    Даёт ТОЧНОЕ имя скрипта (a1+0x10) + текст ошибки (fmt).
//
// 3) ВОССТАНОВЛЕНИЕ КОНТЕКСТА ИЗ СЕЙВА (десериализатор; ловит ЛЮБУЮ загрузку сейва,
//    в т.ч. из главного меню - то, что load-хук движка не видит):
//    - 1.2.0722: sub_4F6560 (VA 0x4F6560, RVA 0xF6560)
//    - 1.3.1029: sub_4FA280 (VA 0x4FA280, RVA 0xFA280)
//    - 1.4.1313: sub_4FC950 (VA 0x4FC950, RVA 0xFC950)
//    - 1.6.1820: sub_4FF700 (VA 0x4FF700, RVA 0xFF700)
//    Сигнатура входа ОБЩАЯ (16 б): 83 EC 20 56 57 8B 7C 24 2C 8B F1 8B CF C6 44 24
//    thiscall(this=контекст, buffer). Читает ScriptHeader из файла сейва в this+0x10
//    (имя скрипта - для «восстановлен из сейва» + счётчик), 'SCPT'-проверка, sub_4FF450.
//    Коллеры через vtable (только xref из .rdata), так что адрес стабилен.
//
// 4) ДЕТЕКТ «ПЕРЕЖИЛИ LOAD» БЕЗ ХУКА ЗАГРУЗКИ (важный урок 21.11.2026):
//    Load-хук движка (M 0xBE270 / MT 0xBFEC0 / MT14 0xC2450 / MB 0xC4800, SEH-прологи ниже для справки)
//    НЕ СТАВИМ: эту точку уже хукает MemoryMonitor, а повторный перехват невозможен
//    (MH_ERROR_NOT_EXECUTABLE). Ручная цепочка поверх чужого перехвата (сохранение 5
//    байт в буфер + push/ret-стаб) ВАЛИЛА ВСЕ ВНУТРИИГРОВЫЕ ЗАГРУЗКИ (Esc/F9) на 1.6 -
//    вылет сразу после снапшота, механизм не найден, слой удалён. Загрузку детектим
//    по СЕРИИ «Восстановлен из сейва» (п.3): между тиками вырастает g_scriptRestored,
//    первый тик после серии сравнивает имена активных скриптов со снапшотом имён
//    ПРОШЛОГО тика (g_lastTickNames) -> «пережили Load» + максимум за сессию.
//
// ДОПОЛНИТЕЛЬНО В ДЕТУРЕ ТИКА (после оригинала, только чтения):
//  - число активных скриптов: IteratedList.count списков машины (см. ActiveScriptLists);
//  - флаг ошибки VM (byte_*) и глобал последнего опкода (dword_*) -> имя команды
//    из таблиц имён команд движка (для медленных тиков и зависаний).
//
// ТАБЛИЦЫ ИМЁН КОМАНД (VA; имя = *(const char**)(таблица + 12*(опкод - базовый))):
//   1.2.0722: off_79A810 (опкоды 256..321, RVA 0x39A810), off_79AB28 (4096..4489, RVA 0x39AB28)
//   1.3.1029: off_79FC48 (256..321, RVA 0x39FC48), off_79FF60 (4096..4530, RVA 0x39FF60)
//   1.4.1313: off_7A0D58 (256..321, RVA 0x3A0D58), off_7A1070 (4096..4530, RVA 0x3A1070)
//   1.6.1820: off_7A9228 (256..321, RVA 0x3A9228), off_7A9540 (4096..4540, RVA 0x3A9540)
//   Проверено: 1.6 опкод 256 = "Begin", 258 = "Short", 4096 = "MessageBox", 4097 = "GetDistance".
//
// ГЛОБАЛЫ VM (RVA от базы exe):
//   машина:  M 0x3B679C / MT 0x3BCE1C / MT14 0x3BE11C / MB 0x3C67DC
//   мир:     M 0x3B67A0 / MT 0x3BCE20 / MT14 0x3BE120 / MB 0x3C67E0
//   опкод:   M 0x39A7AC / MT 0x39FBE4 / MT14 0x3A0CF4 / MB 0x3A91C4
//   фл.ош.:  M 0x3BEAD8 / MT 0x3C5250 / MT14 0x3C6550 / MB 0x3CEC10
//
// ОГРАНИЧЕНИЕ (задокументировано честно): имя скрипта, РАБОТАЮЩЕГО В ДАННЫЙ МОМЕНТ
// внутри тика, безопасно не достать (глобал контекста есть только у CompileAndRun;
// интерпретатор не патчим - урок 4.4c/4.4e). При зависании логируем имя ПОСЛЕДНЕГО
// стартовавшего скрипта + последнюю команду VM (глобал опкода жив и при зависании).

// Сигнатура входа МИРОВОГО ТИКА sub_40F610 (1.6.1820, 24 байта, SEH-пролог).
// ВАЖНО (разбор 21.11.2026): в 1.6 настоящий тик скриптов - sub_40F610 (VA 0x40F610,
// RVA 0xF610), вызывается ИЗ ГЛАВНОГО ЦИКЛА sub_41AAF0 (0x41aba5, сам цикл - из
// _WinMain@16 0x41722d) каждый активный кадр. Он крутит ЛОКАЛЬНЫЕ скрипты через
// ПОЛНЫЙ интерпретатор sub_5028A0. Прежняя цель sub_40FC40 - это НЕ тик, а редкий
// резолв-цикл (продолжение пауз + резолв ссылок глобальных скриптов), потому на
// геймплее MTB хукалось 1 срабатывание за 4 минуты (подтверждено логом 10:32).
// Глобальные скрипты в 1.6 крутит отдельный sub_40FBE0 (список машина+0x338).
//   64 a1 00 00 00 00 6a ff 68 50 84 72 00 50 64 89 25 00 00 00 00 83 ec 08
static const unsigned char kScriptTickSigMTB[24] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF,
    0x68, 0x50, 0x84, 0x72, 0x00, 0x50, 0x64, 0x89,
    0x25, 0x00, 0x00, 0x00, 0x00, 0x83, 0xEC, 0x08
};

// Сигнатуры входа тика 1.2.0722 / 1.3.1029 (27 байт каждая; различаются только
// адресом SEH-хэндлера - маски VerifyEngineBytes не поддерживает, сигнатуры точные):
//   1.2.0722: 64 a1 00 00 00 00 6a ff 68 40 29 71 00 50 64 89 25 00 00 00 00 83 ec 08 56 8b f1
//   1.3.1029: 64 a1 00 00 00 00 6a ff 68 f0 f1 71 00 50 64 89 25 00 00 00 00 83 ec 08 56 8b f1
static const unsigned char kScriptTickSigM[27] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68,
    0x40, 0x29, 0x71, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
    0x00, 0x00, 0x00, 0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1
};
static const unsigned char kScriptTickSigMT[27] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68,
    0xF0, 0xF1, 0x71, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
    0x00, 0x00, 0x00, 0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1
};
// 1.4.1313 (SEH 0x721F30, docs/phase-mt/tribunal-1.4.1313-layout.md §5)
static const unsigned char kScriptTickSigMT14[27] = {
    0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x6A, 0xFF, 0x68,
    0x30, 0x1F, 0x72, 0x00, 0x50, 0x64, 0x89, 0x25, 0x00,
    0x00, 0x00, 0x00, 0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1
};

// Общая сигнатура входа инициализатора контекста (16 байт, все 4 версии):
static const unsigned char kScriptInitSig[16] = {
    0x53, 0x55, 0x8B, 0xE9, 0x8B, 0x45, 0x50, 0x56,
    0x8B, 0x74, 0x24, 0x10, 0x57, 0x8D, 0x7D, 0x10
};

// Общая сигнатура входа обработчика ошибок скриптов (16 байт, все 4 версии):
static const unsigned char kScriptErrSig[16] = {
    0x8B, 0x4C, 0x24, 0x08, 0x81, 0xEC, 0x04, 0x01,
    0x00, 0x00, 0x8D, 0x84, 0x24, 0x10, 0x01, 0x00
};

// ВАЖНЫЙ УРОК 21.11.2026: load-хук (0x4C4800 и аналоги) УБРАН НАМЕРЕННО.
// 1) Эту точку уже хукает MemoryMonitor; MinHook не ставит второй хук на цель,
//    а наша ручная цепочка поверх (сохранение чужих 5 байт в буфер + push/ret-стаб)
//    ВАЛИЛА ВСЕ ВНУТРИИГРОВЫЕ ЗАГРУЗКИ (Esc/F9) на 1.6 — вылет сразу после снапшота.
//    Проверено экспериментом: на версии без цепочки Esc-загрузка работает,
//    с цепочкой — мгновенный вылет. Причина не найдена до конца, но слой опасен.
// 2) Детект «пережили Load» перенесён в тик: сравнение имён последнего тика
//    с первым тиком после серии «Восстановлен из сейва» (см. Detour_ScriptTick).
// SEH-прологи загрузчика игры оставлены для справки (НЕ используются):
//   1.2.0722: 64 a1 00 00 00 00 6a ff 68 c3 6b 71 00 50 64 89
//   1.3.1029: 64 a1 00 00 00 00 6a ff 68 c3 34 72 00 50 64 89
//   1.6.1820: 64 a1 00 00 00 00 6a ff 68 13 c9 72 00 50 64 89

// Общая сигнатура входа ДЕСЕРИАЛИЗАТОРА КОНТЕКСТА скрипта (16 байт, все 4 версии).
// Вызывается при ЛЮБОЙ загрузке сейва (в т.ч. из главного меню - в отличие от
// load-хука 0x4C4800, который ловит только внутриигровую загрузку Esc/F9).
// Восстанавливает контекст из файла: читает ScriptHeader прямо в this+0x10
// (имя скрипта), проверяет 'SCPT' (0x53435054), зовёт sub_4FF450 (реинициализация).
//   M sub_4F6560 (RVA 0xF6560) / MT sub_4FA280 (RVA 0xFA280) / MT14 sub_4FC950 (RVA 0xFC950) / MB sub_4FF700 (RVA 0xFF700)
static const unsigned char kScriptRestoreSig[16] = {
    0x83, 0xEC, 0x20, 0x56, 0x57, 0x8B, 0x7C, 0x24,
    0x2C, 0x8B, 0xF1, 0x8B, 0xCF, 0xC6, 0x44, 0x24
};

// int __thiscall sub_40F610(void* this) - МИРОВОЙ ТИК 1.6 (коллеры: mov ecx, dword_7C67DC; call из sub_41AAF0).
typedef int(__fastcall* SCRIPT_TICK_T)(void* self, void* edxUnused);
static SCRIPT_TICK_T pOriginal_ScriptTick = NULL;

// char __thiscall init(void* this=контекст, const void* hdr, const void* lenCode, const void* data, char runNow)
typedef char(__fastcall* SCRIPT_INIT_T)(void* self, void* edxUnused, const void* hdr, const void* lenCode, const void* data, char runNow);
static SCRIPT_INIT_T pOriginal_ScriptInit = NULL;

// char __cdecl err(int a1=контекст, const char* fmt, ...) - пересылаем 8 аргументов
typedef char(__cdecl* SCRIPT_ERR_T)(int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8);
static SCRIPT_ERR_T pOriginal_ScriptError = NULL;

// char __thiscall restore(void* this=контекст, int buffer) - десериализация контекста при load
typedef char(__fastcall* SCRIPT_RESTORE_T)(void* self, void* edxUnused, int buffer);
static SCRIPT_RESTORE_T pOriginal_ScriptRestore = NULL;

static volatile bool g_scriptMonitorInitialized = false;
static volatile bool g_inScriptDetour = false;  // НЕ __declspec(thread)! (урок 1.2g)
static volatile bool g_inInitDetour = false;
static volatile bool g_inErrDetour = false;
static volatile bool g_inRestoreDetour = false;
static volatile LONG g_scriptCalls = 0;   // всего тиков скрипт-машины
static volatile LONG g_scriptSlow = 0;    // > kScriptSlowMs
static volatile LONG g_scriptHangs = 0;   // > kScriptMaxMs (подозрение на вечный цикл)
static volatile LONG g_scriptLogged = 0;  // детальных логов выдано
static volatile LONG g_scriptStarts = 0;  // запусков скриптов (через init-хук)
static volatile LONG g_scriptErrors = 0;  // ошибок скриптов (через err-хук)
static volatile LONG g_scriptLoads = 0;   // загрузок игры (по сериям восстановления из сейва)
static volatile LONG g_scriptRestored = 0;// контекстов, восстановленных из сейва (restore-хук)
static volatile LONG g_maxActive = 0;     // максимум активных скриптов в тике
static volatile LONG g_initLogged = 0;
static volatile LONG g_errLogged = 0;
static volatile LONG g_restoreLogged = 0;
static LARGE_INTEGER g_qpcFreq;
static volatile bool g_qpcReady = false;

static char g_lastScriptName[32] = "";    // имя последнего СТАРТОВАВШЕГО скрипта
static volatile DWORD g_lastOpcode = 0;   // последний опкод VM (читается после тика)
static char g_lastTickNames[64][32];      // имена активных скриптов в ПОСЛЕДНЕМ тике
static int g_lastTickCount = 0;           // сколько имён в g_lastTickNames
static volatile LONG g_prevRestored = 0;  // g_scriptRestored на момент прошлого тика
static volatile LONG g_maxSurvived = 0;   // максимум скриптов, переживших загрузку
static DWORD g_lastListProbeTick = 0;       // G.10.27: время последнего обхода списков скриптов
static int g_lastActiveCount = 0;           // G.10.27: последнее известное число активных скриптов

static const LONG kScriptLogLimit = 50;      // первые N тиков логируются детально
static const LONG kScriptSlowLogLimit = 100; // лимит логов медленных тиков
static const LONG kScriptHangLogLimit = 20;  // лимит логов зависаний
static const LONG kScriptInitLogLimit = 50;  // лимит логов стартов скриптов
static const LONG kScriptErrLogLimit = 100;  // лимит логов ошибок
static const LONG kScriptRestoreLogLimit = 50; // лимит логов восстановленных из сейва
static const DWORD kScriptSlowMs = 100;      // «медленный» тик
static const DWORD kScriptMaxMs = 3000;      // «подозрение на бесконечный цикл»
static const DWORD kScriptListProbeMs = 500;  // G.10.27: период обхода списков скриптов (не каждый кадр)

// Реестр запусков по имени скрипта (частота стартов)
#define K_MAX_START_NAMES 64
struct StartReg { char name[32]; LONG starts; };
static StartReg g_startReg[K_MAX_START_NAMES];
static volatile LONG g_startRegCount = 0;
static SRWLOCK g_startRegLock = SRWLOCK_INIT; // G.10.110: защита реестра запусков

/////////////////////////////////////////////////////////////////////////////
// Раскладка версии
/////////////////////////////////////////////////////////////////////////////
struct ScriptVersionLayout
{
    DWORD tickRva;        // вход функции-тика
    DWORD initRva;        // инициализатор контекста
    DWORD errRva;         // обработчик ошибок скриптов
    DWORD restoreRva;     // десериализатор контекста (восстановление из сейва)
    DWORD opcodeRva;      // глобал последнего опкода VM
    DWORD errFlagRva;     // глобал-флаг «была ошибка»
    DWORD machineRva;     // глобал-указатель скрипт-машины
    DWORD worldRva;       // глобал-указатель мира
    DWORD table1Rva;      // таблица имён команд 256..321
    DWORD table2Rva;      // таблица имён команд 4096..
    DWORD table2MaxOp;    // верхняя граница опкода таблицы 2 (исключительно)
    DWORD localsOff;      // смещение списка ЛОКАЛЬНЫХ скриптов В МАШИНЕ (M/MT 0xCD0, MB 0xCE0)
    DWORD globalsOff;     // смещение списка глобальных скриптов В МАШИНЕ
};

static const ScriptVersionLayout kScriptLayoutMTB = {
    0x000F610, 0x00FDA40, 0x00FD9C0, 0x00FF700,
    0x03A91C4, 0x03CEC10, 0x03C67DC, 0x03C67E0,
    0x03A9228, 0x03A9540, 4540,
    0xCE0, 0x338
};
static const ScriptVersionLayout kScriptLayoutM = {
    0x000F5E0, 0x00F4C30, 0x00F4BB0, 0x00F6560,
    0x039A7AC, 0x03BEAD8, 0x03B679C, 0x03B67A0,
    0x039A810, 0x039AB28, 4489,
    0xCD0, 0x334
};
static const ScriptVersionLayout kScriptLayoutMT = {
    0x000F5F0, 0x00F85D0, 0x00F8550, 0x00FA280,
    0x039FBE4, 0x03C5250, 0x03BCE1C, 0x03BCE20,
    0x039FC48, 0x039FF60, 4530,
    0xCD0, 0x334
};
// 1.4.1313 (docs/phase-mt/tribunal-1.4.1313-layout.md)
static const ScriptVersionLayout kScriptLayoutMT14 = {
    0x000F630, 0x00FACA0, 0x00FAC20, 0x00FC950,
    0x03A0CF4, 0x03C6550, 0x03BE11C, 0x03BE120,
    0x03A0D58, 0x03A1070, 4530,
    0xCD0, 0x334
};

static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    if (addr == NULL || sig == NULL || len == 0) return false;
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}

static void ScriptTickRvaAndSig(DWORD* rvaOut, const unsigned char** sigOut, size_t* sigLenOut)
{
    *rvaOut = 0;
    *sigOut = NULL;
    *sigLenOut = 0;
    switch (mw_version)
    {
    case MW_BLOODMOON:
        *rvaOut = kScriptLayoutMTB.tickRva;
        *sigOut = kScriptTickSigMTB;
        *sigLenOut = sizeof(kScriptTickSigMTB);
        break;
    case MW_MORROWIND:
        *rvaOut = kScriptLayoutM.tickRva;
        *sigOut = kScriptTickSigM;
        *sigLenOut = sizeof(kScriptTickSigM);
        break;
    case MW_TRIBUNAL:
        *rvaOut = kScriptLayoutMT.tickRva;
        *sigOut = kScriptTickSigMT;
        *sigLenOut = sizeof(kScriptTickSigMT);
        break;
    case MW_TRIBUNAL14:
        *rvaOut = kScriptLayoutMT14.tickRva;
        *sigOut = kScriptTickSigMT14;
        *sigLenOut = sizeof(kScriptTickSigMT14);
        break;
    default:
        break;
    }
}

static const ScriptVersionLayout* CurrentLayout()
{
    switch (mw_version)
    {
    case MW_BLOODMOON:  return &kScriptLayoutMTB;
    case MW_MORROWIND:  return &kScriptLayoutM;
    case MW_TRIBUNAL:   return &kScriptLayoutMT;
    case MW_TRIBUNAL14: return &kScriptLayoutMT14;
    default:            return NULL;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Безопасное копирование строки (__try/__except, как в других мониторах)
/////////////////////////////////////////////////////////////////////////////
static bool SafeCopyStr(char* dst, size_t dstLen, const char* src, size_t maxSrc)
{
    if (dst == NULL || src == NULL || dstLen == 0 || maxSrc == 0) return false;
    __try
    {
        size_t i = 0;
        for (; i < maxSrc && i + 1 < dstLen; ++i)
        {
            char c = src[i];
            dst[i] = c;
            if (c == '\0') { dst[i] = '\0'; return true; }
        }
        dst[i] = '\0';
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (dstLen > 0) dst[0] = '\0';
        return false;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Активные скрипты: списки IteratedList (vtbl+0, count+4, head+8, tail+0xC, node{prev+0,next+4,data+8})
/////////////////////////////////////////////////////////////////////////////
// Получить указатель списка ЛОКАЛЬНЫХ скриптов (NULL = недоступен)
static int* GetLocalsList(const ScriptVersionLayout* L, int* machine, int* world)
{
    if (L == NULL) return NULL;
    __try
    {
        if (machine == NULL) return NULL;
        return (int*)*(DWORD*)((BYTE*)machine + L->localsOff); // список на машине
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return NULL;
    }
}

static int* GetGlobalsList(const ScriptVersionLayout* L, int* machine)
{
    if (L == NULL || machine == NULL) return NULL;
    __try
    {
        return (int*)*(DWORD*)((BYTE*)machine + L->globalsOff);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return NULL;
    }
}

// Имя скрипта из узла списка: locals ВО ВСЕХ версиях: node->data = {obj, ctx} -> имя = ctx+0x10;
// globals: node->data = {ref, script} -> имя = script+0x10.
static bool GetNodeScriptName(const ScriptVersionLayout* L, int* node, bool isGlobals, char* out, size_t outLen)
{
    if (L == NULL || node == NULL || out == NULL || outLen == 0) return false;
    __try
    {
        int* data = (int*)*(DWORD*)((BYTE*)node + 8);
        if (data == NULL) return false;
        if (IsBadReadPtr(data, 8)) return false;
        const char* namePtr = NULL;
        if (isGlobals)
        {
            int* script = (int*)*(DWORD*)((BYTE*)data + 4);
            if (script == NULL) return false;
            namePtr = (const char*)script + 0x10;
        }
        else
        {
            // locals: data = {obj, ctx}
            int* ctx = (int*)*(DWORD*)((BYTE*)data + 4);
            if (ctx == NULL) return false;
            namePtr = (const char*)ctx + 0x10;
        }
        return SafeCopyStr(out, outLen, namePtr, 31);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// Собрать имена активных скриптов (до maxNames). Возвращает число собранных.
static int CollectActiveScriptNames(const ScriptVersionLayout* L, char names[][32], int maxNames)
{
    if (L == NULL || names == NULL || maxNames <= 0) return -1;
    int collected = 0;
    int* machine = NULL;
    int* world = NULL;
    __try
    {
        machine = (int*)*(DWORD*)((BYTE*)GetModuleHandleA(NULL) + L->machineRva);
        world = (int*)*(DWORD*)((BYTE*)GetModuleHandleA(NULL) + L->worldRva);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }

    // Локальные
    int* list = GetLocalsList(L, machine, world);
    if (list != NULL)
    {
        __try
        {
            int* node = (int*)*(DWORD*)((BYTE*)list + 8); // head
            int guard = 0;
            while (node != NULL && collected < maxNames && guard < 64)
            {
                if (IsBadReadPtr(node, 12)) break;
                if (GetNodeScriptName(L, node, false, names[collected], 32) && names[collected][0] != '\0')
                    ++collected;
                node = (int*)*(DWORD*)((BYTE*)node + 4); // next
                ++guard;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // Глобальные
    int* glist = GetGlobalsList(L, machine);
    if (glist != NULL && collected < maxNames)
    {
        __try
        {
            int* node = (int*)*(DWORD*)((BYTE*)glist + 8); // head
            int guard = 0;
            while (node != NULL && collected < maxNames && guard < 64)
            {
                if (IsBadReadPtr(node, 12)) break;
                if (GetNodeScriptName(L, node, true, names[collected], 32) && names[collected][0] != '\0')
                    ++collected;
                node = (int*)*(DWORD*)((BYTE*)node + 4); // next
                ++guard;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }
    return collected;
}

// Число активных скриптов (count обоих списков; -1 = недоступно)
static int CountActiveScripts(const ScriptVersionLayout* L)
{
    if (L == NULL) return -1;
    int total = -1;
    int* machine = NULL;
    int* world = NULL;
    __try
    {
        machine = (int*)*(DWORD*)((BYTE*)GetModuleHandleA(NULL) + L->machineRva);
        world = (int*)*(DWORD*)((BYTE*)GetModuleHandleA(NULL) + L->worldRva);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
    __try
    {
        total = 0;
        int* list = GetLocalsList(L, machine, world);
        if (list != NULL && !IsBadReadPtr(list, 8)) total += *(DWORD*)((BYTE*)list + 4);
        int* glist = GetGlobalsList(L, machine);
        if (glist != NULL && !IsBadReadPtr(glist, 8)) total += *(DWORD*)((BYTE*)glist + 4);
        return total;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

/////////////////////////////////////////////////////////////////////////////
// Имя команды VM по опкоду
/////////////////////////////////////////////////////////////////////////////
static const char* GetCommandName(const ScriptVersionLayout* L, DWORD opcode)
{
    if (L == NULL || opcode == 0) return NULL;
    const char* result = NULL;
    __try
    {
        BYTE* base = (BYTE*)GetModuleHandleA(NULL);
        if (opcode >= 256 && opcode < 322)
        {
            const char** tbl = (const char**)(base + L->table1Rva);
            const char* p = tbl[3 * opcode - 768];
            if (p != NULL && !IsBadReadPtr(p, 1)) result = p;
        }
        else if (opcode >= 4096 && opcode < L->table2MaxOp)
        {
            const char** tbl = (const char**)(base + L->table2Rva);
            const char* p = tbl[3 * opcode - 12288];
            if (p != NULL && !IsBadReadPtr(p, 1)) result = p;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        result = NULL;
    }
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Реестр запусков по имени скрипта
/////////////////////////////////////////////////////////////////////////////
static void NoteScriptStart(const char* name)
{
    if (name == NULL || name[0] == '\0') return;
    AcquireSRWLockExclusive(&g_startRegLock);
    for (int i = 0; i < K_MAX_START_NAMES; ++i)
    {
        if (g_startReg[i].starts != 0 && strcmp(g_startReg[i].name, name) == 0)
        {
            InterlockedIncrement(&g_startReg[i].starts);
            ReleaseSRWLockExclusive(&g_startRegLock);
            return;
        }
    }
    // Новое имя - занять пустой слот
    for (int i = 0; i < K_MAX_START_NAMES; ++i)
    {
        if (InterlockedCompareExchange(&g_startReg[i].starts, 1, 0) == 0)
        {
            SafeCopyStr(g_startReg[i].name, 32, name, 31);
            InterlockedIncrement(&g_startRegCount);
            ReleaseSRWLockExclusive(&g_startRegLock);
            return;
        }
    }
    ReleaseSRWLockExclusive(&g_startRegLock);
}

static void SortStartRegDesc(StartReg* regs, int count)
{
    for (int i = 0; i < count - 1; ++i)
    {
        for (int j = i + 1; j < count; ++j)
        {
            if (regs[j].starts > regs[i].starts)
            {
                StartReg t = regs[i];
                regs[i] = regs[j];
                regs[j] = t;
            }
        }
    }
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptTick
/////////////////////////////////////////////////////////////////////////////
static int __fastcall Detour_ScriptTick(void* self, void* edxUnused)
{
    if (g_inScriptDetour)
    {
        // Вложенный тик (скрипт-машина пере-вошла в себя): измеряет внешний тик.
        if (pOriginal_ScriptTick) return pOriginal_ScriptTick(self, NULL);
        return 0;
    }
    g_inScriptDetour = true;

    LONG tickNo = InterlockedIncrement(&g_scriptCalls);
    LARGE_INTEGER t0, t1;
    t0.QuadPart = 0;
    t1.QuadPart = 0;
    if (g_qpcReady)
    {
        QueryPerformanceCounter(&t0);
    }

    int result = 0;
    if (pOriginal_ScriptTick)
    {
        result = pOriginal_ScriptTick(self, NULL);
    }

    if (g_qpcReady)
    {
        QueryPerformanceCounter(&t1);
    }

    // G.5: сторож памяти - внутриигровой попап в стиле LAlt-переключателя
    // раскладки. Мы на ГЛАВНОМ потоке (тик), движковому UI это безопасно.
    if (MemoryMonitor_ConsumeWatchdogPending())
    {
        game_popup_print(TEXT_RUEN("Оперативная память забилась, необходимо перезагрузить игру",
                                   "Out of memory: please restart the game"), 0, 1);
    }

    const ScriptVersionLayout* L = CurrentLayout();

    // G.10.27: горячий путь — только Interlocked. Обход списков скриптов
    // (CountActiveScripts + CollectActiveScriptNames, до 2x64 узлов с
    // IsBadReadPtr+SEH) выполняем не каждый кадр, а раз в kScriptListProbeMs
    // или сразу, когда restore-хук насчитал новую серию восстановлений.
    LONG restored = g_scriptRestored;
    DWORD probeNow = GetTickCount();
    bool needProbe = (restored != g_prevRestored) ||
                     (DWORD)(probeNow - g_lastListProbeTick) >= kScriptListProbeMs;
    int active = g_lastActiveCount;
    if (needProbe)
    {
        g_lastListProbeTick = probeNow;
        // После тика: число активных + флаг ошибки + последний опкод (только чтения)
        // G.5-фикс: при теардауне мира CountActiveScripts читает мусорный count
        // списков машины -> кламп + скип обновления максимума при загрузке.
        active = CountActiveScripts(L);
        if (active < 0 || active > 65535) active = 0;
        g_lastActiveCount = active;
        if (active > 0 && !SaveLoadMonitor_IsLoadInProgress())
        {
            LONG prev = g_maxActive;
            while (active > prev && InterlockedCompareExchange(&g_maxActive, active, prev) != prev)
            {
                prev = g_maxActive;
            }
        }
    }
    if (L != NULL)
    {
        __try
        {
            BYTE* base = (BYTE*)GetModuleHandleA(NULL);
            DWORD op = *(DWORD*)(base + L->opcodeRva);
            g_lastOpcode = op;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    // Детект загрузки мира по СЕРИИ ВОССТАНОВЛЕНИЙ (load-хук убран - ручная цепочка
    // поверх хука MemoryMonitor валила внутриигровую загрузку Esc/F9 на 1.6).
    // Восстановление контекстов из сейва идёт пачкой между тиками; первый тик после
    // пачки сравниваем со снапшотом имён ПРОШЛОГО тика -> «пережили Load».
    if (needProbe)
    {
        char nowNames[64][32];
        int nowCount = CollectActiveScriptNames(L, nowNames, 64);
        if (restored != g_prevRestored)
        {
            g_prevRestored = restored;
            InterlockedIncrement(&g_scriptLoads);
            int survivedCount = 0;
            for (int i = 0; i < g_lastTickCount && survivedCount < 64; ++i)
            {
                if (g_lastTickNames[i][0] == '\0') continue;
                for (int j = 0; j < nowCount; ++j)
                {
                    if (strcmp(g_lastTickNames[i], nowNames[j]) == 0)
                    {
                        ++survivedCount;
                        break;
                    }
                }
            }
            LONG prevMax = g_maxSurvived;
            while (survivedCount > prevMax && InterlockedCompareExchange(&g_maxSurvived, survivedCount, prevMax) != prevMax)
            {
                prevMax = g_maxSurvived;
            }
            DEEP_SCAN_LOG(TEXT_RUEN("Загрузка игры (восстановлено из сейва за сессию: %d): активных скриптов было %d, стало %d; пережило загрузку %d.", "Game load (restored from save this session: %d): active scripts were %d, now %d; survived the load %d."),
                (int)restored, g_lastTickCount, nowCount, survivedCount);
        }
        // Обновляем снапшот последнего тика (раз в kScriptListProbeMs)
        g_lastTickCount = (nowCount >= 0) ? nowCount : 0;
        for (int i = 0; i < g_lastTickCount && i < 64; ++i)
        {
            SafeCopyStr(g_lastTickNames[i], 32, nowNames[i], 31);
        }
    }
    if (g_qpcReady && t0.QuadPart != 0)
    {
        DWORD ms = (DWORD)(((t1.QuadPart - t0.QuadPart) * 1000) / g_qpcFreq.QuadPart);

        if (ms >= kScriptMaxMs)
        {
            LONG hangs = InterlockedIncrement(&g_scriptHangs);
            if (hangs <= kScriptHangLogLimit)
            {
                const char* cmd = (L != NULL) ? GetCommandName(L, g_lastOpcode) : NULL;
                DEEP_SCAN_LOG(TEXT_RUEN("!!! ПОДОЗРЕНИЕ НА ЗАВИСАНИЕ СКРИПТА: тик скрипт-машины занял %u мс (> %u)! Активных скриптов: %d.", "!!! POSSIBLE SCRIPT HANG: script machine tick took %u ms (> %u)! Active scripts: %d."),
                    ms, (unsigned)kScriptMaxMs, active);
                DEEP_SCAN_LOG(TEXT_RUEN("   Последний стартовавший скрипт: \"%s\"", "   Last started script: \"%s\""), g_lastScriptName);
                DEEP_SCAN_LOG(TEXT_RUEN("   Последняя команда VM: %s (опкод %u)", "   Last VM command: %s (opcode %u)"),
                    (cmd != NULL) ? cmd : TEXT_RUEN("(вне таблиц имён)", "(outside name tables)"), (unsigned)g_lastOpcode);
            }
        }
        else if (ms >= kScriptSlowMs)
        {
            LONG slow = InterlockedIncrement(&g_scriptSlow);
            if (slow <= kScriptSlowLogLimit)
            {
                const char* cmd = (L != NULL) ? GetCommandName(L, g_lastOpcode) : NULL;
                DEEP_SCAN_LOG(TEXT_RUEN("Медленный тик скрипт-машины: %u мс (> %u). Активных скриптов: %d. Последний скрипт: \"%s\". Последняя команда: %s (опкод %u).", "Slow script machine tick: %u ms (> %u). Active scripts: %d. Last script: \"%s\". Last command: %s (opcode %u)."),
                    ms, (unsigned)kScriptSlowMs, active, g_lastScriptName,
                    (cmd != NULL) ? cmd : TEXT_RUEN("(вне таблиц имён)", "(outside name tables)"), (unsigned)g_lastOpcode);
            }
        }
        else if (tickNo <= kScriptLogLimit)
        {
            InterlockedIncrement(&g_scriptLogged);
            DEEP_SCAN_LOG(TEXT_RUEN("Тик скрипт-машины выполнен за %u мс (тик %d, активных скриптов %d).", "Script machine tick completed in %u ms (tick %d, active scripts %d)."),
                ms, (int)tickNo, active);
        }
    }

    g_inScriptDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptInit - старт скрипта (после оригинала: имя на self+0x10)
/////////////////////////////////////////////////////////////////////////////
static char __fastcall Detour_ScriptInit(void* self, void* edxUnused, const void* hdr, const void* lenCode, const void* data, char runNow)
{
    if (g_inInitDetour)
    {
        if (pOriginal_ScriptInit) return pOriginal_ScriptInit(self, NULL, hdr, lenCode, data, runNow);
        return 0;
    }
    g_inInitDetour = true;

    char result = 0;
    if (pOriginal_ScriptInit)
    {
        result = pOriginal_ScriptInit(self, NULL, hdr, lenCode, data, runNow);
    }

    // После оригинала: this+0x10 = инлайн-имя скрипта (ScriptHeader.name[32])
    if (self != NULL && !IsBadReadPtr(self, 0x40))
    {
        char name[32];
        if (SafeCopyStr(name, 32, (const char*)self + 0x10, 31) && name[0] != '\0')
        {
            SafeCopyStr(g_lastScriptName, 32, name, 31);
            InterlockedIncrement(&g_scriptStarts);
            NoteScriptStart(name);
            LONG logged = InterlockedIncrement(&g_initLogged);
            if (logged <= kScriptInitLogLimit)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("Старт скрипта: \"%s\" (запусков всего: %d)", "Script start: \"%s\" (total starts: %d)"), name, (int)g_scriptStarts);
            }
        }
    }

    g_inInitDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptRestore - восстановление контекста из сейва (после оригинала: имя на self+0x10)
/////////////////////////////////////////////////////////////////////////////
static char __fastcall Detour_ScriptRestore(void* self, void* edxUnused, int buffer)
{
    if (g_inRestoreDetour)
    {
        if (pOriginal_ScriptRestore) return pOriginal_ScriptRestore(self, NULL, buffer);
        return 0;
    }
    g_inRestoreDetour = true;

    char result = 0;
    if (pOriginal_ScriptRestore)
    {
        result = pOriginal_ScriptRestore(self, NULL, buffer);
    }

    // После оригинала: this+0x10 = инлайн-имя скрипта (прочитано из файла сейва).
    if (self != NULL && !IsBadReadPtr(self, 0x40))
    {
        char name[32];
        if (SafeCopyStr(name, 32, (const char*)self + 0x10, 31) && name[0] != '\0')
        {
            InterlockedIncrement(&g_scriptRestored);
            LONG logged = InterlockedIncrement(&g_restoreLogged);
            if (logged <= kScriptRestoreLogLimit)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("Восстановлен из сейва: \"%s\" (всего восстановлено: %d)", "Restored from save: \"%s\" (total restored: %d)"), name, (int)g_scriptRestored);
            }
        }
    }

    g_inRestoreDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// Detour_ScriptError - ошибка скрипта (a1=контекст, a2=fmt, пересылаем 8 аргументов)
/////////////////////////////////////////////////////////////////////////////
static char __cdecl Detour_ScriptError(int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8)
{
    if (g_inErrDetour)
    {
        if (pOriginal_ScriptError) return pOriginal_ScriptError(a1, a2, a3, a4, a5, a6, a7, a8);
        return 0;
    }
    g_inErrDetour = true;

    // Имя скрипта - инлайн на a1+0x10; текст ошибки - fmt (a2)
    char name[32];
    name[0] = '\0';
    if (a1 != 0 && !IsBadReadPtr((void*)a1, 0x40))
    {
        SafeCopyStr(name, 32, (const char*)a1 + 0x10, 31);
    }
    char fmt[128];
    fmt[0] = '\0';
    if (a2 != 0 && !IsBadReadPtr((void*)a2, 1))
    {
        SafeCopyStr(fmt, 128, (const char*)a2, 127);
    }
    InterlockedIncrement(&g_scriptErrors);
    LONG logged = InterlockedIncrement(&g_errLogged);
    if (logged <= kScriptErrLogLimit)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА СКРИПТА \"%s\": %s", "SCRIPT ERROR \"%s\": %s"), (name[0] != '\0') ? name : TEXT_RUEN("(имя недоступно)", "(name unavailable)"), (fmt[0] != '\0') ? fmt : TEXT_RUEN("(текст недоступен)", "(text unavailable)"));
    }

    char result = 0;
    if (pOriginal_ScriptError)
    {
        result = pOriginal_ScriptError(a1, a2, a3, a4, a5, a6, a7, a8);
    }

    g_inErrDetour = false;
    return result;
}

/////////////////////////////////////////////////////////////////////////////
// InitScriptMonitor
/////////////////////////////////////////////////////////////////////////////
void InitScriptMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Монитора Скриптов...", "Initializing Script Monitor..."));
    if (g_scriptMonitorInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    const ScriptVersionLayout* L = CurrentLayout();
    if (L == NULL)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> В этой версии движка (mw_version=%d) надёжные точки хуков скрипт-машины не валидированы: монитор отключён.", "  -> In this engine version (mw_version=%d) reliable script-machine hook points are not validated: monitor disabled."), (int)mw_version);
        return;
    }

    HMODULE base = GetModuleHandleA(NULL);
    struct HookDef { DWORD rva; const unsigned char* sig; size_t sigLen; const char* label; };
    HookDef defs[4];

    {
        DWORD rva = 0; const unsigned char* sig = NULL; size_t sigLen = 0;
        ScriptTickRvaAndSig(&rva, &sig, &sigLen);
        defs[0].rva = rva; defs[0].sig = sig; defs[0].sigLen = sigLen; defs[0].label = TEXT_RUEN("тик", "tick");
    }
    defs[1].rva = L->initRva; defs[1].sig = kScriptInitSig; defs[1].sigLen = sizeof(kScriptInitSig); defs[1].label = TEXT_RUEN("инициализатор", "initializer");
    defs[2].rva = L->errRva;  defs[2].sig = kScriptErrSig;  defs[2].sigLen = sizeof(kScriptErrSig);  defs[2].label = TEXT_RUEN("ошибки", "errors");
    defs[3].rva = L->restoreRva; defs[3].sig = kScriptRestoreSig; defs[3].sigLen = sizeof(kScriptRestoreSig); defs[3].label = TEXT_RUEN("восстановление", "restore");

    for (int i = 0; i < 4; ++i)
    {
        if (defs[i].rva == 0 || defs[i].sig == NULL) continue;
        unsigned char* fn = (unsigned char*)base + defs[i].rva;
        if (!VerifyEngineBytes(fn, defs[i].sig, defs[i].sigLen))
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ (%s): адрес 0x%p (RVA 0x%X) не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR (%s): address 0x%p (RVA 0x%X) did not match the signature! Hook NOT installed."), defs[i].label, (void*)fn, defs[i].rva);
            return;
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Верификация байтов пройдена для 4 точек (тик 0x%X, init 0x%X, ошибки 0x%X, восстановление 0x%X).", "  -> Byte verification passed for 4 points (tick 0x%X, init 0x%X, errors 0x%X, restore 0x%X)."),
        defs[0].rva, defs[1].rva, defs[2].rva, defs[3].rva);

    if (QueryPerformanceFrequency(&g_qpcFreq) && g_qpcFreq.QuadPart != 0)
    {
        g_qpcReady = true;
    }

    if (!g_minHookInitialized)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА: MinHook не инициализирован Ядром Сканера! Хуки не установлены.", "  -> ERROR: MinHook not initialized by Scanner Core! Hooks not installed."));
        return;
    }

    MH_STATUS s1 = MH_CreateHook((LPVOID)((unsigned char*)base + defs[0].rva), (LPVOID)&Detour_ScriptTick, (LPVOID*)&pOriginal_ScriptTick);
    MH_STATUS s2 = MH_CreateHook((LPVOID)((unsigned char*)base + defs[1].rva), (LPVOID)&Detour_ScriptInit, (LPVOID*)&pOriginal_ScriptInit);
    MH_STATUS s3 = MH_CreateHook((LPVOID)((unsigned char*)base + defs[2].rva), (LPVOID)&Detour_ScriptError, (LPVOID*)&pOriginal_ScriptError);
    MH_STATUS s4 = MH_CreateHook((LPVOID)((unsigned char*)base + defs[3].rva), (LPVOID)&Detour_ScriptRestore, (LPVOID*)&pOriginal_ScriptRestore);
    if (s1 != MH_OK || s2 != MH_OK || s3 != MH_OK || s4 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА MH_CreateHook: тик=%d init=%d ошибки=%d восстановление=%d", "  -> ERROR MH_CreateHook: tick=%d init=%d errors=%d restore=%d"), (int)s1, (int)s2, (int)s3, (int)s4);
        return;
    }
    MH_STATUS e1 = MH_EnableHook((LPVOID)((unsigned char*)base + defs[0].rva));
    MH_STATUS e2 = MH_EnableHook((LPVOID)((unsigned char*)base + defs[1].rva));
    MH_STATUS e3 = MH_EnableHook((LPVOID)((unsigned char*)base + defs[2].rva));
    MH_STATUS e4 = MH_EnableHook((LPVOID)((unsigned char*)base + defs[3].rva));
    if (e1 != MH_OK || e2 != MH_OK || e3 != MH_OK || e4 != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  -> ОШИБКА MH_EnableHook: тик=%d init=%d ошибки=%d восстановление=%d", "  -> ERROR MH_EnableHook: tick=%d init=%d errors=%d restore=%d"), (int)e1, (int)e2, (int)e3, (int)e4);
        return;
    }

    InterlockedExchange(&g_scriptCalls, 0);
    InterlockedExchange(&g_scriptSlow, 0);
    InterlockedExchange(&g_scriptHangs, 0);
    InterlockedExchange(&g_scriptLogged, 0);
    InterlockedExchange(&g_scriptStarts, 0);
    InterlockedExchange(&g_scriptErrors, 0);
    InterlockedExchange(&g_scriptLoads, 0);
    InterlockedExchange(&g_scriptRestored, 0);
    InterlockedExchange(&g_maxActive, 0);
    InterlockedExchange(&g_initLogged, 0);
    InterlockedExchange(&g_errLogged, 0);
    InterlockedExchange(&g_restoreLogged, 0);
    g_lastScriptName[0] = '\0';
    g_lastOpcode = 0;
    g_lastTickCount = 0;
    g_prevRestored = 0;
    g_lastListProbeTick = 0;
    g_lastActiveCount = 0;
    g_maxSurvived = 0;
    for (int i = 0; i < K_MAX_START_NAMES; ++i)
    {
        g_startReg[i].name[0] = '\0';
        InterlockedExchange(&g_startReg[i].starts, 0);
    }
    InterlockedExchange(&g_startRegCount, 0);

    g_scriptMonitorInitialized = true;
    DEEP_SCAN_LOG(TEXT_RUEN("  -> Монитор Скриптов активен: 4 хука (тик+старт+ошибки+восстановление), пороги %u/%u мс.", "  -> Script Monitor active: 4 hooks (tick+start+errors+restore), thresholds %u/%u ms."),
        (unsigned)kScriptSlowMs, (unsigned)kScriptMaxMs);
}

/////////////////////////////////////////////////////////////////////////////
// ShutdownScriptMonitor
/////////////////////////////////////////////////////////////////////////////
void ShutdownScriptMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Монитора Скриптов...", "Shutting down Script Monitor..."));
    if (g_scriptMonitorInitialized)
    {
        const ScriptVersionLayout* L = CurrentLayout();
        if (L != NULL)
        {
            HMODULE base = GetModuleHandleA(NULL);
            DWORD tickRva = 0; const unsigned char* sig = NULL; size_t sigLen = 0;
            ScriptTickRvaAndSig(&tickRva, &sig, &sigLen);
            DWORD rvas[4] = { tickRva, L->initRva, L->errRva, L->restoreRva };
            for (int i = 0; i < 4; ++i)
            {
                if (rvas[i] != 0)
                {
                    LPVOID fn = (LPVOID)((unsigned char*)base + rvas[i]);
                    MH_DisableHook(fn);
                    MH_RemoveHook(fn);
                }
            }
        }
        pOriginal_ScriptTick = NULL;
        pOriginal_ScriptInit = NULL;
        pOriginal_ScriptError = NULL;
        pOriginal_ScriptRestore = NULL;
        g_scriptMonitorInitialized = false;
    }

    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ СКРИПТОВОЙ СЕССИИ:", "SCRIPT SESSION SUMMARY:"));
    DEEP_SCAN_LOG(TEXT_RUEN("  тиков = %d, медленных (>%u мс) = %d, подозрений на зависание = %d", "  ticks = %d, slow (>%u ms) = %d, possible hangs = %d"),
        (int)g_scriptCalls, (unsigned)kScriptSlowMs, (int)g_scriptSlow, (int)g_scriptHangs);
    DEEP_SCAN_LOG(TEXT_RUEN("  стартов скриптов = %d, ошибок скриптов = %d, загрузок игры (серий восстановления) = %d, восстановлено из сейва = %d, макс. активных в тике = %d", "  script starts = %d, script errors = %d, game loads (restore series) = %d, restored from save = %d, max active per tick = %d"),
        (int)g_scriptStarts, (int)g_scriptErrors, (int)g_scriptLoads, (int)g_scriptRestored, (int)g_maxActive);
    DEEP_SCAN_LOG(TEXT_RUEN("  макс. скриптов, переживших загрузку = %d", "  max scripts surviving a load = %d"), (int)g_maxSurvived);

    // ТОП-10 скриптов по числу запусков
    StartReg top[K_MAX_START_NAMES];
    int n = 0;
    for (int i = 0; i < K_MAX_START_NAMES; ++i)
    {
        if (g_startReg[i].starts > 0)
        {
            top[n] = g_startReg[i];
            ++n;
        }
    }
    SortStartRegDesc(top, n);
    int show = (n < 10) ? n : 10;
    for (int i = 0; i < show; ++i)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("  ТОП запусков [%d]: \"%s\" - %d раз", "  START TOP [%d]: \"%s\" - %d times"), i + 1, top[i].name, (int)top[i].starts);
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Монитор Скриптов отключен.", "Script Monitor shut down."));
}
///////////////////////////////////////////////////////////////////////////
