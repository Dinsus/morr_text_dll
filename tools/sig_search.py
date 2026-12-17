# -*- coding: utf-8 -*-
"""Поиск байтовых сигнатур (с масками) в PE-файлах: Morrowind.exe и др.

Инструмент HealthEngine2: ищем аналоги известного кода одной версии
(1.6.1820 / 1.3.1029) в другой (1.2.0722 и т.д.) без запуска IDA.

Использование:
    py tools/sig_search.py <exe> "8B 44 24 08 ?? ?? 8B" [--all] [--limit N]
        [--mask-addresses] [--mask-phase N] [--disasm]

    py tools/sig_search.py <exe> --dump-va 0x573EBE --len 24 [--mask-addresses]

- Сигнатура: hex-байты через пробел; "?" или "??" — маска (неизвестный байт).
- --mask-addresses: любые 4 байта, выровненные по границе dword в образе
  (абсолютная позиция % 4 == mask-phase), чьё LE-значение попадает в диапазон
  адресов образа [ImageBase, ImageBase+SizeOfImage), заменяются маской.
  Это позволяет сигнатуре из одной версии exe находить аналог в другой,
  несмотря на другие абсолютные адреса внутри команд.
- --mask-phase N: фаза выравнивания dword относительно начала сигнатуры
  (0..3); в режиме --dump-va берётся автоматически как VA % 4.
- --disasm: дизассемблировать найденное окно (capstone, x86-32) для проверки,
  что это та же команда, а не случайное совпадение.
- Вывод для каждого вхождения: номер, VA, смещение в файле, байты.

Код возврата: 0 — хоть одно вхождение, 1 — ничего не найдено.
"""
import argparse
import struct
import sys

import pefile

try:
    from capstone import Cs, CS_ARCH_X86, CS_MODE_32, CS_OP_IMM, CS_OP_MEM
    HAS_CAPSTONE = True
except ImportError:
    HAS_CAPSTONE = False


def parse_sig(text):
    """'8B 44 24 08 ?? ?? 8B' -> (bytes, [bool mask])"""
    parts = text.replace(",", " ").replace("-", " ").split()
    pattern = bytearray()
    mask = []
    for p in parts:
        if p in ("?", "??"):
            pattern.append(0)
            mask.append(False)
        else:
            pattern.append(int(p, 16) & 0xFF)
            mask.append(True)
    if not pattern:
        raise ValueError("empty signature")
    if not any(mask):
        raise ValueError("signature is all-mask")
    return bytes(pattern), mask


def fmt_sig(pattern, mask):
    return " ".join("%02X" % b if m else "??" for b, m in zip(pattern, mask))


def mask_addresses(pattern, mask, lo, hi, phase):
    """Замаскировать LE-адреса в [lo, hi) на любой позиции dword.
    phase оставлен для совместимости CLI, но не ограничивает позиции:
    операнды immed32 в x86 стоят на произвольных смещениях (push imm32, mov reg,imm32...)."""
    out = bytearray(pattern)
    m = list(mask)
    for i in range(len(pattern) - 3):
        if not all(m[i:i + 4]):
            continue
        val = struct.unpack_from("<I", out, i)[0]
        if lo <= val < hi:
            for j in range(4):
                m[i + j] = False
    return bytes(out), m


def mask_relative(pattern, mask, va):
    """Маскировать операнды relative-инструкций (E8/E9/0F 8x rel32) и
    абсолютных IAT-вызовов (FF 15 / FF 25 [imm32]) — их значения различаются
    между версиями exe. Короткие переходы (rel8) не трогаем."""
    if not HAS_CAPSTONE:
        return pattern, mask
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    out = bytearray(pattern)
    m = list(mask)
    for insn in md.disasm(bytes(pattern), va):
        size = insn.size
        if insn.operands and len(insn.operands) == 1:
            op = insn.operands[0]
            is_rel = (insn.mnemonic in ("call", "jmp") and size == 5 and op.type == CS_OP_IMM) \
                or (insn.mnemonic.startswith("j") and size == 6 and op.type == CS_OP_IMM)
            is_iabs = (insn.mnemonic in ("call", "jmp") and size == 6 and op.type == CS_OP_MEM
                       and op.mem.base == 0 and op.mem.index == 0)
            if is_rel or is_iabs:
                off = insn.address - va + size - 4
                if off >= 0 and off + 4 <= len(pattern):
                    for j in range(4):
                        m[off + j] = False
    return bytes(out), m


def offset_to_va(pe, off):
    """Смещение в файле -> VA через таблицу секций."""
    base = pe.OPTIONAL_HEADER.ImageBase
    for s in pe.sections:
        start = s.PointerToRawData
        end = start + s.SizeOfRawData
        if start <= off < end:
            return base + s.VirtualAddress + (off - start)
    return None


