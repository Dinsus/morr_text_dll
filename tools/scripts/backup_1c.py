#!/usr/bin/env python3
"""Скопировать оригинальные Text.dll от 1С в локальный backup и создать README.

Запуск:
    python tools/scripts/backup_1c.py <каталог_стендов> [--dest <каталог>]

<каталог_стендов> должен содержать подпапки 1morrowind_clean,
2Morrowind+Tribunal и 3Morrowind+BloodMoon. Скопированные DLL проприетарные:
они остаются только локально в backup/1c-text-dll (игнорируется git) и не
должны попадать в публичный репозиторий или релизы.
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_DEST = REPO / "backup" / "1c-text-dll"

STANDS = [
    ("morrowind_1.2.0722", "1morrowind_clean", "Morrowind.exe", "1.2.0722", "1.2.0722 (ваниль)"),
    ("tribunal_1.3.1029", "2Morrowind+Tribunal", "Morrowind.exe", "1.3.1029", "1.3.1029 (Tribunal)"),
    ("bloodmoon_1.6.1820", "3Morrowind+BloodMoon", "Morrowind.exe", "1.6.1820", "1.6.1820 (Bloodmoon)"),
]


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Скопировать оригинальные Text.dll от 1С в локальный backup и создать README."
    )
    parser.add_argument("stands_dir", type=Path, help="каталог со стендами Morrowind")
    parser.add_argument("--dest", type=Path, default=DEFAULT_DEST,
                        help="каталог для копий (по умолчанию backup/1c-text-dll в корне репозитория)")
    args = parser.parse_args()

    rows = []
    for folder, srcdir, exename, ver, desc in STANDS:
        dll = args.stands_dir / srcdir / "Text.dll"
        exe = args.stands_dir / srcdir / exename
        if not dll.is_file():
            parser.error(f"не найден {dll}")
        if not exe.is_file():
            parser.error(f"не найден {exe}")
        data = dll.read_bytes()
        outdir = args.dest / folder
        outdir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(dll, outdir / "Text.dll")
        rows.append({
            "folder": folder,
            "srcdir": srcdir,
            "ver": ver,
            "desc": desc,
            "size": len(data),
            "sha": hashlib.sha256(data).hexdigest(),
            "exe_sha": sha256(exe),
        })

    table_rows = "\n".join(
        f"| `{r['folder']}/Text.dll` | {r['desc']} | {r['size']} | `{r['sha']}` | `{r['srcdir']}\\Text.dll` |"
        for r in rows
    )
    exe_lines = "\n".join(f"- {r['ver']}: `{r['exe_sha']}`" for r in rows)

    readme = f"""# Оригинальные `Text.dll` от «1С» — архив-эталон

Здесь лежат **нетронутые** копии `Text.dll`, которые шли с
российской локализацией «Морровинда» от «1С»/«Акеллы» (2002–2003). Это не
наша сборка и не часть исходников: файлы сохранены как **референс**, чтобы
сверять поведение и извлекать из них раскладки адресов `Morrowind.exe`.
Копии лежат локально: каталог `backup/` исключён из git.

## Что внутри

| Папка | Версия игры | Размер | SHA-256 | Откуда скопировано |
|---|---|---|---|---|
{table_rows}

SHA-256 соответствующих `Morrowind.exe` (проверка «тот самый exe»):

{exe_lines}

## Зачем они нужны

1. **Эталон раскладки.** `Text.dll` от 1С содержит таблицу патчей вида
   `{{ DWORD opcode; DWORD address; DWORD stub; DWORD length; DWORD kind; }}`
   (20 байт на запись). По ней видно, какие именно адреса в `Morrowind.exe`
   правит официальная локализация — это проверка наших собственных таблиц.
2. **Сверка функций.** Наш код (`text_dll-master-neural-revision`) — это
   независимая реализация того же поведения. Если русские диалоги/топики
   работают у 1С и не работают у нас на той же версии exe — расхождение
   ищется сравнением с этим файлом.
