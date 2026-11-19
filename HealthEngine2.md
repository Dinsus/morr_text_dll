# HealthEngine2.md — «Шалости»: паритет версий MTB → MT/M (внедрение фич text.dll в старые exe)

> Продолжение HealthEngine (фазы 0–6 закрыты, релиз 3.02). Цель этого файла — довести
> установки **M (1.2.0722)** и **M+T (1.3.1029)** до функционального паритета с **MTB (1.6.1820)**:
> находить в старых exe точки входа и внедрять туда фичи, которые в 3.02 работают только на 1.6.1820.
> ГЛАВНАЯ ЦЕЛЬ пользователя: **максимально перенести text.dll в M и MT** — в том числе mrk/top/cel
> переводы и переключение языка по LAlt (в MT уже работают, в M — нет).

## 0. Промт для новой сессии (скопировать в новый чат)

```
Продолжи проект «HealthEngine2 — паритет версий» (файл HealthEngine2.md в корне репозитория
D:\Games\MFR\game\text_dll-master-neural-revision). ПЕРВЫМ ДЕЛОМ прочитай этот файл целиком —
там полный план по фазам с отметками (⬜ не начато / 🔄 в работе / ✅ готово), журнал
выполнения, список инструментов и инвентаризация фич. Продолжи с первой незакрытой подфазы.
Правила: рабочий репозиторий — D:\Games\MFR\game\text_dll-master-neural-revision
(эталон text_dll-master-v_3.01.3 НЕ трогать); исходники .cpp/.h в cp1251 (CRLF) — править только
через pwsh Encoding 1251; .md/.ini — UTF-8 без BOM; любой патч exe — только с проверкой байтов
(VerifyBytes); после КАЖДОГО закрытого шага — отметка в HealthEngine2.md и короткий отчёт.
Версия text.dll = 3.02 — НЕ менять (пользователь зафиксировал). Morrowind не запускается
второй копией параллельно — тесты строго последовательно. Сборка M/M+T пользователя в
D:\Games\MFR\game живёт в виртуальной ФС MO2 (физических файлов модов нет — не считать «призраками»).
ГЛАВНАЯ ЦЕЛЬ: максимальный перенос text.dll в M и MT (переводы mrk/top/cel, язык по LAlt,
консоль, скрипт-монитор, фиксы багов).
```

## 1. Контекст

- **Проект**: Text.dll 2025 (fullrest.ru topic 43879, автор ksteel) — рефакторинг text.dll от 1С.
- **Текущее состояние (релиз 3.02, 18.11.2026)**: все 4 русских релиза 1С поддержаны:
  - **M** = ваниль 1.2.0722 (`.text` CRC 0x9FAE64F6) — работает в «экспортном» режиме: text.dll
    экспортирует ординалы 1–5 (text_1..text_5) NONAME, перевод через них, ванильные словари
    topdata.bin/celldata.bin; NoCDPatchVanilla; ролики: MoviePath-стаб + HD-патчи VideoPatchVanilla уже в коде (94af6b8, геймплейно не подтверждены).
  - **MT** = Morrowind+Tribunal 1.3.1029 (CRC 0x84938628) — полные хуки перевода, mrk/top/cel
    файлы работают, язык переключается по LAlt, консоль, сканер; ролики: MoviePath-стаб + HD-патчи VideoPatchTribunal уже в коде (94af6b8, геймплейно не подтверждены).
  - **MB / MTB** = 1.6.1820 (CRC 0x385688AF) — полные хуки, mrk/top/cel, LAlt, консоль, сканер,
    MCP-паритет видеоплеера, глушилка «movie file», BM-фиксы (unarmored, levelup, LoadBsa).
- **Глубинный сканер (HealthEngine, Фазы 1–6)** уже крос-версионный: ModelMonitor (NIF-валидатор
  0x6AE290/0x6BAA60/0x6C3790), TextureMonitor (DDS 0x6F2670/0x6FEF90/0x707C10), PhysicsMonitor
  (коллизионная сетка 0x482FA0/0x483FE0/0x488830) работают во всех трёх exe.
- **Что НЕ работает в старых версиях** (основные дыры паритета, по фактам пользователя 18.11.2026):
  1. **Перевод в M урезан частично**: темы/печать/cmp/клетки/travel в 1.2 УЖЕ переведены —
     exe сам вызывает импортируемые text_1..5 (6 сайтов, ординалы M-режима их покрывают, находка A.2).
     НЕ работают: mrk/top/cel ФАЙЛЫ (только .bin-словари) и переключение языка по LAlt.
     → LAlt-хуки в 1.2 (EnterChar 0x638589 / GetKeyData 0x406664 / EMS — найдены в A.2) +
     включение файлового загрузчика поверх ординалов; QuestsParse-аналог в 1.2 не найден — уточнить в B.
  2. **ScriptMonitor** — в M и MT монитор честно отключается (надёжная точка тика скрипт-машины
     не валидирована; в 1.6.1820 хук стоит на sub_40FC40, RVA 0xFC40).
  3. **Консоль** — в чистой M (1.2.0722) консоль не включается: morr_text_dll.cpp Initialize
     вызывает InitConsole() только при mw_version != MW_MORROWIND. Значит в M нет .help/.version/.dump/.fps/.priority.
  4. **HD-видео (720p)** — 14 узлов MCP-паритета УЖЕ в коде всех трёх версий (VideoPatchVanilla/Tribunal/Bloodmoon, 94af6b8);
     геймплейно в чистых 1.2/1.3 не подтверждено (на их дисках нет 720p-роликов). Глушилка «movie file» тоже уже в коде всех версий (NOP call sub_4720A0/4725E0/477400 внутри NoCDPatch*).
  5. **BM-фиксы движка** — unarmored-bug и levelup-фикс: пользователь НЕ знает, были ли эти баги
     в чистой M/MT — надо осмотреть exe 1.2.0722/1.3.1029 (есть ли баг в коде) и при наличии
     портировать фиксы (уже есть: unarmored-фикс имеет адрес MT 0x5470ED и включается ini [Rules] fix_unarmored_bug;
     levelup-фикс — узлы только 1.6.1820; в M нет ни того, ни другого).

