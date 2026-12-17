#!/usr/bin/env python3
"""Проверить массив/таблицу сигнатур в src/mw_layout.cpp и сравнить с exe.

Запуск:
    python tools/scripts/verify_sigs.py [original.exe] [patched.exe]

Без аргументов проверяется только согласованность массивов и таблицы в
исходнике. Для каждого exe подбирается таблица сигнатур (BLOODMOON, TRIBUNAL,
TRIBUNAL14), совпавшая с ним целиком. Если исходник рассогласован или ни одна
таблица не совпала с exe, код возврата 1.
"""
from __future__ import annotations

import argparse
import re
import struct
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_SRC = REPO / "src" / "mw_layout.cpp"

ARRAY_RE = re.compile(r"static const BYTE (SIG_[A-Z0-9_]+)\[\]\s*=\s*\{([^}]*)\};")
TABLE_RE = re.compile(
    r"static const CodeSignature (\w+)_SIGNATURES\[\]\s*=\s*\{(.*?)\n\};",
    re.S,
)
ROW_RE = re.compile(
    r'\{\s*"([a-z0-9_]+)",\s*0x([0-9A-Fa-f]{8}),\s*(SIG_[A-Z0-9_]+),\s*(\d+)\s*\}'
)


def parse_pe(path: Path):
    data = path.read_bytes()
    if data[:2] != b"MZ":
        raise ValueError("не MZ-файл")
    e = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e:e + 4] != b"PE\0\0":
        raise ValueError("не PE-файл")
    num = struct.unpack_from("<H", data, e + 6)[0]
    sizeopt = struct.unpack_from("<H", data, e + 20)[0]
    opt = e + 24
    if struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise ValueError("ожидается 32-битный PE")
    image_base = struct.unpack_from("<I", data, opt + 28)[0]
    sec = opt + sizeopt
    sections = []
    for i in range(num):
        off = sec + i * 40
        vs, va, rs, ro = struct.unpack_from("<IIII", data, off + 8)
        sections.append((va, vs, ro, rs))
    return data, image_base, sections


def file_offset(sections, image_base, addr):
    rva = addr - image_base
    for va, vs, ro, rs in sections:
        if va <= rva < va + max(vs, rs):
            return ro + (rva - va)
    return None


def compare_exe(path: Path, rows, arrays):
    data, image_base, sections = parse_pe(path)
    mism = []
    for name, addr, arr, length in rows:
        if arr not in arrays:
            mism.append((name, "missing array"))
            continue
        off = file_offset(sections, image_base, addr)
        if off is None:
            mism.append((name, "no section"))
            continue
        actual = data[off:off + length]
        if actual != arrays[arr]:
            mism.append((name, actual.hex()))
    return mism


def check_exe(label: str, path: Path, tables, arrays) -> bool:
    try:
        results = [(name, rows, compare_exe(path, rows, arrays)) for name, rows in tables]
    except (OSError, ValueError, struct.error) as exc:
        print(f"{label}: ERROR: {exc}")
        return False

    matched = [name for name, _rows, mism in results if not mism]
    if matched:
        for name in matched:
            total = next(len(rows) for tname, rows, _mism in results if tname == name)
            print(f"{label}: {name} layout OK ({total}/{total})")
        return True

    print(f"{label}: no full layout match")
    best_name, _best_rows, best_mism = min(results, key=lambda item: len(item[2]))
    for name, rows, mism in sorted(results, key=lambda item: len(item[2])):
        print(f"  {name}: {len(rows) - len(mism)}/{len(rows)}")
    print(
        f"  closest {best_name}: "
        + ", ".join(name for name, _actual in best_mism)
    )
    return False


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Проверить таблицы сигнатур в src/mw_layout.cpp и сверить с exe."
    )
    parser.add_argument("exe", nargs="?", type=Path, help="оригинальный Morrowind.exe (необязательно)")
    parser.add_argument("patched", nargs="?", type=Path, help="MCP-патченный Morrowind.exe (необязательно)")
    parser.add_argument("--src", type=Path, default=DEFAULT_SRC,
                        help="путь к mw_layout.cpp (по умолчанию src/mw_layout.cpp в корне репозитория)")
    args = parser.parse_args()

    try:
        src = args.src.read_text(encoding="cp1251")
    except OSError as exc:
        parser.error(f"{args.src}: {exc}")

    arrays = {}
    for m in ARRAY_RE.finditer(src):
        name = m.group(1)
        vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2))]
        arrays[name] = bytes(vals)

    tables = []
    for m in TABLE_RE.finditer(src):
        name = m.group(1)
        rows = []
        for row in ROW_RE.finditer(m.group(2)):
            rows.append((
                row.group(1),
                int(row.group(2), 16),
                row.group(3),
                int(row.group(4)),
            ))
        tables.append((name, rows))

    if not tables:
        print("no signature tables found in", args.src)
        return 1

    rows = [row for _name, table_rows in tables for row in table_rows]
    print("arrays:", len(arrays), "| table rows:", len(rows))
    print("tables:", ", ".join(f"{name} ({len(table_rows)})" for name, table_rows in tables))

    bad = []
    for name, _addr, arr, length in rows:
        b = arrays.get(arr)
        if b is None:
            bad.append((name, "missing array"))
        elif len(b) != length:
            bad.append((name, "array len %d != row len %d" % (len(b), length)))
    print("table/array consistency:", "OK" if not bad else bad)
    ok = not bad

    if args.exe is None:
        print("exe match: skipped (no exe argument)")
    else:
        ok = check_exe("exe match", args.exe, tables, arrays) and ok

    if args.patched is None:
        print("patched exe match: skipped (no patched exe argument)")
    else:
        ok = check_exe("patched exe match", args.patched, tables, arrays) and ok

    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