def va_to_offset(pe, va):
    """VA -> смещение в файле."""
    rva = va - pe.OPTIONAL_HEADER.ImageBase
    for s in pe.sections:
        vstart = s.VirtualAddress
        vsize = max(s.Misc_VirtualSize, s.SizeOfRawData)
        if vstart <= rva < vstart + vsize:
            off = rva - vstart + s.PointerToRawData
            if off < s.PointerToRawData + s.SizeOfRawData:
                return off
    return None


def find_all(data, pattern, mask, limit):
    """Все вхождения; ускорение — скачками по первому жёсткому байту."""
    first = next((i for i, m in enumerate(mask) if m), 0)
    first_byte = pattern[first]
    n = len(pattern)
    hits = []
    pos = 0
    while True:
        pos = data.find(first_byte, pos)
        if pos < 0:
            break
        start = pos - first
        if start >= 0 and start + n <= len(data):
            ok = True
            for j in range(n):
                if mask[j] and data[start + j] != pattern[j]:
                    ok = False
                    break
            if ok:
                hits.append(start)
                if len(hits) >= limit:
                    break
        pos += 1
    return hits


def disasm(data, va, count=8):
    if not HAS_CAPSTONE:
        return ["(capstone missing - pip install capstone)"]
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    out = []
    for insn in md.disasm(data, va):
        if len(out) >= count:
            break
        out.append("  0x%08X  %s" % (insn.address, "%s %s" % (insn.mnemonic, insn.op_str)))
    return out


def main():
    ap = argparse.ArgumentParser(description="Поиск байтовых сигнатур с масками в PE")
    ap.add_argument("exe", help="путь к exe")
    ap.add_argument("sig", nargs="?", help='сигнатура, напр. "8B 44 24 08 ?? ?? 8B"')
    ap.add_argument("--all", dest="all_", action="store_true",
                    help="показать все вхождения (без него — первые --limit)")
    ap.add_argument("--limit", type=int, default=5)
    ap.add_argument("--dump-va", dest="dump_va", type=lambda x: int(x, 16),
                    help="вывести сигнатуру из байтов по VA (вместо поиска)")
    ap.add_argument("--len", type=int, default=24, help="длина сигнатуры для --dump-va")
    ap.add_argument("--mask-addresses", action="store_true",
                    help="маскировать абсолютные адреса образа в сигнатуре")
    ap.add_argument("--mask-relative", action="store_true",
                    help="маскировать операнды relative-вызовов/переходов и IAT-вызовов (FF 15/25)")
    ap.add_argument("--mask-phase", type=int, default=None,
                    help="фаза dword-выравнивания 0..3 (для --dump-va авто)")
    ap.add_argument("--disasm", action="store_true",
                    help="дизассемблировать найденное окно (capstone)")
    args = ap.parse_args()

    with open(args.exe, "rb") as f:
        data = f.read()
    pe = pefile.PE(args.exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    top = base + pe.OPTIONAL_HEADER.SizeOfImage

    if args.dump_va is not None:
        off = va_to_offset(pe, args.dump_va)
        if off is None:
            sys.exit("VA 0x%X outside sections" % args.dump_va)
        pattern = data[off:off + args.len]
        mask = [True] * len(pattern)
        phase = args.dump_va % 4 if args.mask_phase is None else args.mask_phase
        if args.mask_addresses:
            pattern, mask = mask_addresses(pattern, mask, base, top, phase)
        if args.mask_relative:
            pattern, mask = mask_relative(pattern, mask, args.dump_va)
        print(fmt_sig(pattern, mask))
        return

    if not args.sig:
        ap.error("signature or --dump-va required")
    pattern, mask = parse_sig(args.sig)
    phase = args.mask_phase if args.mask_phase is not None else 0
    if args.mask_addresses:
        pattern, mask = mask_addresses(pattern, mask, base, top, phase)
        print("masked signature: %s" % fmt_sig(pattern, mask))

    limit = 1 if not args.all_ else args.limit
    hits = find_all(data, pattern, mask, limit)
    if not hits:
        print("not found")
        return 1
    for idx, off in enumerate(hits, 1):
        va = offset_to_va(pe, off)
        window = " ".join("%02X" % b for b in data[off:off + len(pattern)])
        vas = "0x%08X" % va if va is not None else "  (не в секции)"
        print("[%d] VA %s | file 0x%X | %s" % (idx, vas, off, window))
        if args.disasm:
            for line in disasm(data[off:off + 64], va if va is not None else 0):
                print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