## 2. Правила (наследуются из HealthEngine.md)

- Рабочий репозиторий: `D:\Games\MFR\game\text_dll-master-neural-revision`; эталон
  `D:\Games\MFR\game\text_dll-master-v_3.01.3` НЕ трогать.
- Исходники `.cpp/.h` — cp1251 (CRLF), править ТОЛЬКО через pwsh `[System.IO.File]::ReadAllText/WriteAllText`
  с `[System.Text.Encoding]::GetEncoding(1251)` (edit-инструмент падает с invalid UTF-8); после правки
  проверять loneLF=0.
- `.md` (включая этот файл), `angel.ini`, `CMakeLists.txt`, `versions.txt`, release-тексты — UTF-8 БЕЗ BOM.
- Любой патч exe — только с проверкой байтов (VerifyBytes) и сигнатурами; адреса — RVA (RVA = VA − 0x400000,
  хук = GetModuleHandleA(NULL) + RVA).
- Версия **3.02 фиксирована** — не менять без явного указания пользователя.
- После каждого закрытого шага: отметка в этом файле + короткий отчёт; коммит на ветке health-engine
  (или её потомке).
- `__thiscall` в typedef нельзя (C3865) → эмулировать `__fastcall(void* self, void* edxUnused, ...)`.
- `__declspec(thread)` НЕЛЬЗЯ в хуках HeapAlloc/VirtualAlloc/VirtualFree и CreateFileA (краш в
  LdrpGetNewTlsVector до создания TLS-вектора потока — урок 1.2/1.2g).
- OutputDebugStringA НЕ вызывать из горячих путей (внутри RaiseException(0x40010006) убивает процесс
  без отладчика — урок 4.4d); в AngelCrashHandler уже есть ШАГ -1 для 0x40010006 → CONTINUE_EXECUTION.
- Morrowind не запускается второй копией (вторая выходит через ~2 сек с exitCode=0) — тесты/батареи
  строго последовательно.
- Сборка M/M+T пользователя (D:\Games\MFR\game) использует MO2 (usvfs) — моды физически не существуют
  при прямом запуске, «ФАЙЛ НЕ НАЙДЕН» на них — норма, не «призраки».
- Синтетический ввод в игру невозможен (DirectInput exclusive) — срабатывание игровых хуков проверяет
  пользователь геймплейным тестом.

## Инструменты и стенды (арсенал из HealthEngine, всё проверено в деле)

