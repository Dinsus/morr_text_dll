# Text.dll 2025

[![Build](https://github.com/Dinsus/morr_text_dll/actions/workflows/build.yml/badge.svg)](https://github.com/Dinsus/morr_text_dll/actions/workflows/build.yml)

**Современный неофициальный апдейт `text.dll` для русских версий The Elder Scrolls III: Morrowind (локализация 1С/Акелла).**

Проект основан на открытой реализации [angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll) (Angel Death, 2004–2005) и с 2025 года развивается как **Text.dll 2025**: поддержка всех русских изданий игры, «Глубинный Сканер» (HealthEngine), очиститель сейвов SaveCleaner, диагностика и исправления движковых хуков.

[Русский](#русский) · [English](#english) · [Devlog](docs/devlog.md) · [Devlog EN](docs/devlog_en.md)

---

## Русский

### Поддерживаемые версии

Версия игры определяется автоматически по CRC `Morrowind.exe`. Поддерживаются только русские версии от 1С (локализация 1С/Акелла); exe с Morrowind Code Patch (MCP) поддерживается только для версии MTB (1.6.1820).

| Код в `angel.ini` | Игра | EXE |
|---|---|---|
| `M` | Morrowind (чистая, 1С) | 1.2.0722 |
| `MT` | Morrowind + Tribunal (1С) | 1.3.1029 |
| `MT14` | Morrowind + Tribunal (1С, официальный патч 1.4) | 1.4.1313 |
| `MB` | Morrowind + Bloodmoon (1С) | 1.6.1820 |
| `MTB` | Morrowind + Tribunal + Bloodmoon (1С, полное издание) | 1.6.1820 |
| `+ MCP` | версия MTB (1С) + Morrowind Code Patch | — |

### Возможности

- **Глубинный Сканер (HealthEngine3):** мониторы файловой системы, памяти, графики (D3D8), звука (DirectSound), моделей (`.nif`), текстур (`.dds`), скриптов (VM), физики, коллизий предметов, загрузки клеток, сохранений/загрузок, отпечатка MGE XE; анализаторы конфликтов модов, шаблонов и корреляций; CrashDumpSystem; поток событий EventStream.
- **SaveCleaner v1.1:** чистка сейвов прямо в игре — битые удаления, осиротевшие контейнеры, мусор удалённых модов, дубли списков уровней, а также **Rematch** — починка ссылок при смене порядка модов.
- **HeapHygiene, SaveInspector, Watchdog:** гигиена куч после загрузки, инспектор состава сейва и сторож памяти с внутриигровым предупреждением.
- **Диалоги и переводы:** совместимость с русской 1С-локализацией, загрузка `.cel`/`.top`/`.mrk`, `.top`-словари для чистой M.
- **NoCD и ролики:** запуск без диска и пропуск роликов с CD; `binkw32.dll` 1.8s для HD-роликов.
- **Настройка в `angel.ini`:** все ключи описаны в `what_it_do RU-EN.txt`.

### Видео

[Видео-демонстрация: как HealthEngine высвобождает память](https://www.youtube.com/watch?v=dLu1yDvJW-g)

### Установка

1. Скачайте `text_dll_3.02.3.zip` со страницы [Releases](https://github.com/Dinsus/morr_text_dll/releases).
2. Распакуйте и положите файлы в **корень игры** (папка с `Morrowind.exe`):
   - `text.dll`, `angel.ini`, `binkw32.dll` (1.8s — заменить прежнюю 1.5a);
   - для чистой **M (1.2.0722)** — ещё `topdata.bin` и `celldata.bin`; для MT/MT14/MB/MTB они не нужны;
   - остальные `*.txt` — справка (можно положить куда угодно).
3. Настройка — в `angel.ini`; подробное описание каждого ключа — в `what_it_do RU-EN.txt`. Полная тишина в логах — `Logging=0` в секции `[General]`.

### Исходники и релизный архив

| Где | Что лежит |
|---|---|
| Git-репозиторий | исходники (`src\`, `include\`, `libs\`), `CMakeLists.txt`, документация (`README.md`, `CONTRIBUTING.md`, `TESTING.md`, `docs\`) и скрипты проверки |
| Релизный архив (Releases) | готовый `text.dll`, `angel.ini`, `binkw32.dll`, `topdata.bin`, `celldata.bin`, `what_it_do RU-EN.txt`, `readme_*`, `versions_*`, `HealthEngineSystem_*`, `SaveCleaner_*` |
| `Data Files` игры | словари `.cel`, `.top`, `.mrk` — файлы игры, в репозиторий и релизный архив не входят |

Бинарники (`text.dll`, `binkw32.dll`, `topdata.bin`, `celldata.bin`) и словари в git не добавляются. `angel.ini` берётся из релизного архива; описание его ключей — в `what_it_do RU-EN.txt` оттуда же.

### Сборка из исходников

Инструкция — в [ReadMe.txt](ReadMe.txt). Коротко: Visual Studio 2022 (C++), Windows SDK и CMake; платформа **Win32**; интернет не нужен — d3d8 и MinHook лежат в `libs\`.

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --parallel
```

Готовый файл: `_build\Release\text.dll` (версия 3.02.3).

CI (`.github/workflows/build.yml`) собирает `text.dll` и `savecleaner_selftest` (compile-check), но не запускает игру и самотест. Отдельная задача CI `Devlog consistency` проверяет, что `docs/devlog_en.md` совпадает с исходниками в `docs/devlog_en_src\`, а TOC, якоря, ссылки и структура RU/EN согласованы. Рантайм-проверка (CRC, `VerifyBytes`, хуки, SaveCleaner) выполняется вручную на реальных установках — M, MT, MT14, MB, MTB и при необходимости MFR/MCP; порядок и чек-лист — в [TESTING.md](TESTING.md).

### Структура репозитория

- `src\` — исходный код, `include\` — заголовки, `libs\` — d3d8 и MinHook
- `CMakeLists.txt`, `morr_text_dll.def`, `morr_text_dll.rc` — сборка DLL
- `ReadMe.txt` — инструкция по сборке, `LICENSE.txt` — GPL-2.0, `AUTHORS.md` — авторы
- `CONTRIBUTING.md` — правила участия, [TESTING.md](TESTING.md) — ручная проверка и матрица стендов
- Самотест SaveCleaner (`tools\SaveCleanerSelfTest`) лежит в репозитории; CI собирает цель `savecleaner_selftest`, а для запуска нужны настоящий сейв и `Data Files`
- `tools\README.md` — служебные утилиты разработчика: сверка раскладок, поиск сигнатур, контроль кодировок и стенды тестовой сборки
- `docs\devlog.md` и `docs\devlog_en.md` — журнал разработки (RU — основной, EN — перевод); исходники английской версии и скрипты проверки — в `docs\devlog_en_src\`

### Ссылки

- [Тема на Fullrest: Text.dll 2025](https://www.fullrest.ru/forum/topic/43879-textdll-2025-moj-neofficialnyj-apdejt-na-sovremennyj-lad/)
- [Оригинальный проект angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll)
- [Releases — архивы text.dll и исходников](https://github.com/Dinsus/morr_text_dll/releases)
- [Журнал разработки (devlog)](docs/devlog.md) — история проекта: 15 глав и приложения
- [Development log (English)](docs/devlog_en.md) — английская версия журнала разработки
- [AUTHORS.md — авторы](AUTHORS.md)

### Лицензия

**GPL-2.0** — как у оригинала. Отдельные унаследованные файлы (Copyright (C) 2004–2005 Angel Death: `src\0AngelOriginalPatches\0DialogSystem\DictStr.cpp`, `Topic.cpp`) распространяются по GPL-2.0-or-later.

См. также [AUTHORS.md](AUTHORS.md) — авторы и участники проекта.

---

## English

**A modern unofficial update of `text.dll` for the Russian versions of The Elder Scrolls III: Morrowind (1C/Akella localization).**

Based on the original open-source [angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll) (Angel Death, 2004–2005), **Text.dll 2025** has been developed since 2025: support for every Russian edition, the Deep Scanner (HealthEngine), the SaveCleaner save-file cleaner, diagnostics and engine-hook fixes.

### Supported versions

The game version is detected automatically from the CRC of `Morrowind.exe`. Only Russian 1C versions are supported (1C/Akella localization); an MCP-patched exe is supported only for the MTB version (1.6.1820).

| Code in `angel.ini` | Game | EXE |
|---|---|---|
| `M` | Morrowind (1C) | 1.2.0722 |
| `MT` | Morrowind + Tribunal (1C) | 1.3.1029 |
| `MT14` | Morrowind + Tribunal (1C, official patch 1.4) | 1.4.1313 |
| `MB` | Morrowind + Bloodmoon (1C) | 1.6.1820 |
| `MTB` | Morrowind + Tribunal + Bloodmoon (1C, full edition) | 1.6.1820 |
| `+ MCP` | MTB version (1C) + Morrowind Code Patch | — |

### Features

- **Deep Scanner (HealthEngine3):** monitors for the file system, memory, graphics (D3D8), audio (DirectSound), models (`.nif`), textures (`.dds`), scripts (VM), physics, object collisions, cell loading, saves/loads and the MGE XE footprint; mod-conflict, pattern and correlation analyzers; CrashDumpSystem; EventStream.
- **SaveCleaner v1.1:** in-game save cleaning — bad deletes, orphan contents, debris records, overriding leveled lists, plus **Rematch** (relinks references after mod order changes).
- **HeapHygiene, SaveInspector, Watchdog:** post-load heap hygiene, save-composition inspector and memory watchdog with an in-game warning.
- **Dialogue and localization:** compatible with the Russian 1C localization, loads `.cel`/`.top`/`.mrk`, includes `.top` dictionaries for plain M.
- **NoCD and movies:** disc-free launch and skipping CD movies; `binkw32.dll` 1.8s for HD movies.
- **Configured via `angel.ini`:** every key is documented in `what_it_do RU-EN.txt`.

### Video

[Video demo: how HealthEngine frees memory](https://www.youtube.com/watch?v=dLu1yDvJW-g)

### Installation

1. Download `text_dll_3.02.3.zip` from the [Releases](https://github.com/Dinsus/morr_text_dll/releases) page.
2. Unpack and put the files into the **game root** (the folder with `Morrowind.exe`):
   - `text.dll`, `angel.ini`, `binkw32.dll` (1.8s — replace the old 1.5a);
   - plain **M (1.2.0722)** also needs `topdata.bin` and `celldata.bin`; MT/MT14/MB/MTB do not;
   - the remaining `*.txt` files are documentation (any location will do).
3. Configure in `angel.ini`; every key is documented in `what_it_do RU-EN.txt`. Full log silence: `Logging=0` under `[General]`.

### Source repo vs release archive

| Where | What lives there |
|---|---|
| Git repository | source code (`src\`, `include\`, `libs\`), `CMakeLists.txt`, documentation (`README.md`, `CONTRIBUTING.md`, `TESTING.md`, `docs\`) and check scripts |
| Release archive (Releases) | prebuilt `text.dll`, `angel.ini`, `binkw32.dll`, `topdata.bin`, `celldata.bin`, `what_it_do RU-EN.txt`, `readme_*`, `versions_*`, `HealthEngineSystem_*`, `SaveCleaner_*` |
| Game `Data Files` | `.cel`, `.top`, `.mrk` dictionaries — game files, not in the repository or the release archive |

Binaries (`text.dll`, `binkw32.dll`, `topdata.bin`, `celldata.bin`) and dictionaries are not added to git. `angel.ini` comes from the release archive; its key reference is `what_it_do RU-EN.txt` from the same archive.

### Building from source

See [ReadMe.txt](ReadMe.txt). In short: Visual Studio 2022 (C++), Windows SDK and CMake; **Win32** only; no internet needed — d3d8 and MinHook ship in `libs\`.

```bat
cmake -S . -B _build -G "Visual Studio 17 2022" -A Win32
cmake --build _build --config Release --parallel
```

Output: `_build\Release\text.dll` (version 3.02.3).

CI (`.github/workflows/build.yml`) builds `text.dll` and the `savecleaner_selftest` target (compile check), but does not launch the game or the self-test. A separate `Devlog consistency` job verifies that `docs/devlog_en.md` matches its sources in `docs/devlog_en_src\` and that the TOC, anchors, links, and RU/EN structure are consistent. Runtime verification (CRC, `VerifyBytes`, hooks, SaveCleaner) is done manually on real installations — M, MT, MT14, MB, MTB and, when relevant, MFR/MCP; see [TESTING.md](TESTING.md) for the checklist.

### Repository layout

- `src\` — sources, `include\` — headers, `libs\` — d3d8 and MinHook
- `CMakeLists.txt`, `morr_text_dll.def`, `morr_text_dll.rc` — DLL build files
- `ReadMe.txt` — build instructions, `LICENSE.txt` — GPL-2.0, `AUTHORS.md` — authors
- `CONTRIBUTING.md` — contribution rules, [TESTING.md](TESTING.md) — manual testing and stands matrix
- The SaveCleaner self-test (`tools\SaveCleanerSelfTest`) lives in the repository; CI builds the `savecleaner_selftest` target, while running it needs a real save and `Data Files`
- `tools\README.md` — developer utilities: layout verification, signature search, encoding checks, and test-build hosts
- `docs\devlog.md` and `docs\devlog_en.md` — the development log (Russian is primary, English is a translation); the English sources and check scripts live in `docs\devlog_en_src\`

### Links

- [Fullrest thread: Text.dll 2025 (Russian)](https://www.fullrest.ru/forum/topic/43879-textdll-2025-moj-neofficialnyj-apdejt-na-sovremennyj-lad/)
- [Original project angeld29/morr_text_dll](https://github.com/angeld29/morr_text_dll)
- [Releases — text.dll and source archives](https://github.com/Dinsus/morr_text_dll/releases)
- [Development log (devlog)](docs/devlog_en.md) — project history: 15 chapters and appendices
- [Development log in Russian](docs/devlog.md) — Russian original of the development log
- [AUTHORS.md — authors](AUTHORS.md)

### License

**GPL-2.0** — same as the original. Individual inherited files (Copyright (C) 2004–2005 Angel Death: `src\0AngelOriginalPatches\0DialogSystem\DictStr.cpp`, `Topic.cpp`) are licensed under GPL-2.0-or-later.

See also [AUTHORS.md](AUTHORS.md) — the authors and contributors.
