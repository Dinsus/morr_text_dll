# Инструменты разработчика / Developer tools

Служебные утилиты для локальной проверки раскладок, поиска сигнатур, контроля
кодировок и стендовой проверки `text.dll`. Они не входят в сборку `text.dll` и
не запускаются в CI.

## Русский

### Python-утилиты

Требуется Python 3. Для `sig_search.py` нужен пакет `pefile`; `capstone`
нужен только для `--disasm`.

| Файл | Назначение | Запуск |
|---|---|---|
| `verify_layout.py` | Сверяет таблицы адресов и сигнатур из `src\mw_layout.cpp` с `Morrowind.exe`. Режим определяется по CRC секции `.text`: `M` (1.2.0722), `MT` (1.3.1029), иначе `MB` (1.6.1820; MCP-патченный exe тоже проходит). | `python tools\verify_layout.py [M\|MT\|MB] [путь_к_Morrowind.exe]`. По умолчанию ищет `..\Morrowind.Original.exe` рядом с папкой репозитория. Код возврата 0 — всё совпало, 1 — есть расхождения. |
| `sig_search.py` | Поиск байтовых сигнатур с масками в PE-файлах. | `pip install pefile capstone`<br>`python tools\sig_search.py <exe> "8B 44 24 08 ?? ?? 8B" --all`<br>`python tools\sig_search.py <exe> --dump-va 0x573EBE --len 24` |
| `check_encodings.py` | Проверяет соглашения проекта: `.cpp/.h/.c` — cp1251 + CRLF, `.md/.ini/.rc/.txt` — UTF-8 без BOM. | `python tools\check_encodings.py [корень]`. Код возврата 0 — чисто, 1 — есть нарушения. |
| `scripts\gen_sigs.py` | Генерирует C++-массивы и строки таблицы сигнатур для списка адресов из скрипта. | `python tools\scripts\gen_sigs.py <Morrowind.exe> [--out <файл>]` |
| `scripts\verify_sigs.py` | Проверяет согласованность массивов и таблицы в `src\mw_layout.cpp`; при указании exe подбирает подходящую таблицу (`BLOODMOON`, `TRIBUNAL`, `TRIBUNAL14`) и сверяет байты. Код возврата 1 — нарушения исходника или ни одна таблица не совпала с exe. | `python tools\scripts\verify_sigs.py [оригинальный.exe] [патченный.exe]` |

Описание ключей `sig_search.py` и формат сигнатур — в docstring файла.
`gen_sigs.py` использует зашитый список из 25 адресов раскладки 1.6.1820;
путь к exe и файл результата задаются аргументами.
`verify_layout.py` читает `src\mw_layout.cpp` относительно корня репозитория;
сам `Morrowind.exe` в репозиторий не входит.

### Стенды и тестовые программы