- **Сборка:** cmake ПОЛНЫЙ путь 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' (в PATH его нет); боевой билд _build\Release\text.dll; тест-билд _build_test (ANGEL_TEST_BUILD: стенд-режимы [Test] CrashNow=1/ScannerRun=1, mw_version = MW_UNKNOWN).
- **dumpbin:** 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx86\x86\dumpbin.exe' /exports /imports text.dll — проверка ординалов 1–5 и импортов релизной DLL.
- **Тесты:** скрипты .ps1 в %TEMP% ПИСАТЬ С BOM (UTF8Encoding(True) — иначе PS 5.1 читает как ANSI, кириллица в регексах мусорится); дымовой прогон Start-Process → 25-90 сек → HasExited/MainWindowTitle → логи; DLL копировать в установку ВНУТРИ скрипта (Copy-Item), логи чистить явными путями (НЕ -Include без wildcard); Morrowind не запускается второй копией — тесты строго последовательно; игра при WM_CLOSE виснет сама (автосреда, DirectInput) — итоги проверять стенд-хостом.
- **Python:** py = C:\Program Files\Python314\python.exe (3.14.4); «python» в PATH не работает (App execution alias); в py установлены pefile + capstone (нужны sig_search.py).
- **IDA MCP** (uvx ida-mcp, headless): базы трёх exe — 1.2.0722 (instance b448d6b087c9), 1.3.1029 (f1bfa5c63322), 1.6.1820 (ac32657f9f39); для разбора НАШЕЙ text.dll копировать её в D:\Games\MFR\game\tmp-re\text_*.dll и открывать заново (IDA кэширует .i64 — старая база показывает старый код!); API: db.strings, db.xrefs.to_item(ea), db.functions.get_at(ea), db.pseudocode.decompile(ea) / db.pseudocode.get_text, поиск байтов — ida_bytes.get_bytes(seg)+bytes.find (idaapi.find_binary в IDA 9.4 ОТСУТСТВУЕТ); tinfo — idaapi.get_tinfo.
- **Дампы крашей:** WER %LOCALAPPDATA%\CrashDumps\; разбор — py D:\Games\MFR\game\tools\parse_md.py <dmp> (общее) и скрипты в %TEMP%: mdwalk.py (модули + EBP-цепочки ВСЕХ потоков), mdthread.py (стек конкретного потока), exc.py (код исключения).
- **Стенды:** D:\Games\MFR\game\he-crash-stand\ — he_load_host.exe (LoadLibrary→Sleep→FreeLibrary; argv[2]=="exit" → ExitProcess), he_crash_host.exe (краш после LoadLibrary — проверка CrashDumpSystem), he_audio_host.exe (DirectSound: dsound.dll грузится ДО text.dll); text.dll из _build_test.
- **Верификация адресов:** tools\verify_layout.py [exe] (5 профилей: original/m/mt/mb/mtb + HealthEngine-сигнатуры NIF/DDS/interp/grid).
- **Ищейка сигнатур:** tools\sig_search.py — py tools/sig_search.py <exe> "8B 44 24 08 ?? ?? 8B" [--all --limit N --disasm]; дамп: py tools/sig_search.py <exe> --dump-va 0x573EBE --len 24 --mask-addresses (маскирует dword-адреса образа — сигнатура из одной версии ищется в другой); сверено с IDA: байт-в-байт.
- **Аудит кодировок:** tools\check_encodings.py — py tools/check_encodings.py (проверяет cp1251+CRLF у .cpp/.h, UTF-8 без BOM у .md/.ini/.rc/.txt; _reference/_build/backup/libs пропускает); 0 — чисто, 1 — есть нарушения.
- **Внешние программы (D:\Programs\Sysinternals):** ProcessMonitor\Procmon64.exe (журнал файловых операций игры — проверка, что M реально грузит mrk/top/cel), DebugView\Dbgview.exe (приём OutputDebugString; только холодные точки), HxD\HxD.exe (hex-редактор), x64dbg\x96dbg.exe (оболочка; для 32-битной игры запускать x32\x32dbg.exe).
- **Кодировки:** .cpp/.h cp1251 CRLF (pwsh ReadAllText/WriteAllText с Encoding 1251, потом проверка loneLF=0); .md/angel.ini/CMakeLists.txt/versions.txt/release-тексты — UTF-8 без BOM (UTF8Encoding(False)); git show байтовых файлов — только через cmd /c с перенаправлением (PS-конвейер портит байты).
- **PowerShell-уроки:** «$var:» в строке → ParserError → «${var}:»; цепочки присвоений НЕ оставлять с | Out-Null (обнуляет → файл записывается пустым); angel.ini править только Replace по точным строкам; [System.IO.Compression.ZipFile]::CreateFromDirectory для zip (Open с ZipArchiveMode не резолвится); Get-FileHash не ест byte[] по конвейеру.
- **Парк установок:** D:\Games\Morrowind_versions\1morrowind_clean (M 1.2.0722), 2Morrowind+Tribunal (MT 1.3.1029), 3Morrowind+BloodMoon (MB 1.6.1820), 4Morrowind+Tribunal+Bloodmoon (MTB 1.6.1820), D:\Games\MFR\game (MCP+MGE + MO2-сборка пользователя).

## 3. Инвентаризация фич MTB → кандидаты на внедрение в M/MT

| # | Фича (работает в MTB) | В MT (1.3.1029) | В M (1.2.0722) | Что нужно для внедрения |
|---|---|---|---|---|
| 1 | **Полный перевод: mrk/top/cel + язык по LAlt** | ✅ есть | ⬜ нет (только .bin-словари через ординалы) | Найти адреса хуков перевода в 1.2.0722 (аналоги 1.3/1.6: dictstr/printf/cmp/checktopic/…) и перевести M на полный режим хуков |
| 2 | ScriptMonitor (тик скрипт-машины, зависания/медленные) | ⬜ нет (тика нет отдельной функцией) | ⬜ нет | Найти точку тика (цикл интерпретатора) в 1.3 и 1.2, сигнатуры, VerifyBytes |
| 3 | Консоль (.help/.version/.dump/.fps/.priority) | ✅ есть | ⬜ нет (InitConsole только при mw_version != MW_MORROWIND) | Найти адреса консольного ввода/вывода в 1.2.0722, снять условие |
| 4 | HD-видео 720p (MCP-паритет, 14 узлов) | 🔧 код есть (VideoPatchTribunal, 94af6b8) | 🔧 код есть (VideoPatchVanilla, 94af6b8) | Осталась геймплейная проверка 720p в 1.2/1.3 (E.3) |
| 5 | Глушилка диалога «movie file» | ✅ есть (NOP call sub_4725E0) | ✅ есть (NOP call sub_4720A0) | Закрыто в коде; проверить в игре (E.4) |
| 6 | BM-фиксы: unarmored-bug, levelup (были ли баги в чистых M/MT — ОСМОТРЕТЬ) | ⬜ неизвестно | ⬜ неизвестно | Проверить код 1.2/1.3 (IDA); при наличии бага — портировать фиксы 1.6 |
| 7 | Фикс вылета при длинных скриптах (EnableConsole=1, Tamriel Rebuilt) | 🔧 частично: в ConsoleEngine.cpp уже malloc 4096 при raw_len≥1023 | ⬜ | Проверить, закрывает ли буфер 4096 баг (E.2), иначе искать корень |
| 8 | Сканер (HealthEngine Фазы 1–6) | ✅ уже | ✅ уже | — (закрыто в 1.4) |
| 9 | Локальные ролики | ✅ (94af6b8) | ✅ (94af6b8) | — (закрыто) |

