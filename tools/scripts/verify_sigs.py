#!/usr/bin/env python3
"""Проверить массив/таблицу сигнатур в src/mw_layout.cpp и сравнить с exe.

Запуск:
    python tools/scripts/verify_sigs.py [original.exe] [patched.exe]

Без аргументов проверяется только согласованность массивов и таблицы в
исходнике. Первый exe — оригинальный Morrowind.exe, второй (необязательно) —
MCP-патченный exe для отдельной сверки.
"""
from __future__ import annotations

import argparse
import re
import struct
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_SRC = REPO / "src" / "mw_layout.cpp"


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
    for m in re.finditer(r"static const BYTE (SIG_[A-Z0-9_]+)\[\]\s*=\s*\{([^}]*)\};", src):
        name = m.group(1)
        vals = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2))]
        arrays[name] = bytes(vals)

    rows = []
    for m in re.finditer(r'\{\s*"([a-z0-9_]+)",\s*0x([0-9A-Fa-f]{8}),\s*(SIG_[A-Z0-9_]+),\s*(\d+)\s*\}', src):
        rows.append((m.group(1), int(m.group(2), 16), m.group(3), int(m.group(4))))

    print("arrays:", len(arrays), "| table rows:", len(rows))
    bad = []
    for name, _addr, arr, length in rows:
        b = arrays.get(arr)
        if b is None:
            bad.append((name, "missing array"))
        elif len(b) != length:
            bad.append((name, "array len %d != row len %d" % (len(b), length)))
    print("table/array consistency:", "OK" if not bad else bad)

    if args.exe is None:
        print("exe match: skipped (no exe argument)")
    else:
        try:
            mism = compare_exe(args.exe, rows, arrays)
        except (OSError, ValueError, struct.error) as exc:
            parser.error(f"{args.exe}: {exc}")
        print("exe match:", "OK (all %d)" % len(rows) if not mism else mism)

    if args.patched is None:
        print("patched exe match: skipped (no patched exe argument)")
    else:
        try:
            mism = compare_exe(args.patched, rows, arrays)
        except (OSError, ValueError, struct.error) as exc:
            parser.error(f"{args.patched}: {exc}")
        ok = len(rows) - len(mism)
        print("patched exe match: %d/%d" % (ok, len(rows)),
              ("mismatch: " + ", ".join(name for name, _ in mism)) if mism else "")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
