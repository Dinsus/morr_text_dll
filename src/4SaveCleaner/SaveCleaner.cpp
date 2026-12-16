// src/4SaveCleaner/SaveCleaner.cpp
// HealthEngine4 SaveCleaner (v1.1): пост-обработка .ess сразу после сохранения.
//
// ИДЕЯ (пользователь, 22.11.2026): сейвы должны быть УЖЕ чистыми из самой игры —
// без внешних клинеров (Wrye Mash и т.п.). Правила очистки — паритет с
// Wrye Mash "Repair All" (docs/savecleaner/wrye-mash-repair-notes.md).
//
// ХУК: вход функции финализации сейва. Она закрывает .ess и делает
//      DeleteFileA(финал) + rename(".tes" -> ".ess"). После возврата из неё
//      файл ЗАКРЫТ и имеет финальное имя — обработка безопасна.
//      M  1.2.0722  RVA 0xAE560 (sub_4AE560)
//      MT 1.3.1029  RVA 0xAFEF0 (sub_4AFEF0)
//      MB 1.6.1820  RVA 0xB47C0 (sub_4B47C0)
//      Сигнатура одна на все версии: 81 EC 08 02 00 00 57 8B F9 8B 4F 08 85 C9 74 0D
//      Объект сейва: this+12 = имя файла ("quiksave.ess"), this+272 = путь папки
//      Saves\ с завершающим "\". Одинаково во всех версиях (IDA-карта:
//      docs/savecleaner/ida-ess-serializer.md, раздел «Точки вклинивания»).
//      Финализация вызывается и для figure-файлов/мастеров, и при ЧТЕНИИ сейвов
//      (меню загрузки/F9) — детур фильтрует по return-адресу: чистим ТОЛЬКО
//      вызов из сериализатора после записи главного файла (см. Detour_SaveFinalize).
//
// КОНВЕЙЕР (architecture-a.md, этап за этапом):
//   путь -> .bak -> парсинг -> правила -> перезапись (temp+rename) -> лог.
// Если парсинг или любое правило падает — файл НЕ трогаем (только лог).
//
// БЕЗОПАСНОСТЬ: обработка синхронная, редкая (ручное сохранение/F5), CRT допустим.

#include "stdafx.h"
#include <intrin.h>
#include <windows.h>
#include <stdio.h>
#include "mw_layout.h"
#include "Headers_2HelperFunctions/AngelLogger.h"
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_4SaveCleaner/SaveCleaner.h"
#include "Headers_4SaveCleaner/EssParser.h"
#include "Headers_4SaveCleaner/EsmReader.h"
#include "Headers_4SaveCleaner/SaveRepair.h"
#include "MinHook.h"

static volatile bool g_scInitialized = false;
static volatile bool g_scOwnMinHook = false;   // SaveCleaner сам поднял MinHook (сканер выключен)
static volatile bool g_scBusy = false;         // реентерабельность

static char (__fastcall* pOriginal_SaveFinalize)(void* self, void* edx) = NULL; // выходной параметр MH_CreateHook (вызывается из __fastcall-детура)
static DWORD g_scRetAddr = 0;               // return-адрес В СЕРИАЛИЗАТОРЕ (запись), полный VA

// --- Гейты (angel.ini, секция [SaveCleaner]) ---
static bool g_scEnabled = false;
static bool g_scBackup = true;      // .bak перед перезаписью (страховка, по умолчанию ДА)
static bool g_scBadDeletes = false; // правило 1: bad deletes (DELE при iMod==0)
static bool g_scOrphan = false;     // правило 2: orphan contents
static bool g_scDebris = false;     // правило 3: debris (нужен EsmReader)
static bool g_scOverLists = false;  // правило 4: overriding leveled lists (нужен EsmReader)
static bool g_scRematch = false;    // правило 5: rematch BAD REFs (v1.1, нужен EsmReader)
static bool g_scLog = false;        // подробный лог в savecleaner.log
static bool g_scDryRun = false;    // 1 = только диагностика, файл НЕ трогать (отладка правил)

