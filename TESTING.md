# Testing Text.dll 2025

[Русский](#русский) · [English](#english)

## Русский

CI (`.github/workflows/build.yml`) собирает `text.dll` и `savecleaner_selftest` (compile-check) под Win32 и публикует оба артефакта. Morrowind в GitHub Actions не запускается: CRC, `VerifyBytes`, адреса хуков и запуск SaveCleaner там не проверяются. Совместимость с игрой подтверждается ручным прогоном на реальных установках.

### Стенды

| Код | Игра | EXE |
|---|---|---|
| `M` | Morrowind (1С) | 1.2.0722 |
| `MT` | Morrowind + Tribunal (1С) | 1.3.1029 |
| `MT14` | Morrowind + Tribunal (1С, официальный патч 1.4) | 1.4.1313 |
| `MB` | Morrowind + Bloodmoon (1С) | 1.6.1820 |
| `MTB` | Morrowind + Tribunal + Bloodmoon (1С, полное издание) | 1.6.1820 |
| `MCP/MFR` | MCP-патченный exe, например Fullrest Repack | 1.6.1820 |

### Минимальный чек-лист

Проверяйте на установках, которых касается изменение. Если менялись только документация или чистая логика, достаточно сборки и самотеста.

1. Соберите `text.dll` (Release, Win32) из своей ветки; сделайте бэкап текущей DLL и `angel.ini`.
2. Положите новую DLL в корень игры. Запустите игру.
3. Проверьте `angel.log`: версия определилась, хуки установились, критических ошибок нет. Файл `00_text_dll_error.log` не должен появиться.
4. Выполните в консоли `.version` — должна показаться версия 3.02.3.
5. Проверьте затронутый сценарий: диалоги и перевод, консоль, загрузку/сохранение (F5/F9), телепорт, мониторы, SaveCleaner — то, что менялось в PR.
6. Если менялся SaveCleaner, соберите и запустите самотест: `_build\Release\savecleaner_selftest.exe <save.ess> "<Data Files dir>"`. Успех — `PASS: ... 0 ошибок` (в версии 3.02.3 — 89 проверок). Самотест в CI не запускается (там только сборка): ему нужны настоящий сейв и Data Files.
7. В PR укажите стенды, шаги и результат; при необходимости приложите логи.

### Шаблон записи о ручной проверке

Для каждого прогона заполняйте одну строку; результат можно вставить в описание PR или в запись devlog.

| Версия DLL | Дата | Стенды | Что проверялось | Итог | Ссылка на PR/запись в журнале |
|---|---|---|---|---|---|
| `<версия или SHA>` | `ГГГГ-ММ-ДД` | `M`, `MT`, `MT14`, `MB`, `MTB`, `MCP/MFR` | `<затронутый сценарий>` | `<OK / замечания>` | `<PR или devlog>` |

### История проверок релизов

Шаблон выше — для одного прогона (например, в описании PR); здесь — по одной строке на публичный релиз. Указывайте только фактически проверенное; стенды, которые не проверялись, перечислите в колонке «Не проверялись». Если проверок не было, так и напишите и отметьте все стенды как непроверенные.

| Версия / тег или SHA | Дата | Проверенные стенды и сценарии | Не проверялись | Итог | Ссылка |
|---|---|---|---|---|---|
| `<версия или SHA>` | `ГГГГ-ММ-ДД` | `<например: M — сценарий; MT — сценарий>` | `<непроверенные стенды>` | `<OK / замечания / проверок не было>` | `<PR, devlog или release notes>` |

### Ограничения

- Файлы игры, сейвы, логи и личные заметки в репозиторий не коммитятся (см. `.gitignore`).
- Самотест в CI только собирается; для запуска нужны настоящий сейв и Data Files.
- CI подтверждает только сборку DLL и самотеста; остальное — ручная проверка.

## English

CI (`.github/workflows/build.yml`) builds `text.dll` and `savecleaner_selftest` (compile check) for Win32 and uploads both artifacts. Morrowind is not launched in GitHub Actions: CRC, `VerifyBytes`, hook addresses and running SaveCleaner are not verified there. Game compatibility is confirmed by manual runs on real installations.

### Stands

| Code | Game | EXE |
|---|---|---|
| `M` | Morrowind (1C) | 1.2.0722 |
| `MT` | Morrowind + Tribunal (1C) | 1.3.1029 |
| `MT14` | Morrowind + Tribunal (1C, official patch 1.4) | 1.4.1313 |
| `MB` | Morrowind + Bloodmoon (1C) | 1.6.1820 |
| `MTB` | Morrowind + Tribunal + Bloodmoon (1C, full edition) | 1.6.1820 |
| `MCP/MFR` | MCP-patched exe, e.g. Fullrest Repack | 1.6.1820 |

### Minimal checklist

Test every installation affected by the change. Documentation-only or pure-logic changes need only a build and the self-test.

1. Build `text.dll` (Release, Win32) from your branch; back up the current DLL and `angel.ini`.
2. Place the new DLL in the game root. Launch the game.
3. Check `angel.log`: the version is detected, hooks are installed, no critical errors. `00_text_dll_error.log` must not appear.
4. Run `.version` in the console — it should report version 3.02.3.
5. Test the affected scenario: dialogues and localization, console, save/load (F5/F9), teleport, monitors, SaveCleaner — whatever the PR changes.
6. If SaveCleaner changed, build and run the self-test: `_build\Release\savecleaner_selftest.exe <save.ess> "<Data Files dir>"`. Success is `PASS: ... 0 errors` (89 checks in version 3.02.3). The self-test is not run in CI (it is only built there): it needs a real save and Data Files.
7. In the PR, state the stands, steps and results; attach logs when needed.

### Manual verification record template

Use one row per test run; paste the result into the PR description or a devlog entry.

| DLL version | Date | Stands | What was tested | Result | PR/devlog link |
|---|---|---|---|---|---|
| `<version or SHA>` | `YYYY-MM-DD` | `M`, `MT`, `MT14`, `MB`, `MTB`, `MCP/MFR` | `<affected scenario>` | `<OK / notes>` | `<PR or devlog>` |

### Release verification history

The template above is for one test run (for example, in a PR); use this table for one row per public release. Record only what was actually tested; list untested stands in the "Not tested" column. If no verification was performed, say so explicitly and mark all stands as not tested.

| Version / tag or SHA | Date | Stands and scenarios tested | Not tested | Result | Link |
|---|---|---|---|---|---|
| `<version or SHA>` | `YYYY-MM-DD` | `<e.g.: M — scenario; MT — scenario>` | `<untested stands>` | `<OK / notes / no verification performed>` | `<PR, devlog or release notes>` |

### Limitations

- Game files, saves, logs and personal notes are never committed (see `.gitignore`).
- The self-test is only built in CI; running it needs a real save and Data Files.
- CI confirms only that the DLL and the self-test build; everything else is manual verification.
