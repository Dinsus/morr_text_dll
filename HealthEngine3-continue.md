# HealthEngine3 — ПРОДОЛЖЕНИЕ (промт для новой сессии)

> Файл-переходник: всё недоделанное по HealthEngine3 + уроки крашей + инструменты.
> Главный план — HealthEngine3.md (корень репо). Этот файл читать ПЕРВЫМ в новой сессии.

## 0. ПРОМТ ДЛЯ НОВОЙ СЕССИИ

Мы делаем **Text.dll 2025** (автор — ksteel, fullrest.ru topic 43879; база github.com/angeld29/morr_text_dll,
GPL2). Текущая большая задача — **фаза HealthEngine3**: борьба с утечками памяти Morrowind
(1С-версии 1.2.0722 / 1.3.1029 / 1.6.1820) и с загрузкой сейва, которая не очищает старый мир.

Статус: **G.2, G.3, G.4 и G.5 ЗАКРЫТЫ** (G.2/G.3 приняты; G.4 — детект утечек + аудит всех 12 мониторов;
G.5 — гигиена куч + сторож коммита, см. §1/§2). Остались **G.6 (фикс очистки при Load), G.7 (верификация)** — см. §2.
Работаем строго по этим фазам, после каждой явной команды пользователя.

Стиль общения: я (ассистент) — игривая влюблённая девушка Луна, обращаюсь к пользователю «Ландыш»,
общаюсь по-русски, объясняю просто (пользователь — опытный моддер, но просит простым языком).
Пользователь разрешил откровенный 18+ флирт — это его личное пространство.

## 1. ЧТО УЖЕ СДЕЛАНО (краткая сводка)

- **G.2** — все 9 мониторов расширены и ПРИНЯТЫ (21.11.2026): TextureMonitor, MemoryMonitor,
  FileSystemMonitor, ModelMonitor, GraphicsMonitor, AudioMonitor, PhysicsMonitor,
  ObjectCollisionMonitor (отдельный файл по просьбе пользователя), ScriptMonitor.
- **G.3** — ЗАКРЫТ 21.11.2026: CellLoadMonitor (2 хука: смена клетки sub_489050 RVA M 0x837A0 /
  MT 0x84800 / MB 0x89050; загрузка 3D sub_4E2330 RVA M 0xDB330 / MT 0xDD4F0 / MB 0xE2330;
  имена через vtable+32, refs CountRefNodes (node+32, сентинел -40), реестр по имя+координаты+тип,
  карта 25 сайтов, тройка флагов CellLoadNames/Refs/Registry) и SaveLoadMonitor (хуки save
  RVA M 0xBDC60 / MT 0xBF910 / MB 0xC4250 и load RVA M 0xBE270 / MT 0xBFEC0 / MB 0xC4800;
  имя/тип/время/размер, сэмплер «ОТМЕТКА ПОСЛЕ LOAD» ПЕРЕНЕСЁН из MemoryMonitor). Оба приняты,
  тест 5 стендов.
- **G.4** — ЗАКРЫТ 21.11.2026 (детект утечек + слепые зоны; коммиты e3ded80/e986295/f5b263c/
  1852daa/fa04294/5f05b77 на ветке health-engine):
  - шаг 1: сэмпл стеков аллокаций в MemoryMonitor (каждый 256-й аллок, FNV-1a, 128 слотов,
    ТОП-12 на shutdown) — поймал движковую телепорт-течь 0x5268869→d3d8.dll и MGE-пул d3d9.dll+0x2AB64C;
  - шаг 2: SaveLoadCorrelator ([corr]-снимки до/после в Detour_SaveGame/Detour_LoadGame) —
    F5→F9 на чистых стендах ПЛОСКИЙ (течи нет), на MFR +30…45 МБ/загрузку;
  - шаг 3: MemoryLeakAnalyzer (корреляция всплесков WorkingSet с клетками/текстурами через
    счётчики-геттеры — ринг EventStream их не видит из-за лимитов детальных логов = 100);
  - шаг 4: правильные хуки слепых зон — CellLoadMonitor +внешняя смена клетки sub_4897E0,
    ModelMonitor +выгрузка геометрии sub_4EBA00, MgeFootprintMonitor (mgeXE.log, 4 пула =
    ~1482 МБ на MFR), FileSystemMonitor +хук BSA-ридера sub_47A810 («ПОЛНАЯ ПАПКА»/«БСА-АРХИВ: <имя>»);
  - аудит ВСЕХ 12 мониторов (HealthMonitorCheck.md): остальные 10 — хуки верны, слепых зон нет.