// База мастеров (EsmReader) — кэш на сессию, грузится один раз.
static EsmDb g_scEsmDb;
static bool g_scEsmTried = false; // попытка загрузки была
static bool g_scEsmOk = false;    // база готова (мастера прочитаны)

// --- Лог модуля: независимый файл savecleaner.log (паттерн «лога первого вздоха») ---
static void ScLog(const char* format, ...)
{
    if (!g_scLog) return;
    FILE* f = fopen("savecleaner.log", "a");
    if (!f) return;
    va_list ap;
    va_start(ap, format);
    vfprintf(f, format, ap);
    va_end(ap);
    fprintf(f, "\n");
    fclose(f);
}

// --- RVA/сигнатура финализации ---
static DWORD FinalizeRva(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0xAE560;
    case MW_TRIBUNAL:  return 0xAFEF0;
    case MW_TRIBUNAL14: return 0xB2480; // 1.4.1313: единственная копия kFinalizeSig в .text (0x4B2480)
    case MW_BLOODMOON: return 0xB47C0;
    default: return 0;
    }
}

// Одна сигнатура на все версии (снята в IDA 22.11.2026).
static const unsigned char kFinalizeSig[16] =
{ 0x81,0xEC,0x08,0x02,0x00,0x00,0x57,0x8B,0xF9,0x8B,0x4F,0x08,0x85,0xC9,0x74,0x0D };

// --- Безопасное чтение строки из объекта движка (паттерн SaveLoadMonitor) ---
static bool SafeCopyStr(DWORD addr, char* out, size_t outSize)
{
    out[0] = 0;
    if (addr == 0) return false;
    __try
    {
        const char* src = (const char*)addr;
        if (IsBadReadPtr(src, 1)) return false;
        size_t i = 0;
        while (i + 1 < outSize)
        {
            char c = src[i];
            if (c == 0) break;
            if (!((c >= 0x20 && c < 0x7F) || c < 0)) { out[i] = 0; return false; }
            out[i++] = c;
        }
        out[i] = 0;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        out[0] = 0;
        return false;
    }
}

// Имя оканчивается на ".ess"/".ESS"?
static bool IsEssName(const char* name)
{
    if (!name || !name[0]) return false;
    size_t n = strlen(name);
    if (n < 4) return false;
    const char* e = name + n - 4;
    return (e[0] == '.' && (e[1] == 'e' || e[1] == 'E') && (e[2] == 's' || e[2] == 'S') && (e[3] == 's' || e[3] == 'S'));
}

// --- Обработка файла сейва (конвейер) ---
static void ScCleanSaveFile(const char* fullPath);

// Вызывается ПОСЛЕ финализации (файл закрыт, имя финальное).
static void ScOnFinalized(DWORD obj)
{
    if (!g_scInitialized || g_scBusy) return;

    char name[128] = { 0 };
    char dir[320] = { 0 };
    SafeCopyStr(obj + 12, name, sizeof(name));
    SafeCopyStr(obj + 272, dir, sizeof(dir));
    if (!IsEssName(name)) return; // figure/мастера — не наши клиенты

    char full[520] = { 0 };
    _snprintf_s(full, sizeof(full), _TRUNCATE, "%s%s", dir, name);

    g_scBusy = true;
    ScCleanSaveFile(full);
    g_scBusy = false;
}

