// src/3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.cpp
#include "stdafx.h"
#include <windows.h>
#include <intrin.h>
#include "Headers_3EngineHealthMonitorSystem/Core/CoreScannerDefines.h"
#include "Headers_3EngineHealthMonitorSystem/Modules_organs/FileSystemMonitor.h"
#include "MinHook.h"
#include "mw_layout.h"
// --- 1. Создаём "память" для хранения оригинальных функций ---
// Нам нужно сохранить указатели на настоящие CreateFileA/CreateFileW, чтобы вызывать их после нашей работы.
typedef HANDLE(WINAPI* CREATEFILEA_T)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI* CREATEFILEW_T)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
CREATEFILEA_T pOriginal_CreateFileA = NULL;
CREATEFILEW_T pOriginal_CreateFileW = NULL;
/////////////////////////////////////////////////////////////////////////////
// G.4 (шаг 5): хук центрального ридера ресурсов (off_7C29E4 = sub_47A810).
// --------------------------------------------------------------------------
// Через него движок читает ВСЕ ресурсы по ЛОГИЧЕСКОМУ имени: и loose-файлы
// из папок (их видит и CreateFileA/W), и файлы из BSA-архивов (которые мимо
// CreateFile невидимы). Вердикт в логе - определённый: "ПОЛНАЯ ПАПКА"
// (путь до файла) или "БСА-АРХИВ" (имя архива).
typedef int(__cdecl* BSA_READER_T)(const char* name, int mode, int bufSize);
BSA_READER_T pOriginal_BsaReader = NULL;
static LPVOID g_bsaReaderFn = NULL;
static volatile bool g_inBsaDetour = false;
static volatile LONG g_bsaCalls = 0;      // всего вызовов ридера
static volatile LONG g_bsaLoose = 0;      // из них ресурс лежал в папке
static volatile LONG g_bsaArchived = 0;   // из них ресурс лежал в BSA
static volatile LONG g_bsaNotFound = 0;   // из них ресурс не найден
static volatile LONG g_bsaLogged = 0;     // сколько залогировано детально
static const LONG kBsLogLimit = 200;      // лимит детальных логов ридера
static const LONG kBsStatLimit = 20000;   // лимит разрешения (папка/БСА)
// Адреса, выводимые ИЗ захуканной функции (одинаковы в M/MT/MB):
// резолвер = fn + 0x8C + rel32 (call sub_47A960 на +0x87),
// менеджер архивов = *(DWORD*)(fn + 0x9E) (mov ecx,[abs] на +0x9C).
static int(__cdecl* g_pBsaResolve)(const char*, char*) = NULL;
static DWORD g_bsaManagerVa = 0;
static volatile bool g_inFileDetour = false; // Фаза 1.2: НЕ __declspec(thread)! CreateFileA может вызваться из ранней
// инициализации потока (LdrpGetNewTlsVector), когда TLS-вектор потока ещё не создан - доступ
// к TLS-переменной даст AV по нулевому __tls_array (см. MemoryMonitor.cpp).
// Фаза 1.4: лимиты логирования, чтобы не топить кучу CRT-вызовами во время
// горячей загрузки игры (FS+MEM вместе проявляли баг кучи Morrowind - краш
// в LFH-аллокаторе). Первые N вызовов логируются, дальше - только счётчики.
static const LONG kFsLogLimit = 200;   // лимит детальных логов успешных вызовов
static const LONG kFsErrLogLimit = 50; // лимит детальных логов ошибок
// G.2: лимит для статистики (топы файлов/расширений/возвратов считаем по первым
// kFsStatLimit вызовам - дальше хватит общего счётчика, чтобы не грузить горячий путь).
static const LONG kFsStatLimit = 20000;
static volatile LONG g_fsCalls = 0;    // всего вызовов CreateFileA/W
static volatile LONG g_fsErrors = 0;   // из них неудачных
static volatile LONG g_fsNotFound = 0; // из них "файл не найден" (ERROR_FILE_NOT_FOUND/PATH_NOT_FOUND)
static volatile LONG g_fsLogged = 0;   // сколько уже залогировано детально
static volatile LONG g_fsErrLogged = 0; // сколько ошибок уже залогировано детально
// Фаза 2.1: префиксы системных путей - такие вызовы СЧИТАЕМ, но НЕ логируем
// детально (это шум Windows/рантайма, а не работа игры с ресурсами).
static char g_winDir[248] = { 0 };      // C:\Windows (реальный, с диска)
static char g_progFiles[248] = { 0 };   // Program Files
static char g_progFilesX86[248] = { 0 };// Program Files (x86)
static char g_tempPath[248] = { 0 };    // %TEMP%
static char g_ownTextDir[248] = { 0 };  // <каталог exe>\text_DLL - наши собственные логи/дампы
static size_t g_winDirLen = 0, g_progFilesLen = 0, g_progFilesX86Len = 0, g_tempPathLen = 0, g_ownTextDirLen = 0;
// G.2: каталог игры - для превращения относительных имён ("Data Files\...")
// в полные пути в логе. Имя уникальное (g_fsGameDir), чтобы LTCG не слил
// эту переменную с чужими статиками одинаковой формы.
static char g_fsGameDir[MAX_PATH] = { 0 };
static size_t g_fsGameDirLen = 0;
// G.2: таблицы статистики.
typedef struct { char name[128]; volatile LONG count; } FsFileStat;   // топ горячих файлов
typedef struct { char ext[16];  volatile LONG count; } FsExtStat;     // счётчики по расширениям
typedef struct { DWORD addr;    volatile LONG count; } FsRetStat;     // адреса возврата (кто вызвал)
static FsFileStat g_fsHotFiles[256];
static FsExtStat  g_fsExts[64];
static FsRetStat  g_fsRetSites[64];
/////////////////////////////////////////////////////////////////////////////
// FsIsSystemPath
// --------------------------------------------------------------------------
// Быстрая проверка: системный ли это путь (по префиксу, без учёта регистра).
// Используется, чтобы не засорять диагностику шумом рантайма.
/////////////////////////////////////////////////////////////////////////////
static bool FsIsSystemPath(const char* path)
{
    if (path == NULL) return false;
    if (g_winDirLen && _strnicmp(path, g_winDir, g_winDirLen) == 0) return true;
    if (g_progFilesLen && _strnicmp(path, g_progFiles, g_progFilesLen) == 0) return true;
    if (g_progFilesX86Len && _strnicmp(path, g_progFilesX86, g_progFilesX86Len) == 0) return true;
    if (g_tempPathLen && _strnicmp(path, g_tempPath, g_tempPathLen) == 0) return true;
    if (g_ownTextDirLen && _strnicmp(path, g_ownTextDir, g_ownTextDirLen) == 0) return true;
    return false;
}
/////////////////////////////////////////////////////////////////////////////
// VerifyEngineBytes (локальная копия, как в других мониторах)
// --------------------------------------------------------------------------
static bool VerifyEngineBytes(const unsigned char* addr, const unsigned char* sig, size_t len)
{
    for (size_t i = 0; i < len; ++i)
    {
        if (addr[i] != sig[i]) return false;
    }
    return true;
}
/////////////////////////////////////////////////////////////////////////////
// G.4 (шаг 5): раскладка BSA-ридера по версиям (RVA + 16-байт сигнатура).
// --------------------------------------------------------------------------
struct FsBsaLayout
{
    DWORD readerRva;
    DWORD sigLen;
    const unsigned char* sig;
};
static const unsigned char kBsaReaderSigM[]  = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x6C,0x53,0x71,0x00,0x50,0x64,0x89 };
static const unsigned char kBsaReaderSigMT[] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x1C,0x1C,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kBsaReaderSigMT14[] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x9C,0x4A,0x72,0x00,0x50,0x64,0x89 };
static const unsigned char kBsaReaderSigMB[] = { 0x64,0xA1,0x00,0x00,0x00,0x00,0x6A,0xFF,0x68,0x6C,0xB0,0x72,0x00,0x50,0x64,0x89 };
static const FsBsaLayout kBsaLayoutM  = { 0x75B10, 16, kBsaReaderSigM };
static const FsBsaLayout kBsaLayoutMT = { 0x76140, 16, kBsaReaderSigMT };
// 1.4.1313: SEH 0x724A9C; старый MT-сиг не матчится
static const FsBsaLayout kBsaLayoutMT14 = { 0x783D0, 16, kBsaReaderSigMT14 };
static const FsBsaLayout kBsaLayoutMB = { 0x7A810, 16, kBsaReaderSigMB };
/////////////////////////////////////////////////////////////////////////////
// G.2: FsDecodeAccess / FsDispositionName
// --------------------------------------------------------------------------
// Превращаем dwDesiredAccess и dwCreationDisposition в читаемые строки.
/////////////////////////////////////////////////////////////////////////////
static void FsDecodeAccess(DWORD access, char* out, size_t outSize)
{
    bool r = (access & GENERIC_READ) != 0;
    bool w = (access & GENERIC_WRITE) != 0;
    if (r && w)      strcpy_s(out, outSize, "R/W");
    else if (r)      strcpy_s(out, outSize, "R");
    else if (w)      strcpy_s(out, outSize, "W");
    else             sprintf_s(out, outSize, "0x%X", (unsigned)access);
}
static const char* FsDispositionName(DWORD disp)
{
    switch (disp)
    {
    case CREATE_NEW:        return "CREATE_NEW";
    case CREATE_ALWAYS:     return "CREATE_ALWAYS";
    case OPEN_EXISTING:     return "OPEN_EXISTING";
    case OPEN_ALWAYS:       return "OPEN_ALWAYS";
    case TRUNCATE_EXISTING: return "TRUNCATE_EXISTING";
    default:                return "?";
    }
}
/////////////////////////////////////////////////////////////////////////////
// G.2: BuildFsPath
// --------------------------------------------------------------------------
// Полный путь для лога: абсолютные имена копируем как есть, префикс ".\"
// срезаем, относительные достраиваем каталогом игры.
/////////////////////////////////////////////////////////////////////////////
static void BuildFsPath(char* out, size_t outSize, const char* name)
{
    out[0] = 0;
    if (name == NULL || outSize == 0) return;
    if (name[1] == ':')
    {
        lstrcpynA(out, name, (int)outSize);
        return;
    }
    const char* src = name;
    if (name[0] == '.' && (name[1] == '\\' || name[1] == '/')) src = name + 2;
    size_t used = 0;
    if (g_fsGameDirLen > 0)
    {
        lstrcpynA(out, g_fsGameDir, (int)outSize);
        used = lstrlenA(out);
    }
    if (used > 0 && used < outSize - 1)
    {
        char last = out[used - 1];
        if (last != '\\' && last != '/') { out[used++] = '\\'; out[used] = 0; }
    }
    if (used < outSize - 1) lstrcpynA(out + used, src, (int)(outSize - used));
}
/////////////////////////////////////////////////////////////////////////////
// G.2: хеш и счётчики статистики (топ файлов / расширения / адреса возврата)
/////////////////////////////////////////////////////////////////////////////
static unsigned FsHashName(const char* s)
{
    unsigned h = 2166136261u;
    while (*s) { h = (h ^ (unsigned char)*s) * 16777619u; s++; }
    return h;
}
static void CountFsFile(const char* path)
{
    unsigned idx = FsHashName(path) & 255;
    for (int i = 0; i < 8; i++)
    {
        FsFileStat* slot = &g_fsHotFiles[(idx + i) & 255];
        if (slot->name[0] == 0)
        {
            lstrcpynA(slot->name, path, 128);
            InterlockedIncrement(&slot->count);
            return;
        }
        if (lstrcmpA(slot->name, path) == 0)
        {
            InterlockedIncrement(&slot->count);
            return;
        }
    }
}
static void CountFsExt(const char* path)
{
    const char* base = path;
    const char* p = path;
    while (*p) { if (*p == '\\' || *p == '/') base = p + 1; p++; }
    const char* dot = NULL;
    const char* q = base;
    int n = 0;
    while (*q) { if (*q == '.') dot = q; q++; n++; }
    int extLen = 0;
    if (dot != NULL) extLen = n - (int)(dot - base) - 1;
    if (extLen <= 0 || extLen > 8) return; // "." и слишком длинные хвосты не считаем
    char ext[16];
    lstrcpynA(ext, dot, 16);
    unsigned idx = FsHashName(ext) & 63;
    for (int i = 0; i < 8; i++)
    {
        FsExtStat* slot = &g_fsExts[(idx + i) & 63];
        if (slot->ext[0] == 0)
        {
            lstrcpynA(slot->ext, ext, 16);
            InterlockedIncrement(&slot->count);
            return;
        }
        if (lstrcmpiA(slot->ext, ext) == 0)
        {
            InterlockedIncrement(&slot->count);
            return;
        }
    }
}
static void CountFsRet(DWORD addr)
{
    unsigned idx = (addr >> 4) & 63;
    for (int i = 0; i < 8; i++)
    {
        FsRetStat* slot = &g_fsRetSites[(idx + i) & 63];
        if (slot->addr == 0)
        {
            slot->addr = addr;
            InterlockedIncrement(&slot->count);
            return;
        }
        if (slot->addr == addr)
        {
            InterlockedIncrement(&slot->count);
            return;
        }
    }
}
/////////////////////////////////////////////////////////////////////////////
// G.2: FsResolveAddress
// --------------------------------------------------------------------------
// Адрес возврата -> "модуль+0xСмещение" (kernel32, без psapi).
/////////////////////////////////////////////////////////////////////////////
static void FsResolveAddress(void* addr, char* out, size_t outSize)
{
    HMODULE hMod = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)addr, &hMod) && hMod != NULL)
    {
        char modPath[MAX_PATH];
        if (GetModuleFileNameA(hMod, modPath, MAX_PATH) > 0)
        {
            const char* name = strrchr(modPath, '\\');
            name = (name != NULL) ? (name + 1) : modPath;
            DWORD off = (DWORD)((DWORD_PTR)addr - (DWORD_PTR)hMod);
            sprintf_s(out, outSize, "%s+0x%X", name, off);
            return;
        }
    }
    sprintf_s(out, outSize, "0x%08X", (unsigned)(DWORD_PTR)addr);
}
/////////////////////////////////////////////////////////////////////////////
// FsPreLog / FsPostLog
// --------------------------------------------------------------------------
// Общая логика для CreateFileA и CreateFileW: шаг А (до вызова оригинала)
// решает, логировать ли детально; шаг В (после) разбирает результат.
// G.2: добавлены флаги доступа, режим создания, полный путь и адрес возврата.
/////////////////////////////////////////////////////////////////////////////
static void FsPreLog(const char* path, DWORD access, DWORD disposition, void* retAddr, LONG* callNo, bool* logThis)
{
    *callNo = InterlockedIncrement(&g_fsCalls);
    bool isSystem = FsIsSystemPath(path);
    // Детально пишем только первые kFsLogLimit вызовов И только не-системные пути.
    *logThis = (*callNo <= kFsLogLimit) && !isSystem;
    // G.2: статистику (топы) считаем по первым kFsStatLimit не-системным вызовам.
    if (!isSystem && *callNo <= kFsStatLimit)
    {
        CountFsFile(path);
        CountFsExt(path);
        CountFsRet((DWORD)(DWORD_PTR)retAddr);
    }
    if (*logThis)
    {
        InterlockedIncrement(&g_fsLogged);
        char accessStr[24];
        FsDecodeAccess(access, accessStr, sizeof(accessStr));
        char full[560];
        BuildFsPath(full, sizeof(full), path);
        DEEP_SCAN_LOG(TEXT_RUEN("Перехвачен вызов CreateFile: \"%s\" -> \"%s\" | доступ=%s, создание=%s | ret=0x%08X", "Intercepted CreateFile call: \"%s\" -> \"%s\" | access=%s, disposition=%s | ret=0x%08X"),
            path, full, accessStr, FsDispositionName(disposition), (unsigned)(DWORD_PTR)retAddr);
    }
}
static void FsPostLog(HANDLE hFile, const char* path, bool logThis, void* retAddr)
{
    if (hFile == INVALID_HANDLE_VALUE)
    {
        // Ошибки логируем детально только первые kFsErrLogLimit (Фаза 1.4),
        // дальше - счётчик. Морровинд нормально "промахивается" мимо файлов,
        // сотни ошибок CREATE - штатное поведение поиска ресурсов.
        InterlockedIncrement(&g_fsErrors);
        if (InterlockedIncrement(&g_fsErrLogged) <= kFsErrLogLimit)
        {
            DWORD errorCode = GetLastError();
            // Фаза 2.1: отдельно помечаем "файл не найден" - это самый частый
            // и самый информативный для моддера случай (игра искала ресурс
            // и не нашла). Для него не нужен длинный системный текст.
            if (errorCode == ERROR_FILE_NOT_FOUND || errorCode == ERROR_PATH_NOT_FOUND)
            {
                InterlockedIncrement(&g_fsNotFound);
                DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. ФАЙЛ НЕ НАЙДЕН (код %lu). Искали: \"%s\" | ret=0x%08X", "  -> RESULT: FAILURE. FILE NOT FOUND (code %lu). Looked for: \"%s\" | ret=0x%08X"),
                    errorCode, path, (unsigned)(DWORD_PTR)retAddr);
            }
            else
            {
                char errorMsg[256];
                FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                    NULL, errorCode, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                    errorMsg, sizeof(errorMsg), NULL);
                DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: НЕУДАЧА. Код ошибки: %lu - %s", "  -> RESULT: FAILURE. Error code: %lu - %s"), errorCode, errorMsg);
            }
        }
    }
    else
    {
        // Успех логируем только если вызов попал в лимит детального лога (Фаза 1.4).
        if (logThis)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("  -> РЕЗУЛЬТАТ: УСПЕХ. Хэндл файла: 0x%p", "  -> RESULT: SUCCESS. File handle: 0x%p"), hFile);
        }
    }
}
/////////////////////////////////////////////////////////////////////////////
// Detour_CreateFileA
// --------------------------------------------------------------------------
// НАШ ШПИОН. Эта функция будет вызываться ВМЕСТО оригинальной CreateFileA.
/////////////////////////////////////////////////////////////////////////////
static HANDLE WINAPI Detour_CreateFileA(
    LPCSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
)
{
    // Защита от рекурсии: CreateFileA вызывается и из нашего же флаша логов.
    // Логируем только самый внешний вызов, вложенные пропускаем молча.
    if (g_inFileDetour)
    {
        return pOriginal_CreateFileA(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
            dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
    }
    g_inFileDetour = true;
    // G.2: адрес возврата (кто из движка запросил файл) - снимаем ДО вызова оригинала.
    void* retAddr = _ReturnAddress();
    // --- Шаг А: Логируем факт запроса, но с лимитом (Фаза 1.4) ---
    LONG callNo = 0;
    bool logThis = false;
    FsPreLog(lpFileName ? lpFileName : "(null)", dwDesiredAccess, dwCreationDisposition, retAddr, &callNo, &logThis);
    // --- Шаг Б: Вызываем ОРИГИНАЛЬНУЮ функцию ---
    HANDLE hFile = pOriginal_CreateFileA(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile
    );
    // --- Шаг В: Анализируем результат ---
    FsPostLog(hFile, lpFileName ? lpFileName : "(null)", logThis, retAddr);
    // --- Шаг Г: Возвращаем результат обратно в игру ---
    g_inFileDetour = false;
    return hFile;
}
/////////////////////////////////////////////////////////////////////////////
// Detour_CreateFileW
// --------------------------------------------------------------------------
// Фаза 2.1: тот же шпион для UNICODE-версии. Многие системные библиотеки
// и часть игры ходят в W-вариант, раньше мы их не видели.
/////////////////////////////////////////////////////////////////////////////
static HANDLE WINAPI Detour_CreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile
)
{
    if (g_inFileDetour)
    {
        return pOriginal_CreateFileW(lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
            dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
    }
    g_inFileDetour = true;
    void* retAddr = _ReturnAddress();
    // Конвертируем UNICODE-путь в ANSI для единого лога (буфер на стеке, без кучи).
    char pathA[520];
    pathA[0] = 0;
    if (lpFileName != NULL)
    {
        WideCharToMultiByte(CP_ACP, 0, lpFileName, -1, pathA, sizeof(pathA), NULL, NULL);
        pathA[sizeof(pathA) - 1] = 0;
    }
    else
    {
        strcpy_s(pathA, "(null)");
    }
    LONG callNo = 0;
    bool logThis = false;
    FsPreLog(pathA, dwDesiredAccess, dwCreationDisposition, retAddr, &callNo, &logThis);
    HANDLE hFile = pOriginal_CreateFileW(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile
    );
    FsPostLog(hFile, pathA, logThis, retAddr);
    g_inFileDetour = false;
    return hFile;
}
/////////////////////////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
// Detour_BsaReader
// --------------------------------------------------------------------------
// ВТОРОЙ глаз файлового монитора: вызывается ВМЕСТО ридера ресурсов.
// Сначала отдаём управление оригиналу, затем резолвим так же, как игра
// (2 = в BSA, 1 = папка, 0 = не найдено) и пишем честный вердикт.
/////////////////////////////////////////////////////////////////////////////
static int __cdecl Detour_BsaReader(const char* name, int mode, int bufSize)
{
    if (g_inBsaDetour)
    {
        return pOriginal_BsaReader(name, mode, bufSize);
    }
    g_inBsaDetour = true;

    // Сначала оригинал: игра делает свою работу как обычно.
    int result = pOriginal_BsaReader(name, mode, bufSize);

    // Дальше - только наблюдение (первые kBsStatLimit несистемных вызовов).
    LONG callNo = InterlockedIncrement(&g_bsaCalls);
    if (callNo <= kBsStatLimit && name != NULL && name[0] != 0 && !FsIsSystemPath(name))
    {
        int verdict = 0;
        char resolved[780];
        resolved[0] = 0;
        if (mode == 1)
        {
            // Прямое чтение: вызывающий сам знает путь к файлу.
            verdict = 1;
            lstrcpynA(resolved, name, sizeof(resolved) - 1);
        }
        else if (g_pBsaResolve != NULL)
        {
            verdict = g_pBsaResolve(name, resolved);
        }

        if (verdict == 2)
        {
            InterlockedIncrement(&g_bsaArchived);
        }
        else if (verdict == 1)
        {
            InterlockedIncrement(&g_bsaLoose);
        }
        else
        {
            InterlockedIncrement(&g_bsaNotFound);
        }

        if (InterlockedIncrement(&g_bsaLogged) <= kBsLogLimit)
        {
            void* retAddr = _ReturnAddress();
            if (verdict == 2)
            {
                // Имя архива из кэша менеджера: *(manager+4) = нода архива,
                // имя лежит в ноде по смещению +176 (strcpy(this+176, имя)).
                char arc[280];
                arc[0] = 0;
                if (g_bsaManagerVa != 0)
                {
                    __try
                    {
                    DWORD mgr = *(DWORD*)g_bsaManagerVa;
                    if (mgr != 0)
                    {
                        DWORD node = *(DWORD*)(mgr + 4);
                        if (node != 0)
                        {
                            const char* p = (const char*)(node + 176);
                            if (_strnicmp(p, "Data Files\\", 11) == 0) p += 11;
                            if (p[0] != 0) lstrcpynA(arc, p, sizeof(arc) - 1);
                        }
                    }
                    }
                    __except (EXCEPTION_EXECUTE_HANDLER)
                    {
                        arc[0] = 0;
                    }
                }
                DEEP_SCAN_LOG(TEXT_RUEN("BSA-ридер: \"%s\" -> БСА-АРХИВ: \"%s\" | ret=0x%08X", "BSA reader: \"%s\" -> BSA ARCHIVE: \"%s\" | ret=0x%08X"),
                    name, arc[0] ? arc : "?", (unsigned)(DWORD_PTR)retAddr);
            }
            else if (verdict == 1)
            {
                char full[560];
                BuildFsPath(full, sizeof(full), resolved);
                DEEP_SCAN_LOG(TEXT_RUEN("BSA-ридер: \"%s\" -> ПОЛНАЯ ПАПКА: \"%s\" | ret=0x%08X", "BSA reader: \"%s\" -> LOOSE FOLDER: \"%s\" | ret=0x%08X"),
                    name, full, (unsigned)(DWORD_PTR)retAddr);
            }
            else
            {
                DEEP_SCAN_LOG(TEXT_RUEN("BSA-ридер: \"%s\" -> НЕ НАЙДЕН | ret=0x%08X", "BSA reader: \"%s\" -> NOT FOUND | ret=0x%08X"),
                    name, (unsigned)(DWORD_PTR)retAddr);
            }
        }
    }

    g_inBsaDetour = false;
    return result;
}

// InitFileSystemMonitor
// --------------------------------------------------------------------------
// Активирует наш "шпионский" модуль.
/////////////////////////////////////////////////////////////////////////////
void InitFileSystemMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Инициализация Файлового Монитора...", "Initializing File System Monitor..."));
    // Фаза 2.1: считаем системные префиксы ОДИН раз (до установки хуков).
    g_winDirLen = GetWindowsDirectoryA(g_winDir, sizeof(g_winDir) - 1);
    g_progFilesLen = GetEnvironmentVariableA("ProgramFiles", g_progFiles, sizeof(g_progFiles) - 1);
    g_progFilesX86Len = GetEnvironmentVariableA("ProgramFiles(x86)", g_progFilesX86, sizeof(g_progFilesX86) - 1);
    g_tempPathLen = GetTempPathA(sizeof(g_tempPath) - 1, g_tempPath);
    // <каталог exe>\text_DLL - каталог наших собственных логов (не считаем их "игрой").
    {
        char exePath[248];
        DWORD n = GetModuleFileNameA(NULL, exePath, sizeof(exePath) - 1);
        if (n > 0)
        {
            char* slash = strrchr(exePath, '\\');
            if (slash != NULL)
            {
                *slash = 0;
                sprintf_s(g_ownTextDir, "%s\\text_DLL", exePath);
                g_ownTextDirLen = strlen(g_ownTextDir);
            }
        }
    }
    // G.2: каталог игры - для полных путей относительных имён.
    g_fsGameDirLen = 0;
    {
        char exePath[MAX_PATH];
        DWORD n = GetModuleFileNameA(NULL, exePath, MAX_PATH);
        if (n > 0)
        {
            lstrcpynA(g_fsGameDir, exePath, MAX_PATH);
            int len = lstrlenA(g_fsGameDir);
            while (len > 0 && g_fsGameDir[len - 1] != '\\') --len;
            g_fsGameDir[len] = 0;
            g_fsGameDirLen = (size_t)len;
            DEEP_SCAN_LOG(TEXT_RUEN("Каталог игры для полных путей: \"%s\"", "Game directory for full paths: \"%s\""), g_fsGameDir);
        }
    }
    // G.2: обнуляем таблицы статистики перед новой сессией.
    memset(g_fsHotFiles, 0, sizeof(g_fsHotFiles));
    memset(g_fsExts, 0, sizeof(g_fsExts));
    memset(g_fsRetSites, 0, sizeof(g_fsRetSites));
    // Сбрасываем счётчики и лимиты перед новой сессией (Фаза 1.4).
    InterlockedExchange(&g_fsCalls, 0);
    InterlockedExchange(&g_fsErrors, 0);
    InterlockedExchange(&g_fsNotFound, 0);
    InterlockedExchange(&g_fsLogged, 0);
    InterlockedExchange(&g_fsErrLogged, 0);
    InterlockedExchange(&g_bsaCalls, 0);
    InterlockedExchange(&g_bsaLoose, 0);
    InterlockedExchange(&g_bsaArchived, 0);
    InterlockedExchange(&g_bsaNotFound, 0);
    InterlockedExchange(&g_bsaLogged, 0);
    // Создаём хуки. Цель - CreateFileA/CreateFileW из kernel32.dll.
    // Указатели берём через GetProcAddress, чтобы не зависеть от импорт-таблицы.
    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPVOID pCreateFileA = (LPVOID)GetProcAddress(hKernel32, "CreateFileA");
    LPVOID pCreateFileW = (LPVOID)GetProcAddress(hKernel32, "CreateFileW");
    if (MH_CreateHook(pCreateFileA, &Detour_CreateFileA, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileA)) != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать хук для CreateFileA!", "ERROR: Failed to create hook for CreateFileA!"));
        return;
    }
    if (MH_EnableHook(pCreateFileA) != MH_OK)
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось включить хук для CreateFileA!", "ERROR: Failed to enable hook for CreateFileA!"));
        return;
    }
    // Фаза 2.1: CreateFileW.
    if (pCreateFileW != NULL)
    {
        if (MH_CreateHook(pCreateFileW, &Detour_CreateFileW, reinterpret_cast<LPVOID*>(&pOriginal_CreateFileW)) != MH_OK)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: Не удалось создать хук для CreateFileW!", "WARNING: Failed to create hook for CreateFileW!"));
        }
        else if (MH_EnableHook(pCreateFileW) != MH_OK)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: Не удалось включить хук для CreateFileW!", "WARNING: Failed to enable hook for CreateFileW!"));
        }
        else
        {
            DEEP_SCAN_LOG(TEXT_RUEN("Хук на CreateFileW установлен.", "Hook on CreateFileW installed."));
        }
    }
    else
    {
        DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: CreateFileW не найден в kernel32.dll!", "WARNING: CreateFileW not found in kernel32.dll!"));
    }
    // G.4 (шаг 5): хук центрального ридера ресурсов (BSA + loose).
    {
        const FsBsaLayout* lay = NULL;
        switch (mw_version)
        {
        case MW_MORROWIND: lay = &kBsaLayoutM; break;
        case MW_TRIBUNAL:  lay = &kBsaLayoutMT; break;
        case MW_TRIBUNAL14: lay = &kBsaLayoutMT14; break;
        case MW_BLOODMOON: lay = &kBsaLayoutMB; break;
        default:           lay = NULL; break;
        }
        if (lay == NULL)
        {
            DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: неизвестная версия движка - хук BSA-ридера пропущен.", "WARNING: unknown engine version - BSA reader hook skipped."));
        }
        else
        {
            unsigned char* fn = (unsigned char*)GetModuleHandleA(NULL) + lay->readerRva;
            if (!VerifyEngineBytes(fn, lay->sig, lay->sigLen))
            {
                DEEP_SCAN_LOG(TEXT_RUEN("ПРЕДУПРЕЖДЕНИЕ: сигнатура BSA-ридера не совпала - хук пропущен.", "WARNING: BSA reader signature did not match - hook skipped."));
            }
            else if (MH_CreateHook(fn, &Detour_BsaReader, reinterpret_cast<LPVOID*>(&pOriginal_BsaReader)) != MH_OK)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось создать хук для BSA-ридера!", "ERROR: Failed to create hook for BSA reader!"));
            }
            else if (MH_EnableHook(fn) != MH_OK)
            {
                DEEP_SCAN_LOG(TEXT_RUEN("ОШИБКА: Не удалось включить хук для BSA-ридера!", "ERROR: Failed to enable hook for BSA reader!"));
            }
            else
            {
                g_bsaReaderFn = fn;
                // Резолвер и менеджер архивов выводим из самой функции
                // (call rel32 на +0x87 и mov ecx,[abs] на +0x9C - оффсеты
                // проверены и одинаковы во всех трёх версиях M/MT/MB).
                if (fn[0x87] == 0xE8)
                {
                    g_pBsaResolve = (int(__cdecl*)(const char*, char*))(fn + 0x8C + *(LONG*)(fn + 0x88));
                }
                if (fn[0x9C] == 0x8B && fn[0x9D] == 0x0D)
                {
                    g_bsaManagerVa = *(DWORD*)(fn + 0x9E);
                }
                // Список BSA из Morrowind.ini (секция [Archives]) - контекст лога.
                {
                    char iniPath[MAX_PATH];
                    lstrcpynA(iniPath, g_fsGameDir, MAX_PATH - 16);
                    lstrcatA(iniPath, "Morrowind.ini");
                    char keys[4096];
                    keys[sizeof(keys) - 2] = 0;
                    keys[sizeof(keys) - 1] = 0;
                    GetPrivateProfileStringA("Archives", NULL, "", keys, sizeof(keys) - 1, iniPath);
                    keys[sizeof(keys) - 2] = 0;
                    keys[sizeof(keys) - 1] = 0;
                    char arcList[1024];
                    arcList[0] = 0;
                    int pos = 0;
                    for (const char* k = keys; k + 1 < keys + sizeof(keys) && *k != 0; k += lstrlenA(k) + 1)
                    {
                        char val[120];
                        GetPrivateProfileStringA("Archives", k, "", val, sizeof(val) - 1, iniPath);
                        if (val[0] == 0) continue;
                        int len = lstrlenA(val);
                        if (pos + len + 2 >= (int)sizeof(arcList)) break;
                        if (pos > 0) { arcList[pos++] = ','; arcList[pos++] = ' '; }
                        lstrcpynA(arcList + pos, val, sizeof(arcList) - pos - 1);
                        pos += len;
                    }
                    DEEP_SCAN_LOG(TEXT_RUEN("BSA-ридер: архивы из Morrowind.ini [Archives]: %s", "BSA reader: archives from Morrowind.ini [Archives]: %s"), arcList[0] ? arcList : TEXT_RUEN("(пусто)", "(empty)"));
                }
                DEEP_SCAN_LOG(TEXT_RUEN("Хук на BSA-ридер установлен.", "Hook on BSA reader installed."));
            }
        }
    }
    DEEP_SCAN_LOG(TEXT_RUEN("Файловый Монитор активирован. Хук на CreateFileA установлен.", "File System Monitor activated. Hook on CreateFileA installed."));
}
/////////////////////////////////////////////////////////////////////////////
// ShutdownFileSystemMonitor
// --------------------------------------------------------------------------
// Корректно отключает наш модуль.
/////////////////////////////////////////////////////////////////////////////
void ShutdownFileSystemMonitor()
{
    DEEP_SCAN_LOG(TEXT_RUEN("Отключение Файлового Монитора...", "Shutting down File System Monitor..."));
    // Отключаем и удаляем хуки, возвращая всё в исходное состояние.
    HMODULE hKernel32 = GetModuleHandleA("kernel32.dll");
    LPVOID pCreateFileA = (LPVOID)GetProcAddress(hKernel32, "CreateFileA");
    LPVOID pCreateFileW = (LPVOID)GetProcAddress(hKernel32, "CreateFileW");
    MH_DisableHook(pCreateFileA);
    MH_RemoveHook(pCreateFileA);
    if (pCreateFileW != NULL)
    {
        MH_DisableHook(pCreateFileW);
        MH_RemoveHook(pCreateFileW);
    }
    // G.4 (шаг 5): снимаем хук BSA-ридера.
    if (g_bsaReaderFn != NULL)
    {
        MH_DisableHook(g_bsaReaderFn);
        MH_RemoveHook(g_bsaReaderFn);
        g_bsaReaderFn = NULL;
    }
    // Итоговая сводка за сессию (Фаза 1.4/2.1).
    DEEP_SCAN_LOG(TEXT_RUEN("ИТОГИ СЕССИИ: вызовов = %d, ошибок = %d, из них \"файл не найден\" = %d (детально: %d вызовов, %d ошибок)", "SESSION SUMMARY: calls = %d, errors = %d, of which \"file not found\" = %d (detailed: %d calls, %d errors)"),
        (int)g_fsCalls, (int)g_fsErrors, (int)g_fsNotFound, (int)g_fsLogged, (int)g_fsErrLogged);
    // G.2: топ горячих файлов. Сортируем "выбором максимума", обнуляя напечатанное.
    DEEP_SCAN_LOG(TEXT_RUEN("ТОП горячих файлов (по первым %d вызовам):", "TOP hot files (by first %d calls):"), (int)kFsStatLimit);
    for (int rank = 1; rank <= 10; rank++)
    {
        FsFileStat* best = NULL;
        for (int i = 0; i < 256; i++)
        {
            FsFileStat* s = &g_fsHotFiles[i];
            if (s->name[0] == 0 || s->count <= 0) continue;
            if (best == NULL || s->count > best->count) best = s;
        }
        if (best == NULL) break;
        DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] \"%s\" - %d обращений", "  TOP[%d] \"%s\" - %d accesses"), rank, best->name, (int)best->count);
        InterlockedExchange(&best->count, 0);
    }
    // G.2: счётчики по расширениям.
    DEEP_SCAN_LOG(TEXT_RUEN("Счётчики по расширениям:", "Counters by extension:"));
    for (int rank = 1; rank <= 16; rank++)
    {
        FsExtStat* best = NULL;
        for (int i = 0; i < 64; i++)
        {
            FsExtStat* s = &g_fsExts[i];
            if (s->ext[0] == 0 || s->count <= 0) continue;
            if (best == NULL || s->count > best->count) best = s;
        }
        if (best == NULL) break;
        DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] \"%s\" - %d", "  TOP[%d] \"%s\" - %d"), rank, best->ext, (int)best->count);
        InterlockedExchange(&best->count, 0);
    }
    // G.2: адреса возврата (кто чаще всего ходит к диску).
    DEEP_SCAN_LOG(TEXT_RUEN("ТОП адресов возврата:", "TOP return addresses:"));
    for (int rank = 1; rank <= 12; rank++)
    {
        FsRetStat* best = NULL;
        for (int i = 0; i < 64; i++)
        {
            FsRetStat* s = &g_fsRetSites[i];
            if (s->addr == 0 || s->count <= 0) continue;
            if (best == NULL || s->count > best->count) best = s;
        }
        if (best == NULL) break;
        char resolved[80];
        FsResolveAddress((void*)(DWORD_PTR)best->addr, resolved, sizeof(resolved));
        DEEP_SCAN_LOG(TEXT_RUEN("  ТОП[%d] %s - %d вызовов", "  TOP[%d] %s - %d calls"), rank, resolved, (int)best->count);
        InterlockedExchange(&best->count, 0);
        best->addr = 0;
    }
    // G.4 (шаг 5): итоги BSA-ридера.
    DEEP_SCAN_LOG(TEXT_RUEN("BSA-ридер ИТОГИ (по первым %d вызовам): всего = %d (полная папка = %d, БСА-архив = %d, не найдено = %d; детально = %d)", "BSA reader SUMMARY (by first %d calls): total = %d (loose folder = %d, BSA archive = %d, not found = %d; detailed = %d)"),
        (int)kBsStatLimit, (int)g_bsaCalls, (int)g_bsaLoose, (int)g_bsaArchived, (int)g_bsaNotFound,
        (int)(g_bsaLogged < kBsLogLimit ? g_bsaLogged : kBsLogLimit));
    DEEP_SCAN_LOG(TEXT_RUEN("Файловый Монитор отключен.", "File System Monitor shut down."));
}
/////////////////////////////////////////////////////////////////////////////