Порядок приоритета: **1 (главная цель пользователя)** → 2 (главный долг HealthEngine) → 3 (даёт
пользователю инструменты) → 6/7 (баги) → 4/5 (полировка видео). После каждой внедрённой фичи —
геймплейный тест пользователем.

## 4. Известные адреса и факты (накоплено в HealthEngine, использовать как старт)

- **Хуки перевода (для фичи 1)**: в MT (1.3.1029) — полная раскладка 25 адресов в
  docs/phase-mt/tribunal-1.3.1029-layout.md; в MB/MTB (1.6.1820) — таблица из 9 записей совпадает
  с оригинальной 1С-DLL (backup/1c-text-dll): dictstr 0x573EBE, travel_printf 0x610976, prn1 0x5CF06C,
  prn2 0x5CF1BE, cmp 0x5CEDD8, checktopic 0x40B892 (27 б), QuestsParse 0x431D31, mark_topic 0x4AD6E3,
  journal_parse 0x4AE380. Для M (1.2.0722) аналоги НЕ разложены (поэтому и экспортный режим) — их и
  искать (в т.ч. LAlt-обработчик/шрифтовые переключения: как это сделано в 1.3/1.6 — взять адреса
  переключателя языка из существующего кода text.dll для MT/MTB).
- **Скриптовый VM**:
  - 1.6.1820: интерпретатор sub_4FDB00 (0x4FDB00–0x4FE677, `retn 0`, __thiscall БЕЗ стековых аргументов;
    коллеры 0x40FC60 в цикле sub_40FC40 и 0x4FDAE5 в sub_4FDA40); **тик** sub_40FC40 (RVA 0xFC40),
    сигнатура 17 б `A1 E0 67 7C 00 53 8B D9 8B 08 56 8B 71 2C 57 8B CE`; 4 коллера тика:
    0x419ac4 (sub_419a90), 0x4c601d (sub_4c54c0 — загрузка мира), 0x5fb11a, 0x5fe929; this = dword_7C67DC;
    цикл: SAVE/RESTORE [v2+16] вокруг interp(*(i+8)), итератор sub_47E720.
  - 1.2.0722: интерпретатор sub_4F8B40 (0x4F8B40–0x4FB6E3, __thiscall с 4 СТЕКОВЫМИ аргументами;
    коллер 0x40F649: `6a 00 6a 00 6a 00 74 03 51 eb 02 6a 00 8b 48 04 e8`; коллер 0x494817);
    цикла-тика как отдельной функции НЕТ — цикл внутри большой SEH-функции sub_40F5F0
    (пролог `25 00 00 00 00 83 ec 08 56 8b f1 e8 20 fe 03 00 8b 4e 4c`; xrefs косвенные — регистрация в рантайме).
  - 1.3.1029: интерпретатор sub_4FD420 (0x4FD420–0x4FFFC3, 4 СТЕКОВЫХ; коллер 0x41a643 — call БЕЗ push
    и БЕЗ mov ecx!); цикл — внутри большой SEH-функции (пролог `64 a1 00 00 00 00 6a ff 68 f0 f1 71 00 50 64 89 25 00 00 00 00`).
  - Имя скрипта — ИНЛАЙН-буфер: 1.2/1.3: (char*)this+16; 1.6: this+4 (НЕ указатель — урок 4.4c).
- **Видеоплеер**: 14 узлов MCP-паритета — VideoPatchBloodmoon (1.6.1820, HD 720p), VideoPatchVanilla (1.2.0722) и VideoPatchTribunal (1.3.1029) — все в mw_exepatches.cpp (94af6b8); для 1.2/1.3
  плееры портированы через mov al,'C' + ReplaceCode-хук sprintf-сайтов + стаб «Data Files\Video\%s» (94af6b8); геймплейная проверка HD в 1.2/1.3 не проводилась.
- **Консоль**: InitConsole()/InitCoreScanner() вызываются в Initialize (morr_text_dll.cpp ~163–193);
  условие `mw_version != MW_MORROWIND` отсекает консоль И сканер в M (сканер уже вынесен в 1.4, консоль — нет).
- **BM-фиксы (для фичи 6)**: unarmored-фикс и levelup-фикс реализованы в ветке MTB (1.6.1820); для
  чистых M/MT они отключены (слепые BM-патчи). В IDA проверить: в 1.2.0722/1.3.1029 код расчёта
  unarmored/levelup — есть ли тот же баг (сравнить с байтами 1.6.1820 ДО фикса).
- **verify_layout.py**: блок «HealthEngine Фаза 4» (he_nif_validate/he_dds_parse/he_script_interp/he_grid_cell
  по 3 профилям, 16/16 OK) — расширять новыми сигнатурами по мере находок.

## 5. ПЛАН по фазам

