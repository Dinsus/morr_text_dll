#!/usr/bin/env python3
"""Сгенерировать C++-массивы сигнатур из 32-битного Morrowind.exe.

Список адресов SIGS ниже соответствует раскладке 1.6.1820 (src/mw_layout.cpp).
Запуск:
    python tools/scripts/gen_sigs.py <Morrowind.exe> [--out sigs.txt]
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

SIGS = [
    ("SIG_HOOK_ADDR_DICTSTR", 0x57C6DE, 7),
    ("SIG_HOOK_ADDR_TRAVEL_PRINTF", 0x6194B1, 6),
    ("SIG_HOOK_ADDR_ALPHAVIT_PRN1", 0x5D783C, 6),
    ("SIG_HOOK_ADDR_ALPHAVIT_PRN2", 0x5D798E, 6),
    ("SIG_HOOK_ADDR_ALPHAVIT_CMP", 0x5D75A8, 6),
    ("SIG_HOOK_ADDR_CHECKTOPIC", 0x40B872, 6),
    ("SIG_HOOK_ADDR_MARK_TOPIC", 0x4B1FF5, 6),
    ("SIG_ADDR_CHAR_CONVERT_TBL1", 0x775AFC, 8),
    ("SIG_ADDR_CHAR_CONVERT_TBL2", 0x7934B8, 8),
    ("SIG_ADDR_PAGE_BREAK_STR", 0x776CD0, 6),
    ("SIG_HOOK_ADDR_QUESTSPARSE", 0x432561, 6),
    ("SIG_ADDR_JOURNAL_PARSE", 0x4B2C50, 6),
    ("SIG_HOOK_ADDR_ENTERCHAR", 0x64B319, 7),
    ("SIG_HOOK_ADDR_ENTERCHAR_MULTISTRING", 0x644D72, 6),
    ("SIG_HOOK_ADDR_GETKEYDATA", 0x4066B4, 6),
    ("SIG_HOOK_ADDR_ENTER_MENU", 0x595020, 6),
    ("SIG_HOOK_ADDR_LEAVE_MENU", 0x5951B0, 6),
    ("SIG_ADDR_UPDATE_AC", 0x5CDC30, 6),
    ("SIG_HOOK_ADDR_ITEM_INFO", 0x591219, 5),
    ("SIG_ADDR_ITEM_INFO_NORMAL_EXIT", 0x59121E, 6),
    ("SIG_ADDR_ITEM_INFO_MY_EXIT", 0x59146B, 5),
    ("SIG_HOOK_ADDR_CONSOLE", 0x4FCD20, 6),
    ("SIG_GAME_CON_PRINTF", 0x40F970, 6),
    ("SIG_GAME_POPUP_PRINT", 0x5F90C0, 6),
    ("SIG_HOOK_ADDR_GAMEFRAME", 0x417227, 6),
]


def parse_pe(data: bytes):
    """Вернуть (image_base, sections) для 32-битного PE."""
    if data[:2] != b"MZ":
        raise ValueError("не MZ-файл")
    e = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e:e + 4] != b"PE\0\0":
        raise ValueError("не PE-файл")
    num = struct.unpack_from("<H", data, e + 6)[0]
    sizeopt = struct.unpack_from("<H", data, e + 20)[0]
    opt = e + 24
    if struct.unpack_from("<H", data, opt)[0] != 0x10B:
        raise ValueError("ожидается 32-битный PE (Morrowind.exe)")
    image_base = struct.unpack_from("<I", data, opt + 28)[0]
    sec = opt + sizeopt
    sections = []
    for i in range(num):
        off = sec + i * 40
        name = data[off:off + 8].rstrip(b"\0").decode("ascii", "replace")
        vs, va, rs, ro = struct.unpack_from("<IIII", data, off + 8)
        sections.append((name, va, vs, ro, rs))
    return image_base, sections


def file_offset(sections, image_base, addr):
    rva = addr - image_base
    for _name, va, vs, ro, rs in sections:
        if va <= rva < va + max(vs, rs):
            return ro + (rva - va)
    return None


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Сгенерировать C++-массивы сигнатур из 32-битного Morrowind.exe."
    )
    parser.add_argument("exe", type=Path, help="путь к Morrowind.exe / Morrowind.Original.exe")
    parser.add_argument("--out", type=Path, help="файл для сохранения результата (по умолчанию только stdout)")
    args = parser.parse_args()

    try:
        data = args.exe.read_bytes()
        image_base, sections = parse_pe(data)
    except (OSError, ValueError, struct.error) as exc:
        parser.error(f"{args.exe}: {exc}")

    arrays = []
    rows = []
    missing = []
    for name, addr, length in SIGS:
        off = file_offset(sections, image_base, addr)
        if off is None or off + length > len(data):
            missing.append((name, addr))
            print("MISSING", name, hex(addr))
            continue
        chunk = data[off:off + length]
        arrays.append("static const BYTE %s[] = { %s };" % (name, ", ".join("0x%02X" % b for b in chunk)))
        rows.append('\t{ "%s", 0x%08X, %s, %d },' % (name.lower().replace("sig_", ""), addr, name, length))

    text = "\n".join(arrays) + "\n\n---TABLE---\n" + "\n".join(rows)
    print(text)
    if args.out is not None:
        with args.out.open("w", encoding="utf-8", newline="\n") as f:
            f.write(text + "\n")
    if missing:
        print(f"\nWARNING: не найдено адресов: {len(missing)} из {len(SIGS)}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