Исходники C++ в `tools\` собираются MSVC (x86) из **x86 Native Tools Command
Prompt for VS 2022**. Это отдельные консольные программы, в CMake-сборку DLL они
не входят.

| Файл | Назначение | Сборка и запуск |
|---|---|---|
| `test_ordinals.cpp` | Проверяет экспортируемые ординалы 1–5 `text.dll` и базовые вызовы. | `cl /nologo test_ordinals.cpp`<br>`test_ordinals.exe <text.dll> <ours\|1c>`<br>В текущем каталоге нужны `celldata.bin` и `topdata.bin`. |
| `he_load_host.cpp` | Загружает тестовую сборку `text.dll` (`ANGEL_TEST_BUILD`), ждёт и штатно выгружает. Режим `exit` имитирует выход игры через `ExitProcess`. | `cl /nologo he_load_host.cpp`<br>`he_load_host.exe <text.dll> [секунды\|exit]` |
| `he_crash_host.cpp` | Загружает тестовую сборку `text.dll` и намеренно падает вне `DllMain` — проверка краш-фильтра (`[Test] CrashNow=1`). | `cl /nologo he_crash_host.cpp`<br>`he_crash_host.exe <text.dll>` |
| `he_audio_host.cpp` | Стенд `AudioMonitor`: загружает DLL, создаёт DirectSound-буфер, проигрывает короткий звук и выгружает DLL. | `cl /nologo he_audio_host.cpp user32.lib`<br>`he_audio_host.exe <text.dll>` |

`he_*_host` рассчитаны на тестовую сборку `text.dll` с `ANGEL_TEST_BUILD` и
соответствующие ключи `[Test]` в `angel.ini` (`ScannerRun=1` для сканера,
`CrashNow=1` для краш-хоста). В обычной релизной сборке этих тестовых режимов
нет. `he_crash_host` намеренно вызывает падение процесса.

### Сейвы

`scripts\save_inspector.py` — разбор `.ess` без внешних зависимостей: список
плагинов, гистограмма типов записей, число изменённых `CELL`, крупнейшие записи
и сравнение нескольких файлов.

```bat
python tools\scripts\save_inspector.py <файл.ess> [<файл2.ess> ...]
```

### Резервные копии оригиналов 1С

`scripts\backup_1c.py` копирует оригинальные `Text.dll` из трёх стендов
(1.2.0722, 1.3.1029, 1.6.1820) в локальный каталог `backup\1c-text-dll` и
пишет туда README с SHA-256. Каталог стендов передаётся аргументом и должен
содержать подпапки `1morrowind_clean`, `2Morrowind+Tribunal` и
`3Morrowind+BloodMoon`.

```bat
python tools\scripts\backup_1c.py <каталог_стендов> [--dest <каталог>]
```

Скопированные DLL проприетарные: они остаются только локально, каталог
`backup/1c-text-dll` исключён из git и не должен попадать в релизы.

### Общие замечания

- `text.dll`, `Morrowind.exe` и `Data Files` в репозитории не хранятся.
- Исходники C++ в `tools\` — Windows-1251/CRLF без BOM; Python-скрипты и этот
  README — UTF-8 без BOM. Правила кодировок проверяет `check_encodings.py`.
- Самотест SaveCleaner (`tools\SaveCleanerSelfTest`) описан в
  [CONTRIBUTING.md](../CONTRIBUTING.md) и [TESTING.md](../TESTING.md).

## English

### Python utilities

Python 3 is required. `sig_search.py` needs `pefile`; `capstone` is only needed
for `--disasm`.

| File | Purpose | Usage |
|---|---|---|
| `verify_layout.py` | Verifies the address/signature tables in `src\mw_layout.cpp` against `Morrowind.exe`. The mode is detected from the `.text` CRC: `M` (1.2.0722), `MT` (1.3.1029), otherwise `MB` (1.6.1820; an MCP-patched exe is accepted too). | `python tools\verify_layout.py [M\|MT\|MB] [path_to_Morrowind.exe]`. By default it looks for `..\Morrowind.Original.exe` next to the repository folder. Exit code 0 means all checks passed, 1 means mismatches. |
| `sig_search.py` | Searches for byte signatures with masks in PE files. | `pip install pefile capstone`<br>`python tools\sig_search.py <exe> "8B 44 24 08 ?? ?? 8B" --all`<br>`python tools\sig_search.py <exe> --dump-va 0x573EBE --len 24` |
| `check_encodings.py` | Checks the project encoding rules: `.cpp/.h/.c` — cp1251 + CRLF, `.md/.ini/.rc/.txt` — UTF-8 without BOM. | `python tools\check_encodings.py [root]`. Exit code 0 means clean, 1 means violations. |
| `scripts\gen_sigs.py` | Generates C++ signature arrays and table rows for the address list built into the script. | `python tools\scripts\gen_sigs.py <Morrowind.exe> [--out <file>]` |
| `scripts\verify_sigs.py` | Checks array/table consistency in `src\mw_layout.cpp`; for each supplied exe it selects the matching table (`BLOODMOON`, `TRIBUNAL`, `TRIBUNAL14`) and compares the bytes. Exit code 1 means source inconsistency or no table matched the exe. | `python tools\scripts\verify_sigs.py [original.exe] [patched.exe]` |

See the docstring in `sig_search.py` for all options and the signature format.
`gen_sigs.py` uses the fixed 25-address list of the 1.6.1820 layout; the exe and
output file are command-line arguments.
`verify_layout.py` reads `src\mw_layout.cpp` relative to the repository root; the
game executable itself is not part of the repository.

### Test hosts and programs

The C++ sources in `tools\` are built with MSVC (x86) from the **x86 Native
Tools Command Prompt for VS 2022**. They are standalone console programs and are
not part of the CMake DLL build.

| File | Purpose | Build and run |
|---|---|---|
| `test_ordinals.cpp` | Checks exported ordinals 1–5 of `text.dll` and basic calls. | `cl /nologo test_ordinals.cpp`<br>`test_ordinals.exe <text.dll> <ours\|1c>`<br>`celldata.bin` and `topdata.bin` must be in the current directory. |
| `he_load_host.cpp` | Loads a test build of `text.dll` (`ANGEL_TEST_BUILD`), waits, then unloads cleanly. `exit` mode mimics the game shutdown via `ExitProcess`. | `cl /nologo he_load_host.cpp`<br>`he_load_host.exe <text.dll> [seconds\|exit]` |
| `he_crash_host.cpp` | Loads a test build of `text.dll` and deliberately crashes outside `DllMain` to exercise the crash filter (`[Test] CrashNow=1`). | `cl /nologo he_crash_host.cpp`<br>`he_crash_host.exe <text.dll>` |
| `he_audio_host.cpp` | `AudioMonitor` test: loads the DLL, creates a DirectSound buffer, plays a short sound, and unloads the DLL. | `cl /nologo he_audio_host.cpp user32.lib`<br>`he_audio_host.exe <text.dll>` |

The `he_*_host` tools expect a test build of `text.dll` with `ANGEL_TEST_BUILD`
and the relevant `[Test]` keys in `angel.ini` (`ScannerRun=1` for the scanner,
`CrashNow=1` for the crash host). These test modes are not present in a normal
release build. `he_crash_host` intentionally crashes the process.

### Saves

`scripts\save_inspector.py` — a standard-library `.ess` parser: plugin list,
record-type histogram, changed `CELL` count, largest records, and comparison of
several files.

```bat
python tools\scripts\save_inspector.py <file.ess> [<file2.ess> ...]
```

### Backups of original 1C files

`scripts\backup_1c.py` copies the original `Text.dll` files from three stands
(1.2.0722, 1.3.1029, 1.6.1820) into the local `backup\1c-text-dll` directory
and writes a README with SHA-256 hashes there. The stands directory is passed
as an argument and must contain the subfolders `1morrowind_clean`,
`2Morrowind+Tribunal`, and `3Morrowind+BloodMoon`.

```bat
python tools\scripts\backup_1c.py <stands_dir> [--dest <dir>]
```

The copied DLLs are proprietary: they stay local only; `backup/1c-text-dll` is
ignored by git and must not be included in releases.

### Notes

- `text.dll`, `Morrowind.exe`, and `Data Files` are not stored in the repository.
- C++ sources in `tools\` are Windows-1251/CRLF without BOM; Python scripts and
  this README are UTF-8 without BOM. `check_encodings.py` checks these rules.
- The SaveCleaner self-test (`tools\SaveCleanerSelfTest`) is documented in
  [CONTRIBUTING.md](../CONTRIBUTING.md) and [TESTING.md](../TESTING.md).