// --- Конвейер ---
static void ScCleanSaveFile(const char* fullPath)
{
    ScLog(TEXT_RUEN("SAVECLEANER: финализирован сейв \"%s\"", "SAVECLEANER: finalized save \"%s\""), fullPath);

    // 1. Читаем файл целиком.
    HANDLE h = CreateFileA(fullPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        ScLog(TEXT_RUEN("  -> файл не открыт (err %lu), пропускаю.", "  -> file not opened (err %lu), skipping."), GetLastError());
        return;
    }
    DWORD fsz = GetFileSize(h, NULL);
    if (fsz < 24 || fsz > 64 * 1024 * 1024)
    {
        CloseHandle(h);
        ScLog(TEXT_RUEN("  -> подозрительный размер %u байт, пропускаю.", "  -> suspicious size %u bytes, skipping."), fsz);
        return;
    }
    unsigned char* buf = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, fsz);
    if (!buf) { CloseHandle(h); ScLog(TEXT_RUEN("  -> нет памяти, пропускаю.", "  -> out of memory, skipping.")); return; }
    DWORD rd = 0;
    BOOL okRead = ReadFile(h, buf, fsz, &rd, NULL);
    CloseHandle(h);
    if (!okRead || rd != fsz || memcmp(buf, "TES3", 4) != 0)
    {
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> файл не прочитан или не TES3, пропускаю.", "  -> file not read or not TES3, skipping."));
        return;
    }

    // 2. Парсим структуру.
    EssFile ef;
    if (!EssParse(&ef, buf, fsz))
    {
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> СТОП: парсер не сошёлся, файл НЕ тронут.", "  -> STOP: parser mismatch, file NOT touched."));
        return;
    }

    // 3. Правила очистки — собираем план (удаляемые записи целиком + вырезы внутри CELL).
    RepairRuleFlags rules;
    rules.badDeletes = g_scBadDeletes;
    rules.orphan = g_scOrphan;
    rules.debris = g_scDebris;
    rules.overLists = g_scOverLists;
    rules.rematch = g_scRematch;

    // База мастеров (для Debris/OverLists/Rematch) — грузим один раз за сессию.
    EsmDb* db = NULL;
    if (rules.debris || rules.overLists || rules.rematch)
    {
        if (!g_scEsmTried)
        {
            g_scEsmTried = true;
            char dataDir[520] = { 0 };
            GetCurrentDirectoryA(sizeof(dataDir), dataDir);
            lstrcatA(dataDir, "\\Data Files");
            EsmDbInit(&g_scEsmDb, dataDir);
            char errBuf[200] = { 0 };
            int loaded = 0;
            if (EsmDbLoadFromSave(&g_scEsmDb, ef.mastNames, ef.mastCount, errBuf, sizeof(errBuf), &loaded, rules.rematch, &ef))
                ScLog(TEXT_RUEN("  -> мастера: прочитано %d из %d (для правил Debris/OverLists/Rematch).", "  -> masters: read %d of %d (for Debris/OverLists/Rematch rules)."), loaded, ef.mastCount);
            else
                ScLog(TEXT_RUEN("  -> мастера НЕ загружены: %s", "  -> masters NOT loaded: %s"), errBuf[0] ? errBuf : TEXT_RUEN("ошибка", "error"));
            if (loaded > 0) g_scEsmOk = true;
            if (rules.rematch && !g_scEsmDb.rematchValid)
                ScLog(TEXT_RUEN("  -> ВНИМАНИЕ: база Rematch не собрана (%s) — сейв не будет тронут правилом Rematch.",
                               "  -> WARNING: Rematch database not built (%s) — the save will not be touched by the Rematch rule."),
                      errBuf[0] ? errBuf : TEXT_RUEN("ошибка скана мастеров", "master scan error"));
        }
        if (g_scEsmOk) db = &g_scEsmDb;
    }

    RepairPlan plan;
    if (!RepairCollect(&ef, &rules, &plan, db))
    {
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> СТОП: правила отказали (например, нет данных мастеров), файл НЕ тронут.", "  -> STOP: rules failed (e.g. no master data), file NOT touched."));
        return;
    }
    if (rules.rematch)
        ScLog(TEXT_RUEN("  -> Rematch: исправлено=%d удалено=%d дублей=%d отвязано=%d",
                        "  -> Rematch: repaired=%d deleted=%d doubled=%d detached=%d"),
              plan.cntRepaired, plan.cntNoMaster, plan.cntDoubled, plan.cntDetached);
    if (plan.delRecordCount == 0 && plan.cutCount == 0 && plan.patchCount == 0)
    {
        ScLog(TEXT_RUEN("  -> проблем не найдено, файл уже чист.", "  -> no problems found, file is already clean."));
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        return;
    }

    ScLog(TEXT_RUEN("  -> найдено проблем: %d записей целиком + %d вырезов в ячейках + %d байтовых патчей (%u байт).",
                   "  -> problems found: %d whole records + %d cell cuts + %d byte patches (%u bytes)."),
          (int)plan.delRecordCount, (int)plan.cutCount, plan.patchCount, (unsigned)plan.totalBytes);

    if (g_scDryRun)
    {
        ScLog(TEXT_RUEN("  -> DryRun=1: диагностика, файл НЕ тронут.", "  -> DryRun=1: diagnostics only, file NOT touched."));
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        return;
    }

    // 4. Бэкап оригинала (страховка).
    if (g_scBackup)
    {
        char bak[560] = { 0 };
        _snprintf_s(bak, sizeof(bak), _TRUNCATE, "%s.scbak", fullPath);
        if (!CopyFileA(fullPath, bak, FALSE))
            ScLog(TEXT_RUEN("  -> ВНИМАНИЕ: бэкап \"%s\" не создан (err %lu), но продолжаю.", "  -> WARNING: backup \"%s\" not created (err %lu), continuing anyway."), bak, GetLastError());
        else
            ScLog(TEXT_RUEN("  -> бэкап: \"%s\"", "  -> backup: \"%s\""), bak);
    }

    // 5. Строим очищенный файл (общий код с self-test — RepairRebuildFile).
    DWORD outSize = fsz - plan.totalBytes;
    unsigned char* out = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, outSize ? outSize : 1);
    if (!out)
    {
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> СТОП: нет памяти под новый файл, файл НЕ тронут.", "  -> STOP: out of memory for the new file, file NOT touched."));
        return;
    }
    DWORD dstPos = 0;
    if (!RepairRebuildFile(&ef, &plan, buf, fsz, out, outSize, &dstPos))
    {
        HeapFree(GetProcessHeap(), 0, out);
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> СТОП: пересборка не удалась, файл НЕ тронут.", "  -> STOP: rebuild failed, file NOT touched."));
        return;
    }
    if (dstPos != outSize)
        ScLog(TEXT_RUEN("  -> ВНИМАНИЕ: расчётный размер %u != фактический %u (не критично, продолжу).",
                       "  -> WARNING: expected size %u != actual %u (not critical, continuing)."),
              outSize, dstPos);

    // 6. Служебные поля (numRecords) обновлены внутри RepairRebuildFile (EssFixupHeader).

    // 7. Пишем во временный файл, затем подменяем (temp+rename, как у движка).
    char tmp[560] = { 0 };
    _snprintf_s(tmp, sizeof(tmp), _TRUNCATE, "%s.sc.tmp", fullPath);
    HANDLE tw = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (tw == INVALID_HANDLE_VALUE)
    {
        HeapFree(GetProcessHeap(), 0, out);
        HeapFree(GetProcessHeap(), 0, ef.recs);
        HeapFree(GetProcessHeap(), 0, buf);
        ScLog(TEXT_RUEN("  -> СТОП: temp-файл не создан (err %lu), файл НЕ тронут.", "  -> STOP: temp file not created (err %lu), file NOT touched."), GetLastError());
        return;
    }
    DWORD wr = 0;
    BOOL okWr = WriteFile(tw, out, dstPos, &wr, NULL);
    CloseHandle(tw);
    HeapFree(GetProcessHeap(), 0, out);
    HeapFree(GetProcessHeap(), 0, ef.recs);
    HeapFree(GetProcessHeap(), 0, buf);
    if (!okWr || wr != dstPos)
    {
        DeleteFileA(tmp);
        ScLog(TEXT_RUEN("  -> СТОП: запись temp-файла не удалась, файл НЕ тронут.", "  -> STOP: temp file write failed, file NOT touched."));
        return;
    }

    if (!MoveFileExA(tmp, fullPath, MOVEFILE_REPLACE_EXISTING))
    {
        DWORD e = GetLastError();
        ScLog(TEXT_RUEN("  -> СТОП: подмена файла не удалась (err %lu). Оригинал не тронут, чистый сейв остался во временном файле: \"%s\".", "  -> STOP: file swap failed (err %lu). The original is untouched, the cleaned save remains in the temp file: \"%s\"."), e, tmp);
        return;
    }

    ScLog(TEXT_RUEN("  -> ГОТОВО: сейв перезаписан (%u -> %u байт).", "  -> DONE: save rewritten (%u -> %u bytes)."), fsz, dstPos);
}