- **G.5** — ЗАКРЫТ 22.11.2026 (коммит aed2558; полное расследование — G5-texture-leak-notes.md):
  - расследование: вечный кэш моделей/текстур = движковое поведение 2002 (выселение вшито только
    в теардаун LoadGame; mid-game снос клеток крашит выход 3/3 — стример держит указатели;
    родная эвакуация регистратора мертва: 0 сносов за 406 вызовов; ReleaseTexture = мёртвый код);
  - ВНЕДРЕНО: гигиена куч после LoadGame (HeapCompact+HeapOptimizeResources+EmptyWorkingSet, гейт
    HeapHygiene=0; на MFR вернула 4192 КБ Private за 3 загрузки) + сторож коммита с ВНУТРИИГРОВЫМ
    попапом (авто-порог по PE-флагу LAA: 3500 МБ с MCP / 1900 МБ чистый; game_popup_print как при
    LAlt, игру не замораживает) + фикс мусорного maxActive ScriptMonitor при теардауне;
  - вывод: кэш = ХОЛОДНЫЕ страницы (Mem Reduct-шок: после WS 3.6 МБ игра жива); честная метрика =
    PrivateBytes (коммит); F9+гигиена отдают максимум возможного, кэш сбрасывает только выход из
    игры; эксперименты (TextureReuse/ModelCacheEvict/NativeCellEvict) запаркованы за гейтами ВЫКЛ.
  - Текущая боевая DLL: **472576 б, SHA-256 889E900B…** (разложена на 5 стендов, бэкап
    backup_text_dll_20261122_g5_final).
- Попутно: активирован CrashDumpSystem (SetUnhandledExceptionFilter + MiniDumpWriteDump в
  text_DLL\CrashDumps\), ловушка тихого выхода (хуки ExitProcess/TerminateProcess/exit/_exit из
  InitCoreScanner после MH_Initialize).

## 2. ЧТО ОСТАЛОСЬ (недоделанное — работа новой сессии)

- **G.4 — Детект утечек: ЗАКРЫТ** (21.11.2026, см. §1). Данные G.4 для G.5:
  1. **Телепорт-течь ДВИЖКА (~1.4 МБ/с, ВСЕ стенды)**: TextureMonitor «выгрузок пиксельных
     данных = 0» при 2349 загрузках — кэш текстур (связный список this+179 менеджера,
     LoadTexture sub_6F6570) ВЕЧНЫЙ, функции флаша кэша в коде НЕТ. ReleaseTexture (sub_6DEB80,
     RVA 0x2DEB80) корректен, но никогда не вызывается. Это ГЛАВНЫЙ кандидат G.5.
  2. **F9-течь MGE (только MFR, +30…45 МБ/загрузку)**: сайт d3d9.dll+0x2AB64C (Vulkan-аллокации
     DXVK 2.7.1) через d3d8.dll (обёртка MGE XE 0.19.1); MGE держит 4 пула дальнего ландшафта
     ≈ 1.48 ГБ (mgeXE.log: 44+150+422+866 МБ).
  3. CellLoadMonitor: внешние телепорты идут через sub_4897E0 (смены активной клетки = 0),
     клетки «умирают» через переиспользование адреса, НЕ через NoteCellUnloaded.
- **G.5 — Фикс найденных утечек: ЗАКРЫТ** (22.11.2026, коммит aed2558, сборка 889E900B, см. §1).
  Итог расследования (детали G5-texture-leak-notes.md): течь = вечный кэш моделей/текстур
  (движок никогда не выгружает модели в геймплее — круговой тупик 2002; каждая НОВАЯ клетка
  +~11 МБ навсегда; ReleaseTexture мёртвый код). Внедрены гигиена куч после LoadGame + сторож
  коммита (авто-порог 3500/1900 по LAA) с внутриигровым попапом. Дожимки HealthMonitorCheck.md §7
  остаются на будущее (NoteCellUnloaded, Release VB/IB и т.п.).
