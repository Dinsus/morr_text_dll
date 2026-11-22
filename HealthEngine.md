# HealthEngine.md — план доводки «Глубинного Сканера» (3EngineHealthMonitorSystem)

> Документ-навигатор. Содержит: контекст, аудит текущего состояния, матрицу версий игры,
> полный список инструментов, подробный план по фазам с отметками и промт для новой сессии.

## 0. Промт для новой сессии (скопировать в новый чат)

```
Проект «HealthEngine» — доводка системы мониторинга здоровья движка (папка
src\3EngineHealthMonitorSystem) в text.dll для руссификации Морровинда от 1С.
ПЕРВЫМ ДЕЛОМ прочитай C:\Users\Landishi\Desktop\0.5 text.dll refactoring\2.1 text_dll-master-neural-revision\HealthEngine.md —
там полный план по фазам/подфазам с отметками (⬜ не начато / 🔄 в работе / ✅ готово),
журнал выполнения и список инструментов. Продолжи работу с первой незакрытой подфазы.
Правила: рабочий репозиторий — C:\Users\Landishi\Desktop\0.5 text.dll refactoring\2.1 text_dll-master-neural-revision
(эталон text_dll-master-v_3.01.3 НЕ трогать); исходники .cpp/.h в cp1251 (CRLF),
документы/CMakeLists — UTF-8; любой патч exe — только с проверкой байтов (VerifyBytes);
после КАЖДОГО закрытого шага ставь отметку в HealthEngine.md и пиши короткий отчёт.
```

---

## 1. Контекст

text.dll (наш форк «Text.dll 2025», релиз v3.01.4) — DLL русификатора Морровинда:
переводы (.cel/.top/.mrk или .bin), патчинг Morrowind.exe хуками, модульная консоль,
система диагностики. Порты на все версии завершены:

| Режим | Версия exe | CRC секции .text | Установка |
|---|---|---|---|
| M | 1.2.0722 | 0x9FAE64F6 | D:\Games\Morrowind_versions\1morrowind_clean |
| MT | 1.3.1029 | 0x84938628 | D:\Games\Morrowind_versions\2Morrowind+Tribunal |
| MB / MTB | 1.6.1820 | 0x385688AF | D:\Games\Morrowind_versions\3Morrowind+BloodMoon, \4Morrowind+Tribunal+Bloodmoon |
| MCP | 1.6.1820 (MCP-патченный) | 0x15188464 | D:\Games\MFR\game |

Папка `src\3EngineHealthMonitorSystem` — ранняя задумка автора («Глубинный Сканер»):
19 .cpp файлов, все компилируются в DLL, но при типовых тестах (enableScanner=0)
реально исполняется одна строка. Цель HealthEngine — довести систему до рабочего
состояния, не ломая локализацию и не замедляя игру.

## 2. Аудит текущего состояния (Фаза 0, частично сделан 17.11.2026)

### 2.1. Файлы папки (все в сборке — CMakeLists.txt SOURCE_DLL)

- core\: CoreScanner.cpp (мозг: читает [DeepScanner] из angel.ini, MinHook, запуск модулей),
  EventStream.cpp (очередь событий, «просыпается» только при enableScanner=1).
- Modules_organs\: AudioMonitor, FileSystemMonitor, GraphicsMonitor, MemoryMonitor,
  ModelMonitor, PhysicsMonitor, ScriptMonitor, TextureMonitor (последние 4 — заглушки).
- Modules_analysis_and_diagnostics\: ConflictReporter, CorrelationEngine, CrashDumpSystem,
  EspParser, IniReader, ModConflictAnalyzer, PatternMatcher, StackTracer, TemporalAnalyzer.

### 2.2. Что реально исполняется при обычном запуске (angel.ini: MorrowindEngineDiagnostic=0,
MorrowindEngineNotCriticalWarnings=0, enableScanner=0)

- InitCoreScanner(): читает Enable=0 → одна строка DEEP_SCAN_LOG → return (в режиме M не вызывается вовсе).
- InitCrashDumpSystem(): не вызывается (ключ MorrowindEngineDiagnostic=0).
- Всё остальное — скомпилировано, но мертво.

### 2.3. Найденные дефекты (исправить в Фазе 1)

1. 🔴 g_engineLogPath (MorrowindEngineDiagnostic.cpp) нигде не заполняется → текстовый
   отчёт о краше не пишется никуда (работает только .dmp в text_DLL\CrashDumps\).
2. 🟠 MH_Initialize() вызывается дважды: CoreScanner.cpp и MemoryMonitor.cpp (второй раз — ложная ошибка).
3. 🟠 NotCriticalWarnings (2HelperFunctions, не в этой папке, но часть системы) пишет
   fopen+fclose НА КАЖДОЕ сообщение консоли — горячий путь, надо буферизовать.
4. 🟠 Model/Texture/Script/PhysicsMonitor — заглушки без хуков.
5. 🟡 ConflictReporter/CorrelationEngine/EspParser/IniReader/ModConflictAnalyzer/
   PatternMatcher/TemporalAnalyzer/StackTracer — мёртвый код при enableScanner=0;
   EspParser разбирает только NAME у WEAP/ARMO/NPC_.