### Фаза A — Инвентаризация и карта точек входа ✅
- A.1 ✅ Сверены функциональные матрицы M/MT/MTB по коду text.dll (ветки Initialize/mw_version); таблица «фича → версии → адрес/статус» — docs/health-engine2/feature-matrix.md.
- A.2 ✅ Через IDA MCP (базы 3 exe) + sig_search найдены точки входа в 1.2.0722 и 1.3.1029:
  - перевод 1.2: УЖЕ вшит в exe как импорт-вызовы text_1..5 (6 сайтов: темы 0x40B896, печать 0x5C8527/0x5C8679, cmp 0x5C829A, dictstr-стаб sub_720400, travel 0x607C96) — ординалы M-режима их покрывают; LAlt-хуки: EnterChar 0x638589 ✅, GetKeyData 0x406664 ✅ (байты идентичны 1.3-сайтам), EMS-аналога в 1.2 НЕТ (SEH-функция 0x60BA50, символьная вставка иначе — вердикт B.1);
  - тик скрипт-машины (фича 2): 1.2 = 0x40F632, 1.3 = 0x40F642 — идентичная сигнатура 20 б, SEH-функция sub_40F5xx, пролог не задет;
  - консоль 1.2 (фича 3): hook 0x4F3F10 (jz 6 б), normal_exit 0x4F3F16, error_exit 0x4F402E, printf 0x40F940, gamedatap 0x7B679C — полный комплект;
  - фича 6: unarmored-баг ЕСТЬ в 1.2 (0x54157D, «0F 84 6B 02 00 00»), update_ac 1.2 = 0x5BEC20 (sub_40FEF0 — подтверждено);
  - QuestsParse-аналог в 1.2 сигнатурно НЕ найден (журнальная функция 0x4AC9D0 есть); расхождение dictstr MT закрыто: 0x573EBE валиден (strlen-блок перед std::string::assign), 0x56B65E — другой похожий блок.
- A.3 ✅ Каждая точка зафиксирована: VA/RVA, сигнатуры (до первого релоцируемого операнда), семантика (вход/выход, this), коллеры — всё в docs/health-engine2/01-feature-map.md.

### Фаза B — Полный перевод в M: mrk/top/cel + LAlt (главная цель) ✅
- B.1 ✅ Разобраны точки перевода/LAlt в 1.2.0722: хуки перевода НЕ НУЖНЫ (импорт-вызовы text_1..5 покрыты ординалами); LAlt-хуки ВАЛИДНЫ: EnterChar 0x638589 (sig `83 C9 FF 33 C0 8D 7C 24 40`), GetKeyData 0x406664 (sig `55 68 00 01 00 00 50 FF 51 24`) — байты идентичны 1.3; EMS-хук: в 1.2 аналога сайта НЕТ (SEH-функция 0x60BA50 устроена иначе) → пропустить с логом. Детали: docs/health-engine2/01-feature-map.md §7.
- B.2 ✅ Вердикт LAlt в 1.2: ставим EnterChar (Intercept 5) + GetKeyData (Intercept 10); EMS — только для MT/MB (в M не ставим, честно логируем). Если многострочный ввод в 1.2 останется английским — геймплей-тест покажет, вернёмся к sub_5726C0.
- B.3 ✅ Гибрид для M реализован: ординалы остаются; VanillaDataLoader грузит mrk/top/cel (мягкий режим g_FileLoadersStrict, файловые словари в приоритете, .bin — fallback; VanillaLookupTopic/Cell ищут сначала в файлах); EnterChar 0x638589 + GetKeyData 0x406664 (VerifyBytes) ставятся в M, EMS пропущен с логом; setup_mw_layout() заполнена; InitMWKeyboard вызывается в ветке M (флаг EnableRussianLocalization читается напрямую из angel.ini). Собрано: 393216 б, ординалы 1–5 NONAME + dummy @6.
- B.4 ✅ Сборка ✅ (393728 б, ординалы 1–5 NONAME + dummy @6); стенды 1morrowind_clean/2Morrowind+Tribunal/3Morrowind+BloodMoon (свежая DLL 6B2C4741..., бэкапы в backup_text_dll\), angel.ini настроены; меню-прогоны M — пользователем (B.5).
- B.5 ✅ ГЕЙМПЛЕЙНЫЙ ТЕСТ пройден (19.11.2026): чистая M 1.2.0722 — игра грузится, диалоги на русском, LAlt переключает язык, popup «Русский»/«English» выводится, вылетов нет. По пути пойман и исправлен краш при LAlt (game_popup_print для M был NULL → 0x5E7880, коммит 009b79e).