3. **Дизассемблирование.** Файлы можно открывать в IDA Pro (imagebase
   `0x10000000`) и смотреть, как 1С обходила те или иные места движка.

## Что уже извлечено

`bloodmoon_1.6.1820/Text.dll` (версия 2.050) — таблица из 9 хуков, полностью
совпадает с нашей таблицей сигнатур Bloodmoon:

| # | Смещение в DLL | Адрес в exe | Длина | Что это |
|---|---|---|---|---|
| 1 | `0x9374` | `0x0057C6DE` | 5 | `DictStr` (строки интерфейса) |
| 2 | `0x9388` | `0x006194B1` | 6 | `travel_printf` (форматные строки) |
| 3 | `0x939C` | `0x005D783C` | 6 | `alphavit_prn` №1 (сортировка) |
| 4 | `0x93B0` | `0x005D798E` | 6 | `alphavit_prn` №2 |
| 5 | `0x93C4` | `0x005D75A8` | 6 | `alphavit_cmp` |
| 6 | `0x93D8` | `0x0040B872` | 27 | `checktopic` (разбор топика) |
| 7 | `0x93EC` | `0x00432561` | 5 | `QuestsParse` |
| 8 | `0x9400` | `0x004B1FF5` | 5 | `mark_topic` |
| 9 | `0x9414` | `0x0064B319` | 5 | `EnterChar` |

`tribunal_1.3.1029/Text.dll` (версия 2.050) — таблица из 8 хуков **под
exe 1.3.1029**, а не под тот, на который рассчитан наш `Version=MT`:

| # | Смещение в DLL | Адрес в exe 1.3.1029 | Длина | Что это |
|---|---|---|---|---|
| 1 | `0x9374` | `0x00573EBE` | 5 | `DictStr` |
| 2 | `0x9388` | `0x00610976` | 6 | `travel_printf` |
| 3 | `0x939C` | `0x005CF06C` | 6 | `alphavit_prn` №1 |
| 4 | `0x93B0` | `0x005CF1BE` | 6 | `alphavit_prn` №2 |
| 5 | `0x93C4` | `0x005CEDD8` | 6 | `alphavit_cmp` |
| 6 | `0x93D8` | `0x0040B892` | 27 | `checktopic` |
| 7 | `0x93EC` | `0x00431D31` | 5 | `QuestsParse` |
| 8 | `0x9400` | `0x004AD6E3` | 5 | `mark_topic` |

Плюс правка журнала: `journal_parse = 0x004AE380` (байты `74 04 3C 23 75 01`),
патчи по смещениям `+0`, `+4`, `+0x21`, `+0x26`.

`morrowind_1.2.0722/Text.dll` — другой файл (без версии в ресурсах, 19.08.2002),
таблицы 20-байтовых записей в нём **нет**. Ванильный `Morrowind.exe`
(1.2.0722) нашей DLL не поддерживается по дизайну (`Version=M` → отказ).

## Правовой статус

Файлы — проприетарные бинарники «1С»/«Акеллы». Они лежат здесь **только как
локальный референс** для исследования совместимости: не компилируются, не
входят в `text.dll`, не должны попадать в релизы и публичные репозитории.

## Как перепроверить

```powershell
Get-FileHash backup\\1c-text-dll\\*\\Text.dll -Algorithm SHA256
```

Сверка таблицы хуков с exe — через `tools/verify_layout.py` (для Bloodmoon)
или вручную по адресам из таблиц выше.
"""

    dest = args.dest
    dest.mkdir(parents=True, exist_ok=True)
    with (dest / "README.md").open("w", encoding="utf-8", newline="\n") as f:
        f.write(readme)

    for r in rows:
        print(r["folder"], r["ver"], r["size"], r["sha"][:16], "exe:", r["exe_sha"][:16])
    print("README written, bytes:", len(readme.encode("utf-8")))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