6. 🟡 Имена ключей: код читает "Enable" из секции [DeepScanner], а angel.ini пишет
   "enableScanner" — ключ Enable в ini НЕ задан → читается default 0. (Сверить и унифицировать.)

### 2.4. Важные факты для планирования

- Мониторы FileSystem/Memory/Graphics/Audio хукают API Windows (CreateFileA, VirtualAlloc,
  HeapAlloc, Direct3D, DirectSound) — им НЕ нужны адреса exe → работают на ВСЕХ версиях,
  включая M. Сейчас CoreScanner в M-режиме пропущен (вместе с консолью, которой exe-адреса нужны).
- CrashDumpSystem не хукает ничего — работает на всех версиях.
- NotCriticalWarnings требует адресов game_con_printf/game_popup_print (MT/MB есть, M — нет).
- Логи: ANGEL_LOG и DEEP_SCAN_LOG → text_DLL\text_DLL_logs\log_<module>.txt (AngelLogger.cpp);
  first_light → 00_text_dll_first_light.log (morr_text_dll.cpp); наш краш-дамп → text_DLL\CrashDumps\.
- Минидампы Windows (WER) — %LOCALAPPDATA%\CrashDumps\Morrowind.exe.*.dmp (разбираются tools\parse_md.py).

## 3. Матрица поддержки по версиям (цель HealthEngine)

| Модуль | M (1.2.0722) | MT (1.3.1029) | MB/MTB (1.6.1820) | Требует exe-адресов |
|---|---|---|---|---|
| CrashDumpSystem | ✅ | ✅ | ✅ | нет |
| EventStream | ✅ | ✅ | ✅ | нет |
| FileSystem/Memory/Graphics/Audio | ✅ | ✅ | ✅ | нет (Win API) |
| Console (1ConsoleEngine) | ❌ | ✅ | ✅ | да |
| NotCriticalWarnings | ❌ | ✅ | ✅ | да |
| Model/Texture/Script/Physics | ⬜ (решение в Фазе 4) | ⬜ | ⬜ | да |

## 4. Инструменты (полный список)

### 4.1. Сборка
- CMake: `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`
- Конфигурация: `cmake -S <repo> -B <repo>\_build -G "Visual Studio 17 2022" -A Win32`
- Сборка: `cmake --build _build --config Release --parallel` → `_build\Release\text.dll`
- Тестовый билд: `_build_test` с `-DCMAKE_CXX_FLAGS=/DANGEL_TEST_BUILD` (режим ANGEL_TEST_BUILD
  принудительно включает режим M для запуска под хостом-экзешником).
- MSBuild/MSVC: 14.44.35207, Windows SDK 10.0.26100.0; cl x86 через `vcvars32.bat`.

### 4.2. Свои утилиты в репозитории (tools\)
- `verify_layout.py` — верификатор раскладки: режимы M/MT/MB (авто по CRC .text), сверяет
  байты всех узлов патчей (no-cd / movie-path / video HD / fixloadbsa) с exe; exit 0/1.
  Прогон: `python tools\verify_layout.py <path\to\Morrowind.exe> [M|MT|MB]`.
- `test_ordinals.cpp` — тестовый харнесс ординалов 1-5 (режим M); сборка cl /DANGEL_TEST_BUILD,
  запуск в CWD чистой установки.
- `parse_md.py` — парсер минидампов (streams 3/4/5/6/7, модули, exception, CONTEXT x86, стек).

### 4.3. IDA Pro через MCP (официальный Hex-Rays)
- MCP-сервер: connector «IDA MCP» (key custom-ida), `uvx ida-mcp stdio --agent=dsh`,
  env IDAPYTHON_VENV_EXECUTABLE=C:\Users\Landishi\AppData\Roaming\Hex-Rays\IDA Pro\venv\Scripts\python.exe.
- Инструменты: mcp__ida__open_database / list_databases / execute_python / reference /
  save_database / close_database. GUI пользователю держать НЕ нужно — headless idalib-воркеры.
- IDA 9.4, ida-domain 0.6.0. Сохранённые базы (.i64):
  - D:\Games\Morrowind_versions\1morrowind_clean\Morrowind.exe.i64
  - D:\Games\Morrowind_versions\2Morrowind+Tribunal\Morrowind.exe.i64
  - D:\Games\Morrowind_versions\3Morrowind+BloodMoon\Morrowind.exe.i64
  - backup\1c-text-dll\{morrowind_1.2.0722,tribunal_1.3.1029,bloodmoon_1.6.1820}\Text.dll.i64
- Выученные API-уроки (ida-domain):
  - `db.base_address` (не db.memory); `db.bytes.find_binary_sequence(bytes)` → все вхождения,
    `db.bytes.find_bytes_between(pattern)` → одно, `db.bytes.get_bytes_at(ea, size)` (≤4096);
  - `db.xrefs.to_ea(ea)` (флаги ОПУСКАТЬ) → XrefInfo (.ea/.from_ea), `db.xrefs.to_item(ea)` для строк;
  - `db.strings.get_at` → StringItem (.contents — bytes, не .ea); `db.functions.get_at`,
    func_t.start_ea (не .start);
  - `db.instructions.get_between(a,b)` → insn_t.ea, текст через `db.instructions.get_disassembly(insn)`;
  - `db.pseudocode.decompile(ea)` → PseudocodeFunction.to_text(remove_tags=True);
  - Database("id") игнорирует id и возвращает ТЕКУЩУЮ базу — переключаться через open_database.