### Фаза C — ScriptMonitor в M и MT ✅
- C.1 ✅ Точка тика в 1.2.0722: функция-тик = sub_40F5E0 (0x40F5E0–0x40F787), SEH-пролог `64 A1 00 00 00 00 6A FF 68 40 29 71 00 50 64 89 25 00 00 00 00 83 EC 08 56 8B F1`; хук — НА ВХОДЕ функции (как 4.4e в 1.6), НЕ граница цикла 0x40F632 (горячий путь, N раз за тик); коллер 0x41A5F3 (внутри sub_41A540); interp sub_4F8B40 НЕ патчится.
- C.2 ✅ Точка тика в 1.3.1029: sub_40F5F0 (0x40F5F0–0x40F797), пролог идентичен 1.2 кроме SEH-адреса (`68 F0 F1 71 00`); хук на входе 0x40F5F0; коллер 0x41A643; цикл-голова 0x40F642 (20 б идентичны 1.2).
- C.3 ✅ Код: kScriptTickSigM[27]/kScriptTickSigMT[27] (точные сигнатуры, 27 б), ScriptTickRvaAndSig расширен case MW_MORROWIND (RVA 0xF5E0) и MW_TRIBUNAL (RVA 0xF5F0); VerifyEngineBytes, QPC целого тика (пороги 100/3000 мс, имя не читаем — общий код 4.4e). Собрано: 393728 б, ординалы 1–5 NONAME + dummy @6. Урок: длину сигнатуры сверять с hex-дампом (26→27, C2078).
- C.4 ✅ Сборка Release ✅ (393728 б) + _build_test ✅ (358912 б, ANGEL_TEST_BUILD); стенд he_load_host ✅: «DLL loaded → OK: unloaded cleanly», «монитор отключён» (mw_version=0), итоги 0/0/0; меню-прогоны M и MT — пользователем в C.5.
- C.5 ✅ ГЕЙМПЛЕЙНЫЙ ТЕСТ пройден (19.11.2026): M и MT — сейвы загружены, игры живы; «Тик скрипт-машины выполнен…» в логах; итоги при штатном выходе: M — тиков = 3562, MT — тиков = 5197; медленных (>100 мс) = 0, зависаний = 0 в обеих.

### Фаза D — Консоль в M (1.2.0722) ✅
- D.1 ✅ Консоль включается во всех версиях: setup_mw_layout() дополнена адресами консоли 1.2.0722 (hook 0x4F3F10 = jz `0F 84 18 01 00 00`, norm 0x4F3F16, err 0x4F402E, printf 0x40F940, gamedatap 0x7B679C); InitConsole для M делает VerifyBytes (6 б) и мягко отступает при несовпадении; условие `mw_version != MW_MORROWIND` в Initialize снято. Структура 1.2-функции sub_4F3F00 идентична 1.3-аналогу 0x4F78A0: test al,al; jz; [ebp+5Ch] — командная строка. Собрано: 393728 б.
- D.2 ✅ Сборка ✅ (394752 б, SHA256 68403C16...); свежая DLL разложена по всем 4 стендам (M/MT/MB/MTB) с бэкапами в backup_text_dll\.
- D.3 ✅ ГЕЙМПЛЕЙНЫЙ ТЕСТ пройден (19.11.2026): консоль работает в M и MT — `.help`/`.version`/`.fps` открываются через `~`, вылетов нет; попутно подтверждён levelup-баг (сообщения уровня не показываются в обеих версиях).

### Фаза E — Баги и видеополировка ⬜
- E.1 ✅ unarmored: баг в 1.2 ЕСТЬ (0x54157D, je 0F 84 6B 02 00 00 — тот же паттерн, что в 1.3/1.6); портировано в M: setup_mw_layout (unarmored_fix_addr=0x54157D, enter_menu 0x586E60, leave_menu 0x586C19, update_ac 0x5BEC20) + InitArmorFix() в ветке M. levelup: баг ПОДТВЕРЖДЁН геймплейно в M и MT (тест D.3) и РЕАЛЬНОЕ ОКНО УРОВНЯ НАЙДЕНО: 1.2 sub_5C9880 (0x5C9880–0x5CA7DE), 1.3 sub_5D08D0 (0x5D08D0–0x5D1838), 1.6 sub_5D90A0 (эталон); механизм — GetPrivateProfileStringA(lpAppName=GMST(sLevelUp), lpKeyName=sprintf("%s%d", GMST(sLevel), уровень+1), "WindowName", 0x1000, ".\\Morrowind.ini") с fallback «Default»; первая итерация фикса (f1d6bf6, узлы «по аналогии» 0x612865/0x613DCC/0x61E502 и 0x584098/0x58447F/0x616C12) НЕ СРАБОТАЛА (ретест пользователя 21:48) — те узлы в tooltip-функциях. Вторая итерация: паттерны 16 б (mov ecx,gamedatap; push GMST-ID; call загрузчика) — 1.2 секция 0x5C9A5B (ID 677)→«Level Up» 0x7926F8, ключ 0x5C9A77 (ID 911)→«Level» 0x768C17; 1.3 секция 0x5D0AAB (ID 679)→0x797A58, ключ 0x5D0AC7 (ID 920)→0x76DC57; замены mov eax,offset + NOP×11; 1.6-узлы без изменений; заголовок окна (GMST 672/674/678) НЕ трогается; FixLevelUpMessages() вызывается в M-ветке Initialize (ini [Rules] FixLevelUpMessages=1). Проверка — повторный E.3-прогон.
- E.2 ✅ статика: буфер консоли уже динамический (normal_buf 1024 → malloc 4096 при raw_len ≥ 1023, с 3.01.3 — длинные игровые Script-строки без «.» не парсятся); НАЙДЕН корень-кандидат — argv[64] без ограничения argc: «.»-строка с >63 словами переполняла стек → фикс `if (argc < 63)` в GameCommandLine; геймплейное воспроизведение в MT/MTB — в тестах C.5/D.3.
- E.3 ⬜ HD-видео для 1.2/1.3 (фича 4): паритет-патчи УЖЕ в коде (94af6b8, VideoPatchVanilla/Tribunal, 14 узлов, с VerifyBytes); геймплейная проверка роликов + проверка сообщений уровня (E.1-levelup-фикс) во всех трёх установках.
- E.4 ⬜ Глушилка «movie file» (фича 5): уже в коде всех версий (NOP call sub_4720A0/4725E0/477400 в NoCDPatch*) — геймплейная проверка, что диалог не появляется.