// --- Детур финализации ---
// ВАЖНО (22.11.2026): та же функция финализации вызывается движком и при ЧТЕНИИ
// сейвов (меню загрузки, F9, загрузка при старте) — тогда return-адрес лежит ВНЕ
// сериализатора. Чистим ТОЛЬКО вызов, сделанный сериализатором после записи
// главного файла: его return-адрес уникален (IDA xrefs, 22.11.2026):
//   M  1.2.0722  0x4B6E3B (call @ 0x4B6E36 -> return 0x4B6E3B, RVA 0xB6E3B)
//   MT 1.3.1029  0x4B88E6 (call @ 0x4B88E1 -> return 0x4B88E6, RVA 0xB88E6)
//   MB 1.6.1820  0x4BD236 (call @ 0x4BD231 -> return 0x4BD236, RVA 0xBD236)
// Детур: стандартный __fastcall (MinHook сам выполняет оригинальный пролог через
// trampoline — стек идеален), return-адрес берём интринсиком _ReturnAddress()
// (компилятор сам знает свой фрейм) и пост-обрабатываем .ess ТОЛЬКО при
// (result!=0 && вызов из сериализатора). Чтение/figure/мастеры проходят сквозь.
static volatile LONG g_scCallCount = 0;   // вызовов детура
static volatile LONG g_scMatchCount = 0;  // совпадений с фильтром «запись»