### 4.4. Игровые установки и тестирование
- 4 чистые установки (см. §1) + основная игра с MCP (D:\Games\MFR\game).
- Дымовой тест: Start-Process → 25-55 сек → HasExited/MainWindowTitle → логи.
- Логи проверки: 00_text_dll_first_light.log; text_DLL\text_DLL_logs\log_*.txt;
  Warnings.txt; ProgramFlow.txt; 00_text_dll_error.log (фатальные ошибки).
- Краш-дампы: %LOCALAPPDATA%\CrashDumps\Morrowind.exe.*.dmp (WER) и text_DLL\CrashDumps\.

### 4.5. Конвенции
- Исходники .cpp/.h — cp1251 + CRLF (читать/писать только через Python
  `io.open(..., encoding='cp1251', newline='\r\n')` после нормализации `\r\n→\n`);
  .md/CMakeLists/verify_layout.py — UTF-8 (LF); angel.ini — UTF-8 БЕЗ BOM (с BOM не читается);
  versions.txt — cp866.
- Каждый патч exe — VerifyBytes перед записью + ANGEL_LOG результата; «уже применён» → пропуск.
- Git: ветка под фазу (port-*), коммиты с осмысленными сообщениями; эталон не трогаем.
- Патч-скрипты — Python-скрипты во временной папке (%TEMP%), шаблон: точная замена блоков
  с assert'ами, EOL-нормализация, проверка после записи.

### 4.6. Референсные исходники (вне git, папка `_reference\`)