### Фаза F — Верификация и релиз ⬜
- F.1 ✅ verify_layout.py: блок HE2_CHECKS (Фазы B–E: EnterChar/GetKeyData/EMS/консоль/unarmored/тик — SEH-пролог префикс 9 б + хвост 15 б) для M/MT/MB; прогнано по 5 exe (original/m_10722/mt_11029/mb_11620/mtb_11620) — 0 расхождений.
- F.2 ⬜ Долгий тест 3 × 25–30 мин (M, MT, MTB) с полным сканером; замер WorkingSet (утечки).
- F.3 🔄 Доки: docs/health-engine2/ (карта точек входа ✅, §8 итоги B–F ✅), HealthEngineSystem.txt ✅ дополнен (паритет версий, ScriptMonitor 1.2/1.3); versions.txt — строка о паритете (по указанию пользователя), релизный zip пересобрать.
- F.4 ⬜ ГЕЙМПЛЕЙНАЯ ПРИЁМКА пользователем на всех установках. Финал: «Фаза F ✅».

## 6. Риски и открытые вопросы

- Патч САМОЙ горячей функции VM небезопасен (урок 4.4e: голый прокси-детур на входе interp валил
  игру 0xC0000409 + прыжок в стек) — точка тика в 1.2/1.3 должна быть РЕЖЕ интерпретатора и не ломать
  SEH-каркас больших функций (1.2/1.3 циклы живут внутри SEH-функций — проверять прологи!).
- В 1.3 коллер интерпретатора 0x41a643 вызывается БЕЗ mov ecx — тик-функция может получать this иначе
  (глобальный регистр/косвенно); учитывать при выборе точки.
- Консоль в 1.2.0722: если движок не имеет консольного ввода вообще (ваниль до Tribunal), план D
  превращается в «порт консольного рендера» — оценить объём в A.2 и, при неподъёмности, честно закрыть
  как «невозможно без глубокого патча», оставив сканер и остальное.
- Перевод M (Фаза B): хуки перевода в 1.2.0722 могли быть вынесены по-другому (ваниль древнее);
  если полный набор хуков не найдётся — гибридный режим (ординалы + mrk/top/cel-подгрузка) или честный
  отказ с объяснением. LAlt-переключение зависит от шрифтового слоя: в 1.2 его может не быть вовсе.
- MO2-сборка пользователя (D:\Games\MFR\game) — при прямом запуске моды не видны физически
  (usvfs); «ФАЙЛ НЕ НАЙДЕН» на .esp/.esm сборки — норма.

## 7. Журнал выполнения

