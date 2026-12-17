# Contributing to Text.dll 2025

[Русский](#русский) · [English](#english)

## Русский

Спасибо, что хотите помочь проекту! Text.dll 2025 — неофициальный апдейт
`text.dll` для русских изданий Morrowind, основанный на открытой реализации
[angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll) (GPL-2.0).

### Перед началом

- Прочитайте [README.md](README.md) и журнал разработки — [docs/devlog.md](docs/devlog.md)
  (основная, русская версия) или его [английский перевод](docs/devlog_en.md). В devlog
  описано, зачем появилась та или иная система и какие компромиссы уже приняты.
- Посмотрите существующие issues и обсуждения. Крупные изменения (новые хуки,
  форматы файлов, переработка SaveCleaner) лучше сначала обсудить в issue.
- Небольшие исправления (опечатки, документация, очевидные баги) можно присылать
  сразу pull request'ом.

### Требования

- Windows.
- Visual Studio 2022 с workload **Desktop development with C++** (MSVC v143) и
  Windows SDK (актуально 10.0.26100; подойдёт и более старый из установленных).
- **CMake 3.31.x**. CMake 4.x не подходит: `CMakeLists.txt` объявляет
  `cmake_minimum_required(VERSION 2.8)`, и CMake 4 отказывается такой проект
  конфигурировать. Именно CMake 3.31.6 + VS 2022 используется в GitHub Actions.
- Сборка идёт только под **Win32 (x86)**, как и сам `Morrowind.exe`.
- Интернет для сборки не нужен: d3d8 и MinHook уже лежат в `libs\`.

### Сборка

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --parallel
```

Результат — `_build\Release\text.dll`.

CI (`.github/workflows/build.yml`) на `windows-2022` повторяет эти же команды.
Pull request должен проходить CI. SHA сборки может отличаться от релизной —
это нормально: в DLL попадают пути `__FILE__`.

CI собирает `text.dll` и цель `savecleaner_selftest` (compile-check), но не
запускает Morrowind и самотест: хуки, CRC и SaveCleaner там не проверяются.
Изменения поведения нужно проверять вручную на реальных установках (M, MT,
MT14, MB, MTB; при необходимости MFR/MCP) — см. [TESTING.md](TESTING.md).

Если меняешь структуру репозитория, отслеживаемость файлов или состав CI —
проверь комментарии в `CMakeLists.txt`, `.gitignore` и рядом с изменёнными
участками: не утверждают ли они то, что больше не верно.

Перед коммитом полезно прогнать по диффу grep на «красные фразы» — `вне git`,
`not in git`, `not tracked`, `не отслеживается`, `in .gitignore`, `tracked in git`:
они часто означают устаревший комментарий.

#### Самотест SaveCleaner

Исходники самотеста лежат в `tools\SaveCleanerSelfTest`. CI собирает цель
`savecleaner_selftest` как compile-check и выгружает `savecleaner_selftest.exe`,
но не запускает её: нужны настоящий `.ess` и `Data Files` с реальными мастерами.
Сборка и запуск:

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --target savecleaner_selftest
_build\Release\savecleaner_selftest.exe <save.ess> "<Data Files dir>"
```

Самотест работает на мутированной копии сейва и не изменяет исходный файл.
В полном клоне папка `tools\SaveCleanerSelfTest` есть всегда. Если в вашем
checkout её нет (например, копия неполная), цель при конфигурации пропускается —
`text.dll` при этом собирается как обычно.

### Кодировки и стиль кода

- Файлы `src\*.cpp`, `src\*.h`, `include\*.cpp`, `include\*.h`,
  `tools\SaveCleanerSelfTest\main.cpp`, `tools\SaveCleanerSelfTest\stub_include\stdafx.h`,
  `tools\test_ordinals.cpp`, `tools\he_audio_host.cpp`, `tools\he_crash_host.cpp`,
  `tools\he_load_host.cpp` хранятся в **Windows-1251**. Не пересохраняйте их
  в UTF-8 и не конвертируйте целиком.
- `CMakeLists.txt`, `morr_text_dll.rc`, `angel.ini`, `README.md`,
  `CONTRIBUTING.md`, [TESTING.md](TESTING.md), `docs\devlog_en_src\*`,
  `tools\README.md`, Python-скрипты в `tools\`, release-тексты — **UTF-8 без BOM**.
  Для `angel.ini` это принципиально: BOM ломает чтение секций через
  `GetPrivateProfile*`. Самого `angel.ini` в исходном репозитории нет — он
  лежит только в релизном архиве.
- Держитесь стиля соседнего кода и делайте минимальные диффы: не
  переформатируйте файлы, которые не меняли по смыслу.
- Новые внешние зависимости и изменения в хуках движка лучше сначала обсудить.
- Весь новый код должен быть совместим с **GPL-2.0** (как и проект). Не
  добавляйте код с несовместимой лицензией и сохраняйте копирайты в
  унаследованных файлах.

### Инструменты

Утилиты для локальной проверки и стендов лежат в `tools\`; описание, требования
и команды запуска — в [tools/README.md](tools/README.md). Для Python-утилит нужен
Python 3; `sig_search.py` дополнительно требует `pefile` (`capstone` — только для
`--disasm`). Самотест SaveCleaner описан выше.

### Журнал разработки

- [docs/devlog.md](docs/devlog.md) — основная русская версия;
  [docs/devlog_en.md](docs/devlog_en.md) — английский перевод. Английский файл
  собирается из `docs/devlog_en_src\` (`front.md` и `part_00.md`…`part_10.md`).
- После правки английских частей пересоберите документ:
  `python docs/devlog_en_src/assemble.py`. Проверка, что он не отстал от
  исходников: `python docs/devlog_en_src/assemble.py --check`.
- Проверка TOC, якорей, локальных ссылок и структуры RU/EN:
  `python docs/devlog_en_src/check_devlog.py`. Обе проверки запускает CI
  (job `Devlog consistency`).
- При правке русского `docs/devlog.md` обновите соответствующие части
  английского перевода (`part_*.md` или `front.md`) и пересоберите
  `docs/devlog_en.md`.

### Issues

- Баг — через шаблон **Bug report**: укажите версию Text.dll, версию игры
  (`M`/`MT`/`MT14`/`MB`/`MTB`, при необходимости MCP/MFR), локализацию,
  шаги воспроизведения и приложите логи (`angel.log`, `00_text_dll_error.log`,
  `Warnings.txt`, EventStream), если они есть. По возможности приложите сейв.
- Идея — через шаблон **Feature request**: опишите задачу и контекст, а не
  только способ реализации.

### Pull requests

- Создайте отдельную ветку и добавьте в коммит только нужные файлы —
  проверяйте `git status` и используйте явный `git add <файл>`. В репозиторий
  не должны попадать `_build\`, сейвы, файлы игры, логи и личные заметки.
- Опишите, что и зачем изменено. Если менялось поведение DLL, укажите, на каких
  стендах из [TESTING.md](TESTING.md) проверяли, что делали и что получили
  (сборка и самотест тоже считаются проверкой).
- Если изменилось поведение — обновите README.md и, при необходимости,
  docs/devlog.md. При правке журнала обновите английский перевод и его
  исходники (см. раздел «Журнал разработки»).
- Один pull request — одна логическая задача. Коммиты в стиле Conventional
  Commits приветствуются (`fix: ...`, `docs: ...`, `ci: ...`).

### Релизы

- Перед публикацией релиза обновите запись о нём в разделе «История проверок релизов» в [TESTING.md](TESTING.md): версия/тег или SHA, дата, фактически проверенные и непроверенные стенды и сценарии, итог и ссылка. Если проверок не было — прямо укажите это.

## English

Thanks for helping the project! Text.dll 2025 is an unofficial update of
`text.dll` for Russian editions of Morrowind, based on the original open-source
[angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll) (GPL-2.0).

### Before you start

- Read [README.md](README.md) and the development log — [docs/devlog.md](docs/devlog.md)
  (Russian, the primary version) or its [English translation](docs/devlog_en.md). The
  devlog explains why each subsystem exists and which trade-offs were already made.
- Check the existing issues. For large changes (new hooks, file formats,
  SaveCleaner refactoring) please open an issue first.
- Small fixes (typos, documentation, obvious bugs) are welcome as a pull
  request right away.

### Requirements

- Windows.
- Visual Studio 2022 with the **Desktop development with C++** workload
  (MSVC v143) and Windows SDK (10.0.26100 is what CI uses; older installed
  versions are fine).
- **CMake 3.31.x**. CMake 4.x is not supported: `CMakeLists.txt` declares
  `cmake_minimum_required(VERSION 2.8)`, which CMake 4 refuses to configure.
  CI uses CMake 3.31.6 + VS 2022.
- **Win32 (x86) only**, matching `Morrowind.exe`.
- No internet is needed for the build: d3d8 and MinHook ship in `libs\`.

### Building

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --parallel
```

Output: `_build\Release\text.dll`.

CI (`.github/workflows/build.yml`) runs the same commands on `windows-2022`.
Pull requests must keep CI green. A different DLL SHA is normal — `__FILE__`
paths are embedded into the binary.

CI builds `text.dll` and the `savecleaner_selftest` target (compile check), but
does not launch Morrowind or the self-test: hooks/CRC and SaveCleaner are not
verified there. Behavior changes must be tested manually on real installations
(M, MT, MT14, MB, MTB; plus MFR/MCP when relevant) — see [TESTING.md](TESTING.md).

If you change repository structure, file tracking, or CI composition, check the
comments in `CMakeLists.txt`, `.gitignore`, and near the modified areas: do they
still claim something that is no longer true?

Before committing, it is useful to grep the diff for "red flag" phrases — `not in git`,
`not tracked`, `in .gitignore`, `tracked in git`, `вне git`, `не отслеживается`:
they often indicate a stale comment.

#### SaveCleaner self-test

The self-test sources live in `tools\SaveCleanerSelfTest`. CI builds the
`savecleaner_selftest` target as a compile check and uploads
`savecleaner_selftest.exe`, but does not run it: it needs a real `.ess` and
`Data Files` with real masters. Build and run:

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --target savecleaner_selftest
_build\Release\savecleaner_selftest.exe <save.ess> "<Data Files dir>"
```

The self-test mutates a copy of the save and leaves the original file intact.
The `tools\SaveCleanerSelfTest` folder is always present in a full clone. If your
checkout lacks it (for example, an incomplete copy), the target is skipped
during configuration and `text.dll` still builds normally.

### Encodings and code style

- Files under `src\*.cpp`, `src\*.h`, `include\*.cpp`, `include\*.h`,
  `tools\SaveCleanerSelfTest\main.cpp`, `tools\SaveCleanerSelfTest\stub_include\stdafx.h`,
  `tools\test_ordinals.cpp`, `tools\he_audio_host.cpp`, `tools\he_crash_host.cpp`,
  `tools\he_load_host.cpp` are stored in **Windows-1251**. Do not re-save them as
  UTF-8 or convert whole files.
- `CMakeLists.txt`, `morr_text_dll.rc`, `angel.ini`, `README.md`,
  `CONTRIBUTING.md`, [TESTING.md](TESTING.md), `docs\devlog_en_src\*`,
  `tools\README.md`, Python scripts under `tools\`, and
  release texts are **UTF-8 without BOM**. For `angel.ini` this matters: a BOM breaks section
  parsing via `GetPrivateProfile*`. The `angel.ini` file itself is not in the
  source repository — it ships only in the release archive.
- Follow the style of the surrounding code and keep diffs minimal: do not
  reformat unrelated files.
- Discuss new external dependencies and engine-hook changes first.
- All new code must be compatible with **GPL-2.0** (same as the project). Do not
  add code under an incompatible license and preserve copyright notices in
  inherited files.

### Tools

Local verification utilities and test hosts live in `tools\`; see
[tools/README.md](tools/README.md) for descriptions, requirements, and commands.
The Python utilities require Python 3; `sig_search.py` additionally requires
`pefile` (`capstone` only for `--disasm`). The SaveCleaner self-test is described above.

### Development log

- [docs/devlog.md](docs/devlog.md) is the primary Russian version;
  [docs/devlog_en.md](docs/devlog_en.md) is the English translation. The English
  file is assembled from `docs/devlog_en_src\` (`front.md` and
  `part_00.md`…`part_10.md`).
- After editing the English parts, regenerate the document:
  `python docs/devlog_en_src/assemble.py`. To verify that it has not fallen
  behind its sources, run `python docs/devlog_en_src/assemble.py --check`.
- Check the TOC, anchors, local links, and RU/EN structure:
  `python docs/devlog_en_src/check_devlog.py`. CI runs both checks in the
  `Devlog consistency` job.
- When editing the Russian `docs/devlog.md`, update the matching English parts
  (`part_*.md` or `front.md`) and regenerate `docs/devlog_en.md`.

### Issues

- Bugs — use the **Bug report** template: text.dll version, game version
  (`M`/`MT`/`MT14`/`MB`/`MTB`, plus MCP/MFR if applicable), localization,
  reproduction steps, and logs (`angel.log`, `00_text_dll_error.log`,
  `Warnings.txt`, EventStream) if available. Attach a save when possible.
- Ideas — use the **Feature request** template: describe the problem and
  context, not just an implementation.

### Pull requests

- Work on a separate branch and commit only intended files — check
  `git status` and use explicit `git add <file>`. Never commit `_build\`,
  saves, game files, logs, or personal notes.
- Explain what changed and why. If DLL behavior changed, state which stands from
  [TESTING.md](TESTING.md) you tested, what you did and what you saw (build and
  self-test also count as verification).
- If behavior changes, update README.md and docs/devlog.md as needed; when editing the
  log, also update the English translation and its sources (see "Development log").
- One pull request — one logical change. Conventional Commits are welcome
  (`fix: ...`, `docs: ...`, `ci: ...`).

### Releases

- Before publishing a release, update its entry in the "Release verification history" section of [TESTING.md](TESTING.md): version/tag or SHA, date, stands and scenarios actually tested and not tested, result, and a link. If no verification was performed, say so explicitly.