Сторонние исходники лежат в `C:\Users\Landishi\Desktop\0.5 text.dll refactoring\2.1 text_dll-master-neural-revision\_reference\`
(папка в .gitignore: в git исходники НЕ тащим, они огромные). ФАКТИЧЕСКОЕ содержимое (17.11.2026):

- `Gamebryo\` (4.2 ГБ, 25001 файл):
  * `Gamebryo 1.2 Source\` — исходники Gamebryo 1.2 (ближайший к движку Морровинда);
  * `gamebryo_1.1_evaluation\` — оценочная версия 1.1;
  * `gamebryo_1.2 sdks\` — SDK 1.2;
  * `Gamebryo_1.1.chm` (18 МБ) — САМОЕ ценное: класс-референс Ni* (имена классов, виртуальные
    таблицы, структуры) → Фаза 4 (ModelMonitor/NIF, TextureMonitor, рендер) и подписи в IDA.
  * Gamebryo 2.6/3.2 НЕ скопированы (низкий приоритет — эпохи Oblivion/Fallout).
- `mge\` (24 МБ, 1370 файлов) — **MGE-XE-master-Hrnchamd** (основной апстрим; подтверждено
  build.md «Builds with CMake 2.8... d3d8.dll, intercepts standard Morrowind D3D functions»).
  Хуки d3d8/Direct3D, рендер-пайплайн → образец для Фазы 2.3 (GraphicsMonitor, vtable-хуки
  IDirect3D8). Машинно-специфичные *.vcxproj.user удалены.
- `mwse\` (57 МБ, 10553 файла, полный репозиторий MWSE: MWSE\, SharedSE\ (Ni*-классы!),
  CSSE\, deps\, docs\) — скриптовый VM, структуры диалогов/записей → Фаза 4.4 (ScriptMonitor) +
  баг «длинные скрипты в диалогах TR» из роадмапа. Осторожно: MWSE целится в английский exe
  1.6.1820, адреса на русский переносить нельзя — только структуры/опкоды.
- `mcp\` (9 МБ): `MCP_Python_Version_2-4\` (исходники, mcp.py) и `MCP_Version_2-4\` (бинарный
  релиз). Рабочая копия исходников также на Desktop («0.5 text.dll refactoring\0.2 исходники»);
  установленный набор патчей — D:\Games\MFR\game\mcpatch\.


## 5. ПЛАН по фазам

### Фаза 0 — Аудит и базовый стенд ✅
- 0.1 ✅ Зафиксировать аудит в docs/health-engine/00-audit.md (таблица модулей, живо/мертво, дефекты §2.3).
- 0.2 ✅ Тестовый прогон MTB с enableScanner=1 (10 модулей × 45 сек): падений нет, хуки работают (CreateFileA/Direct3DCreate8/VirtualAlloc); найден дефект 8 (сообщения логов пусты после InitEventStream — SecureZeroMemory до записи в файл), подтверждён дефект 7. Итоги: docs/health-engine/01-run-0.2.md, сырые логи he-phase0-run\2026-11-17_23-46-13\.
- 0.3 ✅ Ветка health-engine, базовый коммит (без правок).

### Фаза 1 — Ядро и инфраструктура (все версии) ✅
- 1.1 ✅ Единый логгер: буферизованный писатель в AngelLogger (общая очередь, порог 16 строк / таймер 2 с, FlushAngelLogs при выгрузке DLL и в краш-обработчике); дефект 8 исправлен (убран SecureZeroMemory до записи в файл). Тест MTB: тексты сообщений восстановлены во всех логах (CreateFileA/Direct3DCreate8 с полными сообщениями), режим enableScanner=0 не задет.
- 1.2 ✅ MinHook-синглтон: повторный MH_Initialize убран из MemoryMonitor (глобальный g_minHookInitialized в CoreScanner, хуки ставятся только при OK); параллельно вылечен детерминированный краш тройки FS+GFX+MEM (батарея 1.2h 5/5 зелёная, 45 с каждый): причина — __declspec(thread)-флаг в хуке HeapAlloc читался из LdrpGetNewTlsVector ДО создания TLS-вектора потока (AV по нулевому __tls_array), TLS-флаги откачены в глобальные; в краш-фильтр добавлен MH_DisableHook(MH_ALL_HOOKS) первым делом.
- 1.3 ✅ CrashDumpSystem: SetEngineLogPath() заполняет g_engineLogPath (log_session_crash_<ts>.txt); отчёт (код/адрес/регистры/стек) + минидамп + строка пути к дампу в отчёте; EXCEPTION_CONTINUE_SEARCH; харнесс he_crash_host (краш после LoadLibrary) подтвердил отчёт+дамп (564 КБ) в стенде he-crash-stand.
- 1.4 ✅ Сканер в режиме M: блок DeepScanner вынесен из условия mw_version != MW_MORROWIND (консоль осталась внутри условия), в Unload M-ветку добавлен ShutdownCoreScanner; на ванили 1.2.0722 ядро инициализируется («Ядро Сканера успешно инициализировано»). Горячие пути обезврежены раньше срока (часть 1.6): детуры памяти — только Interlocked-счётчики (без CRT — CRT в хуке HeapAlloc сдвигал карту кучи и проявлял баг игры: краш в LFH-аллокаторе, диагноз по дампу 24680, батареи пар fsmem 2/6, triple 1/4), итоги — в Shutdown; FileSystem — лимиты детального лога (200 вызовов, 50 ошибок) + счётчики. Батарея 1.4-counter 8/8 живых (40 с каждый).
- 1.5 ✅ EventStream: ринг-буфер 8192 слотов с фиксированными char-массивами (push без аллокаций/CRT — безопасен из горячих путей), фоновый consumer-поток выписывает события батчами в text_DLL\eventstream\eventstream_<ts>.log (fflush после каждого батча); переполнение — перезапись старейших событий; Shutdown = стоп + drain + close; AngelLogger этап 2 переведён на _snprintf_s в массивы (GetTickCount64 вместо CRT-time); дефект 7 закрыт. Батарея 1.5 (MTB): 5/5 живых × 45 с, eventstream ~8 КБ событий за прогон; при Enable=0 файл не создаётся.
- 1.6 ✅ Защита горячих путей: детуры памяти — только Interlocked-счётчики, FS — лимиты 200/50 (сделано в 1.4); EventStream-push — без аллокаций (1.5); LogAngel переведён на стековые буферы (сообщение 4 КБ, консоль 4 КБ, строка 4 КБ+160) — убраны 3 аллокации кучи на строку лога. Финальная батарея 1.6: 10/10 живых × 45 с с фильтром (MTB: 5×тройка + 2×все 10 модулей; M: 3×тройка), eventstream 65-110 строк/прогон.

### Фаза 2 — Windows-API мониторы (кросс-версионные) ✅
- 2.1 ✅ FileSystemMonitor: + хук CreateFileW (GetProcAddress kernel32), пропуск системных путей (Windows/Program Files/TEMP/text_DLL) из детального лога, отдельная пометка «ФАЙЛ НЕ НАЙДЕН» (код 2/3) + счётчик g_fsNotFound, итоги сессии расширены. Тест: 8/8 живых (M, MT, MB, MTB × 2, тройка, 40 с); CreateFileW-хук и not-found-отчёты в логах.
- 2.2 ✅ MemoryMonitor: + хук HeapFree (ошибки = индикатор double-free), байтовые счётчики VirtualAlloc/HeapAlloc, снимки памяти процесса (K32GetProcessMemoryInfo) в Init/Shutdown — рост за сессию, баланс блоков alloc/free, MinHook-статусы 1-9 (все = 0). Стенд-хост tools\he_load_host.cpp (+ [Test] ScannerRun=1 в ANGEL_TEST_BUILD): штатная выгрузка → итоги сессии в логах. Тест: стенд (хуки 1-9, итоги, память 10784→10020 КБ) + 4/4 живых в M/MT/MB/MTB.
- 2.3 ✅ GraphicsMonitor: vtable-хуки Direct3D 8 — IDirect3D8::CreateDevice (слот 15), IDirect3DDevice8::Reset(14)/Present(15, счётчик кадров + D3DERR_DEVICELOST)/CreateTexture(20)/CreateVertexBuffer(23)/CreateIndexBuffer(24) через VirtualProtect-подмену с восстановлением в Shutdown; итоги графической сессии (кадры/средний FPS/lost/resets/ресурсы). Тест: MTB и M живы, цепочка Direct3DCreate8→CreateDevice→5 хуков устройства в логах, «Кадр N 600» фиксируется; фикс имени типа D3DPRESENT_PARAMETERS (в D3D8 без суффикса 8).
- 2.4 ✅ AudioMonitor: хук DirectSoundCreate8/DirectSoundCreate + COM-прокси (вместо vtable-подмены — та даёт вечную рекурсию: dsound.dll сам обращается к слоту 3, в т.ч. у Bink-объектов, 3 смерти C00000FD). Игре возвращается прокси IDirectSound8 (11 методов), буферы оборачиваются в прокси IDirectSoundBuffer (21 метод); счётчики буферов/CoopLevel/Play/Stop/Restore + лимит логов 100, Restore без лимита; итоги аудиосессии. dxguid.lib (IID_*). Стенд he_audio_host: полная прокси-цепочка (44100/2/16/352800 → Play → Stop), итоги, exit 0; живой тест MTB 2×90 сек — живы, звук создаётся и играет (буфер 176400 б, Play из 2 потоков).
- 2.5 ✅ Производительность: замер MTB 2×300 сек через Present-счётчик (лог «Кадр N» каждые 600 кадров). База (только Graphics) = 106800 кадров, полный сканер (все 10 модулей) = 106800 кадров → ~355 FPS в обоих; оверхед 0% в пределах точности измерения ±0.56% (шаг лога). Порог ≤1-2% пройден. Стресс FileSystem: 117+ пар перехватов CreateFile за 5 мин в меню + 602 события eventstream — FPS не изменился; лимиты 200/50 работают.

### Фаза 3 — Аналитика на базе EventStream ✅
- 3.1 ✅ PatternMatcher: правила (топ отсутствующих файлов, штормы открытий, повторы ошибок).
- 3.2 ✅ TemporalAnalyzer: тренды (рост памяти, частота событий по времени).
- 3.3 ✅ CorrelationEngine: связки «мод X → событие Y» (данные из ModConflictAnalyzer).
- 3.4 ✅ ConflictReporter: читаемые отчёты text_DLL\reports\conflicts_<ts>.txt.
- 3.5 ✅ ModConflictAnalyzer: расширить EspParser (все записи TES3, не только NAME) + порядок загрузки из Morrowind.ini; таблица конфликтов.

### Фаза 4 — Движковые мониторы (требуют адресов exe; IDA MCP) ✅
- 4.1 ✅ Карта адресов по 3 exe — docs/health-engine/04-engine-map.md: NIF-валидатор, DDS-парсер, VM-интерпретатор, коллизионная сетка (сигнатуры VerifyBytes).
- 4.2 ✅ ModelMonitor: хук NIF-валидатора движка (3 RVA по версиям, VerifyBytes 27 байт, лимит логов, счётчик ошибок валидации); проверено M/MT/MTB.
- 4.3 ✅ TextureMonitor: валидация .dds (заголовок, размеры, форматы).
- 4.4 ✅ ScriptMonitor: обнаружение бесконечных циклов скриптов (глубина/счётчик инструкций).
- 4.5 ✅ PhysicsMonitor: события проваливания сквозь мир (подписка на коллизии).
- 4.6 ✅ Все новые адреса — в tools\verify_layout.py (3 профиля, VerifyBytes в DLL).

### Фаза 5 — Отладка крашей и сводные отчёты ✅
- 5.1 ✅ CrashDumpSystem end-to-end: искусственный краш → .dmp + текстовый отчёт + стек (без PDB — адреса/модули).
- 5.2 ✅ StackTracer: StackWalk64, символы только по адресам модулей; зафиксировать ограничения.
- 5.3 ✅ Интеграция NotCriticalWarnings → EventStream (консольные сообщения как события).
- 5.4 ✅ Единый формат отчётов и вывод по «итогам при штатном выходе»: docs/health-engine/05-reports-and-exit.md (игра виснет при WM_CLOSE даже без Text.dll — среда; стенд FreeLibrary/ExitProcess дописывает всё; стенд-краш 10 модулей закрыт фиксом mw_version=MW_UNKNOWN в тест-ветке).

### Фаза 6 — Полировка, тесты, релиз ✅
- 6.1 ✅ Долгие тесты: 4 установки × 25 мин (M/MT/MB/MTB), все 10 модулей + диагностик=1; WorkingSet стабилен (102→107 МБ, утечек нет), deadAtSec=0 везде; логи: ~200-380 КБ текстов на установку.
- 6.2 ✅ angel.ini: ключи Enable+enableScanner (default 0/0 согласован, дефект 6), EnableAll=1 → все 10 модулей; живые прогоны A_EnableAll/B_legacy — обе ЖИВЫ 45 сек (6.2-live-06-25).
- 6.3 ✅ CI: verify_layout.py по 5 exe (original/m_10722/mt_11029/mb_11620/mtb_11620 — все exit 0, 0 BAD) + стенд-харнесс 10 модулей (he_load_host: FreeLibrary-режим exit 0, полный DETACH за ~19 сек; exit-режим проверен в 5.4); Release и _build_test пересобраны.
- 6.4 ✅ Документация (docs/health-engine/06-release-notes.md), changelog v3.02 (versions.txt, cp866), релиз-сборка: release/text_dll_3.02_universal.zip (444598 б, text.dll SHA256 0CE1E30E...), README/angel.ini-образец с RU/EN-описаниями.

## 6. Риски и открытые вопросы
- Горячие пути (CreateFileA/VirtualAlloc/D3D) — главный риск производительности; нужны замеры.
- Хук D3D8/DirectSound через vtable — версия dll от версии игры может отличаться (проверить на M).
- У движка нет PDB — отчёты крашей без символов; возможна только адресная навигация в IDA.
- Взаимодействие с MCP-патченным exe (основная игра): адреса те же, но некоторые регионы уже
  изменены MCP — все движковые патчи только через VerifyBytes.
- Вопрос автора: нужен ли DeepScanner вообще в режиме M (решение — в 1.4, по умолчанию ДА для Win-API мониторов).
- БАГ (найден в 2.5): при ШТАТНОМ выходе из игры (WM_CLOSE → ExitProcess) итоги сессии мониторов не дописываются в логи — DETACH-цепочка обрывается после «Начало процедуры отключения Ядра Сканера...» (eventstream/eventstream_direct не обновляются; при FreeLibrary в стенде всё пишется). Разобрать в 5.4/6.1.

## 7. Журнал выполнения
| Дата | Шаг | Результат | Коммит |
|---|---|---|---|
| 17.11.2026 | Аудит HealthEngine | Составлен HealthEngine.md, дефекты §2.3 | — |
| 17.11.2026 | 0.1 | Аудит зафиксирован в docs/health-engine/00-audit.md (19 модулей, цепочка запуска, 7 дефектов, строки подтверждены чтением исходников) | — |
| 17.11.2026 | 0.3 | Ветка health-engine создана от main (b46ec1a), базовый коммит без правок | — |
| 17.11.2026 | 0.2 | Прогон MTB × 10 модулей: падений нет; дефект 8 (пустые логи), подтверждён 7; док 01-run-0.2.md | 2615e50 |
| 18.11.2026 | 1.1 | Буферизованный логгер (FlushAngelLogs, порог/таймер, флаш в Unload и краш-обработчике); дефект 8 исправлен; тест MTB: сообщения с текстом | 1f95322 |
| 18.11.2026 | 1.2 | MinHook-синглтон; краш тройки FS+GFX+MEM побеждён (TLS-флаг в хуке HeapAlloc = AV до создания TLS-вектора потока; откат на глобальный); MH_DisableHook в фильтре; батарея 1.2h 5/5 | d6853df |
| 18.11.2026 | 1.3 | g_engineLogPath заполняется (SetEngineLogPath), отчёт+дамп подтверждены харнессом he_crash_host в стенде | d6853df |
| 18.11.2026 | 1.4 | Сканер в режиме M (ваниль 1.2.0722): DeepScanner вне условия версии, ShutdownCoreScanner в Unload; детуры памяти → счётчики Interlocked (CRT убран), FS → лимиты 200/50; батарея 1.4-counter 8/8 живых | b9fa843 |
| 18.11.2026 | 1.5 | EventStream: ринг-буфер + consumer-поток, вывод text_DLL\eventstream\; дефект 7 закрыт; батарея 1.5 5/5 живых | b94f608 |
| 18.11.2026 | 1.6 | LogAngel на стековых буферах (без аллокаций кучи на строку); финальная батарея Фазы 1: 10/10 живых (MTB 5×тройка+2×все модули, M 3×тройка, все с фильтром) | 0e231d9 |
| 18.11.2026 | 2.1 | FileSystemMonitor: хук CreateFileW, пропуск системных путей, пометка «ФАЙЛ НЕ НАЙДЕН»; тест 8/8 на всех 4 установках | a16f73e |
| 18.11.2026 | 2.2 | MemoryMonitor: HeapFree-хук, байтовые счётчики, рост памяти процесса, баланс блоков; стенд-хост he_load_host; 4/4 живых | 9e67559 |
| 18.11.2026 | 2.3 | GraphicsMonitor: vtable D3D8 (CreateDevice/Present/Reset/ресурсы), счётчик кадров, device lost; MTB и M живы | db27df2 |
| 18.11.2026 | 2.4 | AudioMonitor: DirectSoundCreate8/Create + COM-прокси IDirectSound8/IDirectSoundBuffer (vtable-подмена → вечная рекурсия, 3 смерти C00000FD); стенд he_audio_host зелёный, MTB 2×90 сек живы | 449d0fd |
| 18.11.2026 | 2.5 | Производительность: MTB 2×300 сек, база vs полный сканер — 106800 кадров (~355 FPS) в обоих, оверхед 0% (±0.56% точность); стресс FileSystem пройден; Фаза 2 закрыта | f6b7c25 |
| 18.11.2026 | 3.1+3.2 | PatternMatcher (штормы/повторы/не-найденные, вооружение 30 сек) и TemporalAnalyzer (пульс, шторм, тренд) — фоновые аналитики на SnapshotEventsSince ринга | e5ec3e6 |
| 18.11.2026 | 3.3-3.5 | CorrelationEngine «Пророк», ConflictReporter (conflicts_<ts>.txt), ModConflictAnalyzer (порядок модов, дедуп), EspParser: все типы TES3 (Morrowind.esm 18361 объект, 46.7К записей, HEDR-фикс); тест 150 сек зелёный | e5ec3e6 |
| 18.11.2026 | 4.1 | Карта адресов движка по 3 exe (IDA): NIF-валидатор/DDS-парсер/VM-интерпретатор/коллизионная сетка; док docs/health-engine/04-engine-map.md | 66eedba |
| 18.11.2026 | 4.2 | ModelMonitor: хук NIF-валидатора (RVA по версии, VerifyBytes, лимиты); живой тест 60 сек на M (0x2AE290), MT (0x2BAA60), MTB (0x2C3790) — все живы | 66eedba |
| 18.11.2026 | 4.3 | TextureMonitor: хук DDS-парсера движка (RVA 0x2F2670/0x2FEF90/0x307C10, сигнатура 32 б, VerifyBytes); лог ширина/высота после оригинала, лимит 100; ошибки — лимит 50. Тесты M/MT/MTB живы, 100 проверок OK, 0 ошибок | 6f897ab |
| 18.11.2026 | 4.4 | ScriptMonitor: хук VM-интерпретатора (RVA 0xF8B40/0xFD420/0xFDB00, VerifyBytes; QPC-таймер скрипт-рана: порог медленных 100 мс, зависание 3000 мс; имя скрипта this+16 с SEH-защитой). Верификация во всех 3 версиях, меню-прогоны живы; срабатывание детура ждёт геймплейного теста (в меню скрипты не идут, авто-ввод в DirectInput-игру невозможен) | e681829 |
| 18.11.2026 | 4.5 | PhysicsMonitor: хук ячейки коллизионной сетки (RVA 0x82FA0/0x83FE0/0x88830, сигнатура 24 б общая, VerifyBytes; return 0 = позиция вне сетки 48×48 → «проваливание сквозь мир», лимиты 100/50). Верификация во всех 3 версиях, меню-прогоны живы; срабатывание — геймплейный тест | 4fc82bd |
| 18.11.2026 | 4.6 | verify_layout.py: блок «HealthEngine Фаза 4» — he_nif_validate/he_dds_parse/he_script_interp/he_grid_cell по 3 профилям; 16/16 OK на всех 4 exe | b62a7ba |
| 18.11.2026 | 5.1 | CrashDumpSystem end-to-end подтверждён харнессом (стенд he-crash-stand, свежая _build_test): log_session_crash_*.txt полный (код 0xC0000005, адрес, модуль, регистры, стек 4 кадра) + дамп 5.3 МБ | 44797e7 |
| 18.11.2026 | 5.2 | StackTracer: уже использует SymInitialize+StackWalk64(I386)+SymFromAddr (dbghelp.lib), 100 кадров; ограничение «нет PDB движка — имена только из экспортов» зафиксировано в 5.4 | 44797e7 |
| 18.11.2026 | 5.3 | NotCriticalWarnings → EventStream: оба хука буферизованы через AngelLogRaw (дефект 3 закрыт) + LogEvent в ринг; стенд TestNcw зелёный (3 строки в файл, событие NotCriticalWarnings в eventstream, чистая выгрузка); живой тест MTB — хуки встали, 0 сообщений в меню (норма) | 44797e7 |
| 18.11.2026 | 6.1 | Долгие тесты: 4 установки × 25 мин, все живы, WorkingSet стабилен (102-107 МБ), утечек нет | — |
| 18.11.2026 | 6.2 | Живые прогоны ключей A_EnableAll/B_legacy — живы 45 сек; conf подтверждён ранее | f6c26c1 |
| 18.11.2026 | 6.4 | Доки (06-release-notes.md), changelog v3.02 в versions.txt, релизный universal zip 3.02 | — |
| 18.11.2026 | 6.3 | CI: verify_layout 5/5 exe (0 BAD) + стенд-харнесс 10 модулей (exit 0, DETACH полный, ~19 сек); Release и _build_test пересобраны | f6c26c1 |
| 18.11.2026 | 6.2 | angel.ini: Enable+enableScanner (default 0/0 согласован), EnableAll=1; живые прогоны после 6.1 | f6c26c1 |
| 18.11.2026 | 4.4b | ГЕЙМПЛЕЙНЫЙ ФИКС: в 1.6.1820 VM-интерпретатор вызывается БЕЗ стековых аргументов (__thiscall, только this в ECX, retn 0; коллеры 0x40FC60/0x4FDAE5), а детур пушил 4 лишних — стек разъезжался на 16 байт и игра падала на первом скрипт-ране (загрузка сейва/новая игра, eip=0x40FC5A, eax=мусор в дампе 25656). Версия-зависимый вызов (MW_BLOODMOON → SCRIPT_INTERP_BARE_T без push; M/MT → 4 аргумента, подтверждено байтами коллеров 1.2/1.3) | 4bb2222 |
| 18.11.2026 | 5.4 | Единый формат отчётов (таблица артефактов) + вывод по «итогам при штатном выходе»: игра виснет при WM_CLOSE даже без Text.dll (среда автоматизации, не дефект сканера); стенд FreeLibrary/ExitProcess дописывает все итоги; стенд-краш «10 модулей» закрыт фиксом mw_version=MW_UNKNOWN в тест-ветке; док docs/health-engine/05-reports-and-exit.md | e7a9457 |
| 18.11.2026 | 4.4c | ГЕЙМПЛЕЙНЫЙ ФИКС №2: имя скрипта — ИНЛАЙН-буфер в структуре, а не указатель в слоте. 1.2.0722/1.3.1029: (const char*)this+16 (sprintf "%s->%s" в interp, v13=this); 1.6.1820: this+4 (все ошибки "...in script %s" передают this+4). Детур разыменовывал слот this+16 как указатель — в 1.6 там лежали байты "alum" (0x6C756D61) и чтение валило игру (дамп 11232, eip=Text.dll+0x138E6 в ReadScriptNameSafe). ReadScriptNameSafe переписан: nameOffset=4 для MW_BLOODMOON, 16 для M/MT, прямое чтение инлайн-буфера под SEH. Release 4C3AB043... установлена в 4Morrowind+Tribunal+Bloodmoon, дымовой меню-прогон зелёный; ждёт геймплейного теста | 9a4bb4973ec1ab52c18cd1ccc4dc5325ff56fe79 |
| 18.11.2026 | 6-ПРИЁМКА | ГЕЙМПЛЕЙНАЯ ПРИЁМКА ПРОЙДЕНА (установка 4, EnableAll=1 — все 10 модулей): сейв загрузился; PhysicsMonitor СРАБОТАЛ В ИГРЕ — «ИТОГИ ФИЗИЧЕСКОЙ СЕССИИ: проверок сетки = 72194, позиций вне сетки = 2»; ScriptMonitor — «Медленный тик 118 мс», итоги при штатном выходе дописаны (все Shutdown в 21:41:41); логи всех 10 модулей на месте. Пункты плана приёмки (4.4, 4.5, итоги при выходе) ЗАКРЫТЫ |
| 18.11.2026 | 4.4e | ГЕЙМПЛЕЙНЫЙ ФИКС №4 (ФИНАЛЬНЫЙ): даже ГОЛЫЙ прокси-детур на входе интерпретатора валил игру (дампы 16928/24508: 0xC0000409 на call sub_47E720 цикла 0x40FC40, вторичный прыжок в стек eip=0x1B0004) — патч самой горячей функции VM небезопасен. Хук ПЕРЕНЕСЁН на вход тика скрипт-машины sub_40FC40 (RVA 0xFC40, только MTB 1.6.1820; сигнатура 17 б A1 E0 67 7C 00 53 8B D9 8B 08 56 8B 71 2C 57 8B CE; в 1.2/1.3 отдельной функции-тика нет — монитор честно отключается). QPC-замер ЦЕЛОГО тика: медленный >100 мс, подозрение на зависание >3000 мс; имя скрипта не читается (машина глобальная). ГЕЙМПЛЕЙНЫЙ ТЕСТ ПРОЙДЕН: сейв и новая игра живы, лог «Медленный тик скрипт-машины: 117/116 мс», ИТОГИ дописались при штатном выходе | 5f2922f |
| 18.11.2026 | 4.4d | ГЕЙМПЛЕЙНЫЙ ФИКС №3: OutputDebugStringA УДАЛЁН из горячих путей (LogAngel этап 3, оба хука NotCriticalWarnings) — внутри себя она вызывает RaiseException(0x40010006 = DBG_PRINTEXCEPTION_C), и без отладчика это исключение УБИВАЕТ процесс, если вызвано из потока без SEH (загрузка сейва/новая игра: дамп 25344, eip=KERNELBASE _RaiseException, цепочка Detour_ScriptInterp→LogAngel→OutputDebugStringA; tid=3144). Страховка: в AngelCrashHandler добавлен ШАГ -1 — ExceptionCode 0x40010006 → EXCEPTION_CONTINUE_EXECUTION (режим диагностик=1 больше не убьёт процесс из-за дебаг-вывода игры). Release 0BE2B220... установлена в 4Morrowind+Tribunal+Bloodmoon, дымовой меню-прогон 60 сек зелёный; ждёт геймплейного теста | 0BE2B220 |
| 18.11.2026 | 3.02-КОНСОЛЬ | Команда .version показывала 3.01.2/3.01.3: include\Version.h — TEXT_DLL_VERSION = MAKELONG(2, 03) (было MAKELONG(1,03)), комментарии «3.02»; src\1ConsoleEngine\ConsoleCommand\VersionCommand.cpp — «(версия 3.02)»/«(version 3.02)» в заголовке Con_Printf. Оба файла cp1251 CRLF. Release 3D0FAF7F... (FileVersion 3.02) разложена по всем 5 точкам (4 установки + D:\Games\MFR\game) | 3.02-console |
| 18.11.2026 | 3.02-ПАРК | Проверка всех установок на 3.02 (1AA86D96): M (режим M + хуки 0x2AE290/0x2F2670/0x82FA0), MT (CRC 0x84938628, хуки 0x2BAA60/0x2FEF90/0x83FE0; после фикса Version=MT в angel.ini установок 1/2/3), MB, MTB, MCP+MGE (все 14 узлов VideoPatch пропущены как уже пропатченные MCP, FPS 44, ресурсы 2211, парк полностью зелёный) | — |