// Диагностика: сэмплирование адресов возврата (для поиска настоящего адреса записи)
struct ScRetSample { DWORD ret; LONG cnt; };
static ScRetSample g_scSamples[64];

static void ScSampleRet(DWORD ret)
{
    for (int i = 0; i < 64; ++i)
    {
        if (g_scSamples[i].ret == ret) { InterlockedIncrement(&g_scSamples[i].cnt); return; }
        if (g_scSamples[i].ret == 0)
        {
            if (InterlockedCompareExchange((volatile LONG*)&g_scSamples[i].ret, (LONG)ret, 0) == 0)
            {
                InterlockedIncrement(&g_scSamples[i].cnt);
                return;
            }
        }
    }
}

static char __fastcall Detour_SaveFinalize(void* self, void* edx)
{
    DWORD retAddr = (DWORD)_ReturnAddress();
    InterlockedIncrement(&g_scCallCount);
    ScSampleRet(retAddr);

    if (!g_scInitialized || g_scBusy || pOriginal_SaveFinalize == NULL)
        return (pOriginal_SaveFinalize != NULL) ? pOriginal_SaveFinalize(self, edx) : 0;

    char result = pOriginal_SaveFinalize(self, edx);
    // G.10.18: финализация возвращает 1 при успехе — чистим только при
    // успехе и только из точки записи главного файла (docs\SaveCleaner.md).
    if (result != 0 && retAddr == g_scRetAddr)
    {
        InterlockedIncrement(&g_scMatchCount);
        ScOnFinalized((DWORD)self);
    }
    return result;
}

// --- Установка хука (паттерн SlInstallHook) ---
// Return-адреса «записи главного файла» (RVA; полный VA = base + RVA):
static DWORD RetRvaForVersion(void)
{
    switch (mw_version)
    {
    case MW_MORROWIND: return 0xB6E3B;
    case MW_TRIBUNAL:  return 0xB88E6;
    case MW_TRIBUNAL14: return 0xBAE76; // 1.4.1313: структурный аналог 0x4B88E6 (docs/phase-mt/tribunal-1.4.1313-layout.md)
    case MW_BLOODMOON: return 0xBD236;
    default: return 0;
    }
}