| Дата | Шаг | Результат | Коммит |
|---|---|---|---|
| 18.11.2026 | A.0 | Создан HealthEngine2.md (план паритета MTB→MT/M, инвентаризация 7 фич, фазы A–E, промт для новой сессии) | 56ec447 |
| 18.11.2026 | A.0b | Дополнено фактами пользователя: в M не работают mrk/top/cel и LAlt-переключение языка (только .bin-словари), цель — максимальный перенос в M/MT; добавлены фичи 1 (полный перевод в M — главная) и 6 (осмотр unarmored/levelup в чистых M/MT); фазы B–F перенумерованы | — |
| 18.11.2026 | A.0c | Арсенал дополнен: dumpbin, sig_search.py + check_encodings.py (pefile/capstone установлены), Sysinternals (ProcMon/DebugView/HxD/x64dbg) в D:\Programs\Sysinternals; валидация sig_search: аналог dictstr 1.6 в 1.3.1029 найден по 0x56B65E (в layout 0x57C6DE — там другой код), в 1.2.0722 не найден; check_encodings: 12 loneLF в include/src/tools + LICENSE.txt BOM + ReadMe.txt cp1251 | — |
| 19.11.2026 | A.1 | Сверены матрицы M/MT/MTB по коду text.dll: docs/health-engine2/feature-matrix.md; найдено — фичи 4/5 (HD-видео, глушилка movie file) уже в коде всех версий (94af6b8), план скорректирован; реальные дыры M: перевод+LAlt, консоль, тик, unarmored, levelup; дыры MT: тик, levelup; расхождение dictstr MT (код 0x573EBE vs сиганалог 0x56B65E) — разобрать в A.2 | 04f1ae6 |
| 19.11.2026 | A.2 | Найдены точки входа в 1.2/1.3 (IDA MCP + sig_search): перевод 1.2 вшит в exe (импорты text_1..5, 6 сайтов — ординалы покрывают); LAlt-адреса 1.2 (EnterChar/GetKeyData/EMS-func); тик 1.2=0x40F632, 1.3=0x40F642 (идентичная сигнатура); консоль 1.2 полный комплект (0x4F3F10/0x4F3F16/0x4F402E/0x40F940/0x7B679C); unarmored-баг есть в 1.2 (0x54157D); update_ac 1.2=0x5BEC20; QuestsParse-аналог не найден; dictstr MT: 0x573EBE валиден | adf64f8 |
| 19.11.2026 | A.3 | Карта точек входа: docs/health-engine2/01-feature-map.md (адреса/сигнатуры/семантика/коллеры по 3 версиям) | adf64f8 |
| 19.11.2026 | B.1/B.2 | LAlt в 1.2: EnterChar 0x638589 ✅ / GetKeyData 0x406664 ✅ (байты = 1.3-сайтам), EMS-аналога НЕТ (SEH-функция 0x60BA50 устроена иначе) — ставим 2 хука, EMS пропускаем; хуки перевода M не нужны (импорт-вызовы text_1..5 покрыты ординалами) | — |
| 19.11.2026 | B.3 | Гибрид M реализован и собран: файловый загрузчик mrk/top/cel поверх .bin + LAlt-хуки (VerifyBytes) + флаг EnableRussianLocalization в ветке M | 1f84b6f |
| 19.11.2026 | C.1/C.2 | Точки тика: 1.2 sub_40F5E0 / 1.3 sub_40F5F0 (входы SEH-функций, коллеры 0x41A5F3/0x41A643), циклы 0x40F632/0x40F642 — хук НА ВХОДЕ функции, interp не трогаем | 6790ce9 |
| 19.11.2026 | C.3 | ScriptMonitor: сигнатуры 27 б для M/MT, ScriptTickRvaAndSig расширен (RVA 0xF5E0/0xF5F0), собрано 393728 б | 6790ce9 |
| 19.11.2026 | D.1 | Консоль в M: адреса 1.2.0722 в setup_mw_layout (hook 0x4F3F10, norm 0x4F3F16, err 0x4F402E, printf 0x40F940, gamedatap 0x7B679C), VerifyBytes-ветка в InitConsole, условие !=MW_MORROWIND снято; собрано 393728 б | 34ebd97 |
| E.1 | unarmored-M портирован (layout+InitArmorFix в ветке M, собрано 393728 б); levelup — разведка, порт отложен до геймплейного подтверждения | 550c691 |
| E.2 | argv[64]-переполнение в GameCommandLine залатано (argc < 63); буфер уже динамический; собрано 393728 б; воспроизведение TR — за пользователем | 5ca4f6b |
| F.1 | verify_layout.py: HE2_CHECKS (B–E) для M/MT/MB; 5 exe — 0 расхождений | 91d90db |
| F.3 (часть) | HealthEngineSystem.txt: раздел «ПАРИТЕТ ВЕРСИЙ» + ScriptMonitor 1.2/1.3; feature-map §8 «Итоги внедрения B–F»; свежая DLL разложена по стендам M/MT/MB (бэкапы в backup_text_dll\) | 17e4526 |

| 19.11.2026 | B.5 | ГЕЙМПЛЕЙНЫЙ ТЕСТ ✅: чистая M — диалоги русские, LAlt переключает, popup «Русский»/«English», вылетов нет; попутный фикс краша LAlt (game_popup_print 0x5E7880) | a6ce68c |
| 19.11.2026 | C.4 (часть) | Стенд he_load_host: ANGEL_TEST_BUILD — чистая загрузка/выгрузка, «монитор отключён» (mw_version=0), итоги 0/0/0 | 7b003f2 |
| 19.11.2026 | C.5 | ГЕЙМПЛЕЙНЫЙ ТЕСТ ✅: M и MT — сейвы, тик-логи, итоги при выходе: M 3562 тика / MT 5197 тиков, медленных 0, зависаний 0 | 7b003f2 |
| 19.11.2026 | tools | check_encodings.py: tmp-re в SKIP_DIRS (временные UTF-8 копии не флажить); аудит: мои файлы чисты, остались 14 апстрим-нарушений | 0a8dcaf |
| 19.11.2026 | D.2/D.3 | ГЕЙМПЛЕЙНЫЙ ТЕСТ ✅: консоль работает в M и MT; levelup-баг подтверждён в обеих версиях | f1d6bf6 |
| 19.11.2026 | E.1 (levelup) | Фикс сообщений уровня портирован в 1.2/1.3 (таблица узлов по версиям + VerifyBytes; 1.2 — патчи общих хвостов 0x584098/0x58447F и сайта 0x616C12 с прыжком на 0x617457); FixLevelUpMessages в M-ветке; собрано 394752 б | f1d6bf6 |
| 19.11.2026 | E.1 (levelup, итерация 2) | РЕТЕСТ пользователя: текста всё ещё нет в M и MT. Разбор показал — узлы f1d6bf6 били в tooltip-функции, НЕ в окно уровня. Найдено настоящее окно уровня: 1.2 sub_5C9880 (секция GMST(677) @0x5C9A5B, ключ GMST(911) @0x5C9A77), 1.3 sub_5D08D0 (GMST(679) @0x5D0AAB, GMST(920) @0x5D0AC7), механизм GetPrivateProfileStringA + «%s%d»; узлы переписаны (паттерн 16 б с thiscall-загрузчиком → mov eax,строка+NOP); собрано 394240 б, DLL в 4 стендах | 307ec79 |