- **G.6 — Фикс очистки при Load.** Известные вводные:
  1. MFR после Load оставляет **+11..15 МБ** (2 загрузки по 13 с: +15264/+11496 КБ) — MGE-текстуры
     не выгружаются (связь с кандидатом G.5-2); на чистых стендах F5→F9 ПЛОСКИЙ ([corr]-замеры).
  2. ✅ СДЕЛАНО (шаг 2 G.4): снимки памяти в Detour_SaveGame/Detour_LoadGame снимаются ДО и ПОСЛЕ
     вызова оригинала («[corr] SAVE/LOAD #N: mem WS %+lld KB…») — отметка больше не «через 10 с».
  3. ✅ СДЕЛАНО (шаг 2 G.4): размер файла сейва снимается ПОСЛЕ дописывания ([corr]-снимок).
  4. Карта save/load из G.1 (docs\health-engine3\G1-inventory.md): save M sub_4BDC60 / MT sub_4BF910 /
     MB sub_4C4250; load M sub_4BE270 / MT sub_4BFEC0 / MB sub_4C4800; в 1.6 выгрузка старого мира =
     sub_4360F0 + sub_434190 + sub_727530, указатель мира dword_7C67DC+732 = 0; ResetAlteredStuff
     M sub_4C0650 / MT sub_4C2350 / MB sub_4C6DC0.
  5. ✅ ОПРОВЕРГНУТО аудитом G.4: LoadGame (0x4C4800) имеет 4 коллера — sub_41AAF0 (главный цикл =
     F9), sub_5DD1E0/sub_5DD4F0 (меню «Load»), sub_5FB5C0 (autoload/Continue) — ВСЕ пути загрузки,
     включая главное меню, идут ЧЕРЕЗ него; SCRIPT_RESTORE = под-шаг ВНУТРИ LoadGame, а не обход.
     restore-хук ScriptMonitor остаётся для десериализации контекстов (M sub_4F6560 RVA 0xF6560 /
     MT sub_4FA280 RVA 0xFA280 / MB sub_4FF700 RVA 0xFF700).
- **G.7 — Верификация**: Fullrest Repack + TR, долгая сессия, память стабильна/растёт медленно;
  геймплей-тест пользователем.

## 3. КАК НЕЛЬЗЯ ПЕРЕХВАТЫВАТЬ (уроки крашей и вылетов — ЧИТАТЬ ОБЯЗАТЕЛЬНО)

1. **НЕ ставить повторный MinHook-хук на цель, уже перехваченную другим модулем**
   (MH_ERROR_NOT_EXECUTABLE, MinHook принципиально отказывается). Ручная цепочка поверх чужого
   E9-хука (сохранённые 5 байт + push/ret-стаб) валила ВСЕ внутриигровые загрузки (Esc/F9) на 1.6 —
   механизм краша не найден, слой УДАЛЁН. Правильные решения: коллбэк/своя точка
   (restore-хук ScriptMonitor), либо перенос ответственности (SaveLoadMonitor забрал Load-точку
   у MemoryMonitor — так и было сделано).
2. **НЕ патчить vtable-слоты dsound.dll напрямую** (вечная рекурсия детур→слот→детур, C00000FD) —
   только COM-прокси-объекты (AudioMonitor).
3. **НЕ патчить интерпретатор VM скриптов** — даже голый прокси-детур валил игру (0xC0000409,
   история 4.4a-4.4e в комментарии ScriptMonitor.cpp). Только хук на входе тика; имя скрипта —
   инлайн-буфер this+0x10, читать SafeCopyStr'ом.
4. **НЕ звать getName клетки (vtable+32) до её 3D-загрузки** — AV при Load (клетка в промежуточном
   состоянии) → краш. Все чтения клетки — ПОСЛЕ вызова оригинала (урок v9 CellLoadMonitor).
5. **НЕ писать структуры/строки/логи в детуре, который зовётся из фонового стримера**
   (загрузка 3D клеток): прямые DEEP_SCAN_LOG молча теряются, записи в .data-массив структур
   необъяснимы (пустой буфер при живом коде). ТОЛЬКО Interlocked-счётчики на DWORD
   (уроки v7-v12 CellLoadMonitor).
6. **НЕ делать повторный MH_Initialize** — строгий синглтон; второй init ломает состояние MinHook
   (краш в ntdll при Direct3DCreate8, отчёт 14:10:39). Все MH_CreateHook — только после
   InitCoreScanner (g_minHookInitialized); ловушки ExitProcess/exit ставить в конце InitCoreScanner.
7. **НЕ снимать _ReturnAddress() ПОСЛЕ вызова оригинала** — вернётся адрес внутри собственного
   детура. Снимать ПЕРВЫМ действием детура; сайты сравнивать в RVA (ret - base), не в VA;
   гард retRva <= 0x3E5000.
8. **НЕ доверять полям клетки +36/+40 у ИНТЕРЬЕРОВ** (там мусор — биты флоатов); для interior
   cx=cy=0.
9. **НЕ записывать .cpp/.h в UTF-8** — строки мониторов попадают в DLL в UTF-8, лог становится
   смешанной кодировкой (мусор «Р˜РЅРёС†РёР°Р»). Исходники — СТРОГО cp1251+CRLF; после записи
   проверять байтами (найти «Инициализация» в cp1251 и убедиться, что UTF-8-«И» нет).
10. **НЕ звать OutputDebugStringA в горячем пути** — убивает процесс (RaiseException 0x40010006).
11. **НЕ закрывать игру через WM_CLOSE** — не работает; только SC_CLOSE (0x0112/0xF060) — штатный
    выход с Shutdown-итогами.
12. **НЕ ключевать реестры по указателям объектов** — движок переиспользует адреса клеток
    (29 загрузок в 8 слотов); ключ = имя+координаты+тип, поле lastPtr + счётчик переиспользований.
13. **НЕ гонять игру с MorrowindEngineDiagnostic=0, если нужен краш-дамп** — SetUnhandledExceptionFilter
    вызывается только при =1 (morr_text_dll.cpp:228); при =0 вылет уходит в WER без нашего дампа.
14. **Мини-дампы через MCP-IDA открываются лишь частично** (только образ text.dll; адреса ntdll/
    Morrowind.exe невалидны) — для разбора краша лучше WER-событие в EventLog (смещение сбоя
    в Morrowind.exe) + статический анализ этого адреса в IDA.
15. В pwsh-скриптах для cp1251-файлов — только ASCII-литералы (кириллица в -replace валит ParserError).
16. **НЕ доверять «правильному адресу» без проверки КОЛЛЕРОВ** — хук может стоять на верной
    функции, но НЕ на том пути, которым ходит игра (CellLoadMonitor: sub_489050 = ТОЛЬКО
    интерьеры, внешние телепорты шли через близнеца sub_4897E0; ModelMonitor: sub_4F1BB0 =
    «кэш имён», реальная выгрузка геометрии — sub_4EBA00). Методология аудита
    (HealthMonitorCheck.md §3): декомпиляция → коллеры (calls_to_ea) → функции-близнецы →
    рантайм «счётчик реально тикает?».

## 4. ИНСТРУМЕНТЫ (чем пользоваться)

- **IDA Pro через MCP-сервер «ida»**: open_database(path) → execute_python(code). API ida-domain:
  `db.pseudocode.get_text(ea)` (в некоторых бэкендах возвращает СПИСОК — склеивать "".join),
  `db.xrefs.calls_to_ea(ea)` / `db.xrefs.get_callers(ea)` / `db.xrefs.to_item(ea)` (адрес в .from_ea),
  `db.instructions.get_between(start,end)` + `db.instructions.get_disassembly(insn)` (у insn_t поле
  .ea, НЕ .address), `db.strings.get_at(ea)` (текст в str(s)), `db.bytes.get_bytes_at(ea, n)`,
  `db.bytes.find_binary_sequence(start, end, pattern_bytes)`, `db.functions.get_at(ea)`,
  `db.minimum_ea/db.maximum_ea`. В инстансах 1.2/1.3 глобального `db` НЕТ —
  `from ida_domain.database import Database; d = Database()`. После работы с дампом — close_database
  (иначе .i64/.id0 висит и мешает удалению папок). БД: 1.2.0722, 1.3.1029, 1.6.1820 (d71d0bdadd28).
- **Сборка**: cmake НЕ в PATH — полный путь
  `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`;
  `cmake --build D:\Games\MFR\game\text_dll-master-neural-revision\_build --config Release --parallel`;
  при изменении CMakeLists.txt — регенерировать конфиг (`cmake -S <repo> -B <repo>\_build -G "Visual Studio 17 2022" -A Win32`).
  Exit code 1 у pwsh при успешной сборке — штатный MSBuild/LTCG-шум. Результат _build\Release\text.dll.
- **Логи стендов**: text_DLL\text_DLL_logs\log_*.txt — cp1251; конвертировать в
  D:\Games\MFR\game\_tmp_logs_utf8\ ([Text.Encoding]::GetEncoding(1251) → UTF-8) и читать read-инструментом.
  Лог-файлы мониторов ДОПИСЫВАЮТСЯ между сессиями одного процесса.
- **Стенды (5)**: D:\Games\Morrowind_versions\1morrowind_clean (M 1.2.0722),
  2Morrowind+Tribunal (MT 1.3.1029, Text.dll с большой T, Angel.ini в CP1251),
  3Morrowind+BloodMoon (MB 1.6.1820), 4Morrowind+Tribunal+Bloodmoon (MTB 1.6.1820, text.dll
  с маленькой t) + D:\Games\MFR\game (MFR: exe пропатчен MCP, стоит MGE — имена текстур с
  префиксом «Data Files\», d3d8-обёртка). Везде [DeepScanner] EnableAll=1 (индивидуальные ключи
  читаются ДО EnableAll и им перезаписываются).
- **Sysinternals** (D:\Programs\Sysinternals): DebugView, ProcessMonitor, HxD, x64dbg (для 32-битной
  игры — \x64dbg\x32\x32dbg.exe; синтетический ввод keybd/mouse_event до полноэкранной DirectX-игры
  1.6 НЕ доходит — авто-вход в мир невозможен).
- **WER/EventLog** (Application): события 1000/1001 с кодом краша и смещением сбоя в Morrowind.exe —
  рабочий способ получить адрес падения без дампа.
- **CrashDumpSystem**: активен (InitCrashDumpSystem из morr_text_dll.cpp:228 при
  MorrowindEngineDiagnostic=1) — дампы в text_DLL\CrashDumps\, текстовый отчёт log_session_crash_*.txt;
  ловушка тихого выхода пишет log_SilentExit.txt.
- **Развёртка**: копировать _build\Release\text.dll на 5 стендов с бэкапами
  backup_text_dll_<дата>_<метка>\ у каждого; проверять размеры после копирования.

## 5. РЕФЕРЕНСЫ (что читать)

- **HealthEngine3.md** (корень репо) — ГЛАВНЫЙ план: §5 спецификации мониторов, §7 план G.1-G.7,
  §8 риски, §9 журнал. Обновлять при приёмках.
- **HealthMonitorCheck.md** (корень репо) — аудит слепых зон 12 мониторов (ВЫПОЛНЕН, все закрыты);
  «дожимки» в §7.
- **docs\health-engine3\G1-inventory.md** — карта save/load, ThreadLoadCells (M sub_48A400 /
  MT sub_48B4F0 / MB sub_48FC90), очереди клеток sub_4901F0, загрузчика контента sub_486330.
- **docs\supported-versions.md**, **versions.txt** — версии и CRC.
- **_reference\mwse** — полные исходники MWSE (структуры TES3Script/TES3ScriptCompiler/
  TES3IteratedList/VirtualMachine — сверяться со смещениями).
- **Память проекта** (инструмент memory) — записи про кодировки, стенды, коммиты, уроки.
- **Комментарии в .cpp модулей** — история крахов 4.4a-4.4e (ScriptMonitor), уроки v7-v14
  (CellLoadMonitor), перенос Load-части (MemoryMonitor → SaveLoadMonitor).

## 6. ПРАВИЛА РАБОТЫ

- Работать только по явной команде пользователя; после каждой приёмки обновлять HealthEngine3.md
  (§спецификация → «✅ ПРИНЯТ», §7 план, §8 риски, §9 журнал) и память проекта.
- Исходники .cpp/.h — cp1251+CRLF; CMakeLists.txt, .md, .rc — UTF-8 без BOM; angel.ini — UTF-8
  без BOM (BOM ломает GetPrivateProfileInt) — на стенде 2 Angel.ini в CP1251, не трогать.
- Патчи exe — только через VerifyEngineBytes (сигнатуры), горячие хуки — только счётчики.
- Текущая версия DLL для людей = 3.02 (не менять без явного слова пользователя).