static bool ScInstallHook(void)
{
    DWORD rva = FinalizeRva();
    if (rva == 0)
    {
        ScLog(TEXT_RUEN("  -> ОШИБКА: неизвестная версия движка (mw_version=%d), хук НЕ установлен.", "  -> ERROR: unknown engine version (mw_version=%d), hook NOT installed."), (int)mw_version);
        return false;
    }
    HMODULE base = GetModuleHandleA(NULL);
    unsigned char* fn = (unsigned char*)base + rva;
    for (size_t i = 0; i < 16; ++i)
    {
        if (fn[i] != kFinalizeSig[i])
        {
            ScLog(TEXT_RUEN("  -> ОШИБКА ВЕРИФИКАЦИИ БАЙТОВ: RVA 0x%X не совпал с сигнатурой! Хук НЕ установлен.", "  -> BYTE VERIFICATION ERROR: RVA 0x%X does not match the signature! Hook NOT installed."), rva);
            return false;
        }
    }
    MH_STATUS status = MH_CreateHook((LPVOID)fn, (LPVOID)&Detour_SaveFinalize, (LPVOID*)&pOriginal_SaveFinalize);
    if (status != MH_OK)
    {
        ScLog(TEXT_RUEN("  -> ОШИБКА: MH_CreateHook = %d", "  -> ERROR: MH_CreateHook = %d"), (int)status);
        return false;
    }
    g_scRetAddr = (DWORD)base + RetRvaForVersion();
    status = MH_EnableHook((LPVOID)fn);
    if (status != MH_OK)
    {
        ScLog(TEXT_RUEN("  -> ОШИБКА: MH_EnableHook = %d", "  -> ERROR: MH_EnableHook = %d"), (int)status);
        return false;
    }
    ScLog(TEXT_RUEN("  -> Хук финализации сейва установлен (RVA 0x%X, фильтр записи RVA 0x%X).", "  -> Save finalize hook installed (RVA 0x%X, write filter RVA 0x%X)."), rva, RetRvaForVersion());
    return true;
}

// --- Init / Shutdown ---

void InitSaveCleaner()
{
    remove("savecleaner.log"); // свежий лог на каждую сессию

    g_scEnabled = (GetPrivateProfileIntA("SaveCleaner", "Enabled", 0, ".\\Angel.ini") != 0);
    g_scBackup = (GetPrivateProfileIntA("SaveCleaner", "Backup", 1, ".\\Angel.ini") != 0);
    g_scBadDeletes = (GetPrivateProfileIntA("SaveCleaner", "BadDeletes", 0, ".\\Angel.ini") != 0);
    g_scOrphan = (GetPrivateProfileIntA("SaveCleaner", "Orphan", 0, ".\\Angel.ini") != 0);
    g_scDebris = (GetPrivateProfileIntA("SaveCleaner", "Debris", 0, ".\\Angel.ini") != 0);
    g_scOverLists = (GetPrivateProfileIntA("SaveCleaner", "OverLists", 0, ".\\Angel.ini") != 0);
    g_scRematch = (GetPrivateProfileIntA("SaveCleaner", "Rematch", 0, ".\\Angel.ini") != 0);
    g_scLog = (GetPrivateProfileIntA("SaveCleaner", "Log", 1, ".\\Angel.ini") != 0);
    g_scDryRun = (GetPrivateProfileIntA("SaveCleaner", "DryRun", 0, ".\\Angel.ini") != 0);

    if (!g_scEnabled)
    {
        g_scLog = false;
        return; // модуль выключен полностью — и лог тоже молчит
    }
    ScLog(TEXT_RUEN("=== SaveCleaner: инициализация (v1.1) ===", "=== SaveCleaner: initialization (v1.1) ==="));
    ScLog(TEXT_RUEN("  Гейты: Backup=%d BadDeletes=%d Orphan=%d Debris=%d OverLists=%d Rematch=%d",
                   "  Gates: Backup=%d BadDeletes=%d Orphan=%d Debris=%d OverLists=%d Rematch=%d"),
        g_scBackup ? 1 : 0, g_scBadDeletes ? 1 : 0, g_scOrphan ? 1 : 0, g_scDebris ? 1 : 0,
        g_scOverLists ? 1 : 0, g_scRematch ? 1 : 0);

    if (g_scInitialized)
    {
        ScLog(TEXT_RUEN("  -> Уже инициализирован, пропускаю.", "  -> Already initialized, skipping."));
        return;
    }

    // MinHook: если Сканер его не поднял — поднимаем сами (и сами же погасим).
    if (!g_minHookInitialized)
    {
        if (MH_Initialize() != MH_OK)
        {
            ScLog(TEXT_RUEN("  -> ОШИБКА: MH_Initialize не удался, хук НЕ установлен.", "  -> ERROR: MH_Initialize failed, hook NOT installed."));
            return;
        }
        g_scOwnMinHook = true;
        ScLog(TEXT_RUEN("  -> MinHook поднят самим SaveCleaner (сканер выключен).", "  -> MinHook initialized by SaveCleaner itself (scanner is off)."));
    }
    else
    {
        ScLog(TEXT_RUEN("  -> Используем MinHook, уже поднятый Глубинным Сканером.", "  -> Using MinHook already initialized by the Deep Scanner."));
    }

    if (!ScInstallHook())
    {
        if (g_scOwnMinHook) { MH_Uninitialize(); g_scOwnMinHook = false; }
        return;
    }

    g_scInitialized = true;
    ScLog(TEXT_RUEN("  SaveCleaner активен: каждый сейв будет проверяться сразу после записи.", "  SaveCleaner active: every save will be checked right after writing."));
}

void ShutdownSaveCleaner()
{
    if (!g_scLog && !g_scInitialized) return;
    if (!g_scInitialized && g_scLog)
    {
        ScLog(TEXT_RUEN("SaveCleaner: не был инициализирован.", "SaveCleaner: was not initialized."));
        return;
    }

    ScLog(TEXT_RUEN("ОТКЛЮЧЕНИЕ SAVECLEANER:", "SAVECLEANER SHUTDOWN:"));

    g_scInitialized = false;
    HMODULE base = GetModuleHandleA(NULL);
    if (pOriginal_SaveFinalize)
    {
        LPVOID fn = (LPVOID)((unsigned char*)base + FinalizeRva());
        MH_DisableHook(fn);
        MH_RemoveHook(fn);
        pOriginal_SaveFinalize = NULL;
        g_scRetAddr = 0;
        ScLog(TEXT_RUEN("  -> Хук финализации снят.", "  -> Finalize hook removed."));
    }
    if (g_scOwnMinHook)
    {
        MH_Uninitialize();
        g_scOwnMinHook = false;
        ScLog(TEXT_RUEN("  -> MinHook погашен (был нашим).", "  -> MinHook uninitialized (it was ours)."));
    }
    ScLog(TEXT_RUEN("  Диагностика: перехвачено вызовов %d, совпадений с фильтром «запись» %d.",
                   "  Diagnostics: %d calls intercepted, %d matched the \"write\" filter."),
        (int)g_scCallCount, (int)g_scMatchCount);
    for (int i = 0; i < 64 && g_scSamples[i].ret != 0; ++i)
        ScLog(TEXT_RUEN("    адрес возврата 0x%08X: %d вызов(ов)", "    return address 0x%08X: %d call(s)"), (unsigned)g_scSamples[i].ret, (int)g_scSamples[i].cnt);
    ScLog(TEXT_RUEN("SAVECLEANER ОТКЛЮЧЕН.", "SAVECLEANER SHUT DOWN."));
}
