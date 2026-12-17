# -*- coding: utf-8 -*-
"""Сверка таблиц сигнатур из src/mw_layout.cpp с реальным Morrowind.exe.

Адреса хуков в text.dll абсолютные. Если таблица разойдётся с exe,
валидатор в игре скажет "не удалось подтвердить версию". Этот скрипт
позволяет проверить таблицы без запуска игры.

Использование:
    python tools/verify_layout.py [M|MT|MB] [путь_к_exe]

Режим определяется автоматически по CRC секции .text:
    M  = 0x9FAE64F6 (ваниль 1.2.0722)  -> проверяется только NoCD-патч,
    MT = 0x84938628 (Tribunal 1.3.1029) -> таблица TRIBUNAL_SIGNATURES,
    иначе -> таблица BLOODMOON_SIGNATURES (1.6.1820; MCP-патченный exe тоже
             проходит, т.к. CRC неизвестен, но сигнатуры совпадают).

По умолчанию exe: ../Morrowind.Original.exe (папка игры рядом с репозиторием).
Код возврата 0 — всё совпало, 1 — есть расхождения.
"""
import io
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
DEFAULT_EXE = os.path.abspath(os.path.join(REPO, "..", "Morrowind.Original.exe"))
DEFAULT_SRC = os.path.join(REPO, "src", "mw_layout.cpp")

# CRC .text известных сборок (как CalcExeCRC в mw_layout.cpp)
VANILLA_CRC = 0x9FAE64F6       # ванильный 1.2.0722 (1С)
TRIBUNAL_CRC = 0x84938628      # Morrowind+Tribunal 1.3.1029 (1С)
BLOODMOON_CRC = 0x385688AF     # Morrowind+Bloodmoon 1.6.1820

# Узлы проверки диска в _WinMain@16 ванили 1.2.0722, которые NoCDPatchVanilla()
# заменяет: jz на ошибку -> nop; mov al,[esp+13h] -> mov al,1; mov al,byte_7B6D4C -> mov al,1.
# Плюс три узла видеоплеера sub_424500 (фильмы ищутся только на CD; при неудаче
# sub_4720A0 показывает ошибку и выходит — мы делаем пропуск ролика).
VANILLA_NO_CD_SITES = [
    (0x00416B8B, b"\x74\x5D"),
    (0x00416BE2, b"\x8A\x44\x24\x13"),
    (0x00416C5B, b"\xA0\x4C\x6D\x7B\x00"),
    (0x00424578, b"\xE8\x23\xDB\x04\x00"),
    (0x00424581, b"\xC7\x46\x4C\x01\x00\x00\x00"),
    (0x004246F9, b"\xE8\xA2\xD9\x04\x00"),
]

# Узлы NoCDPatchTribunal() для Morrowind+Tribunal 1.3.1029: проверка диска в
# _WinMain (jz на ошибку -> nop; var_59 -> 1; пропуск "Insert the Morrowind CD.")
# и видеоплеер sub_424540 (ищет .bik только на CD; call sub_4725E0 -> nop,
# состояние 1 -> 5).
TRIBUNAL_NO_CD_SITES = [
    (0x00416BAB, b"\x74\x5D"),
    (0x00416C02, b"\x8A\x44\x24\x13"),
    (0x00416C7B, b"\xA0\xCC\xD3\x7B\x00"),
    (0x004245B8, b"\xE8\x23\xE0\x04\x00"),
    (0x004245C1, b"\xC7\x46\x4C\x01\x00\x00\x00"),
    (0x00424739, b"\xE8\xA2\xDE\x04\x00"),
]

# Узлы NoCDPatchBloodmoon() для Morrowind+Bloodmoon 1.6.1820 (1С, полная версия exe):
# проверка диска в _WinMain (jz на ошибку -> nop; var_59 -> 1; пропуск
# "Insert the Morrowind CD.") и видеоплеер sub_424CD0 (состояние 1 -> 5,
# чтобы отсутствующий ролик не ретраился каждый кадр; два call sub_477400 —
# движковый диалог "Could not find the movie file %s." — глушатся NOP'ом).
# Узлы VideoPatchBloodmoon() для 1.6.1820: конвейер видео жёстко рассчитан на
# 640x480, а mw_logo.bik в полной версии 1280x720 - без патча bink переполняет
# буфер и игра падает (0xC0000005 в binkw32.dll). Каждый узел: (адрес, оригинал,
# значение MCP). Проходит и "оригинал" (наш DLL пропатчит), и "значение MCP"
# (уже пропатчено, например на MCP-exe).
# Узлы MoviePathPatchVanilla/MoviePathPatchTribunal: локальный путь роликов
# Локальный путь роликов в плеерах 1.2.0722 (sub_424500) и 1.3.1029 (sub_424540):
# mov al,'C' вместо чтения буквы CD (ветки исполняются, jz не трогаем!) +
# ReplaceCode-хук на call ds:sprintf (оригинальный sprintf НЕ вызывается - стаб
# сразу пишет "Data Files\Video\%s" в буфер; в ветке 2/3 буква передаётся как %s).
VANILLA_MOVIE_PATH_SITES = [
    (0x00424545, b"\xa0\x4c\x6d\x7b\x00", b"\xb0\x43\x90\x90\x90"),
    (0x004246C6, b"\xa0\x4c\x6d\x7b\x00", b"\xb0\x43\x90\x90\x90"),
]
VANILLA_MOVIE_PATH_HOOKS = [
    (0x00424559, b"\xff\x15\x6c\x82\x73\x00"),
    (0x004246DC, b"\xff\x15\x6c\x82\x73\x00"),
]

TRIBUNAL_MOVIE_PATH_SITES = [
    (0x00424585, b"\xa0\xcc\xd3\x7b\x00", b"\xb0\x43\x90\x90\x90"),
    (0x00424706, b"\xa0\xcc\xd3\x7b\x00", b"\xb0\x43\x90\x90\x90"),
]
TRIBUNAL_MOVIE_PATH_HOOKS = [
    (0x00424599, b"\xff\x15\x74\xe2\x73\x00"),
    (0x0042471C, b"\xff\x15\x74\xe2\x73\x00"),
]

VANILLA_VIDEO_SITES = [
    (0x0063C84F, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0063C854, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x0063C9B8, b"\x68\x00\xC0\x12\x00", b"\x68\x00\x00\x80\x00"),
    (0x0063C9CC, b"\xB9\x00\xB0\x04\x00", b"\xB9\x00\x00\x20\x00"),
    (0x0063CA58, b"\x68\xE0\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0063CA5D, b"\x68\x00\x0A\x00\x00", b"\x68\x00\x20\x00\x00"),
    (0x0063CAF5, b"\xB8\x00\x01\x00\x00", b"\xB8\x00\x04\x00\x00"),
    (0x0063CB1A, b"\x81\xC6\x00\x08\x00\x00", b"\x81\xC6\x00\x20\x00\x00"),
    (0x0063CB22, b"\x81\xC3\x00\x08\x00\x00", b"\x81\xC3\x00\x20\x00\x00"),
    (0x0063CB2F, b"\x8B\xF3\x8B\xFD\xF3", b"\x48\x75\xC8\xEB\x17"),
    (0x0063CEB3, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0063CEB8, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x0063CEE1, b"\x0F\x85\x94\x01\x00\x00", b"\x90\xE9\x94\x01\x00\x00"),
    (0x0063CB76, b"\x0F\x84\xF5\x00\x00\x00", b"\xE9\xF2\x02\x00\x00"),
]
TRIBUNAL_VIDEO_SITES = [
    (0x006468EF, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x006468F4, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x00646A58, b"\x68\x00\xC0\x12\x00", b"\x68\x00\x00\x80\x00"),
    (0x00646A6C, b"\xB9\x00\xB0\x04\x00", b"\xB9\x00\x00\x20\x00"),
    (0x00646AF8, b"\x68\xE0\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x00646AFD, b"\x68\x00\x0A\x00\x00", b"\x68\x00\x20\x00\x00"),
    (0x00646B95, b"\xB8\x00\x01\x00\x00", b"\xB8\x00\x04\x00\x00"),
    (0x00646BBA, b"\x81\xC6\x00\x08\x00\x00", b"\x81\xC6\x00\x20\x00\x00"),
    (0x00646BC2, b"\x81\xC3\x00\x08\x00\x00", b"\x81\xC3\x00\x20\x00\x00"),
    (0x00646BCF, b"\x8B\xF3\x8B\xFD\xF3", b"\x48\x75\xC8\xEB\x17"),
    (0x00646F53, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x00646F58, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x00646F81, b"\x0F\x85\x94\x01\x00\x00", b"\x90\xE9\x94\x01\x00\x00"),
    (0x00646C16, b"\x0F\x84\xF5\x00\x00\x00", b"\xE9\xF2\x02\x00\x00"),
]
BLOODMOON_VIDEO_SITES = [
    (0x0064F5DF, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0064F5E4, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x0064F748, b"\x68\x00\xC0\x12\x00", b"\x68\x00\x00\x80\x00"),
    (0x0064F75C, b"\xB9\x00\xB0\x04\x00", b"\xB9\x00\x00\x20\x00"),
    (0x0064F7E8, b"\x68\xE0\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0064F7ED, b"\x68\x00\x0A\x00\x00", b"\x68\x00\x20\x00\x00"),
    (0x0064F885, b"\xB8\x00\x01\x00\x00", b"\xB8\x00\x04\x00\x00"),
    (0x0064F8AA, b"\x81\xC6\x00\x08\x00\x00", b"\x81\xC6\x00\x20\x00\x00"),
    (0x0064F8B2, b"\x81\xC3\x00\x08\x00\x00", b"\x81\xC3\x00\x20\x00\x00"),
    (0x0064F8BF, b"\x8B\xF3\x8B\xFD\xF3", b"\x48\x75\xC8\xEB\x17"),
    (0x0064F906, b"\x0F\x84\xF5\x00\x00\x00", b"\xE9\xF2\x02\x00\x00"),
    (0x0064FC43, b"\x68\x00\x01\x00\x00", b"\x68\x00\x04\x00\x00"),
    (0x0064FC48, b"\x68\x00\x02\x00\x00", b"\x68\x00\x08\x00\x00"),
    (0x0064FC71, b"\x0F\x85\x94\x01\x00\x00", b"\x90\xE9\x94\x01\x00\x00"),
]

BLOODMOON_NO_CD_SITES = [
    (0x00416E6B, b"\x74\x5D"),
    (0x00416EC2, b"\x8A\x44\x24\x13"),
    (0x00416F3B, b"\xA0\x8C\x6D\x7C\x00"),
    (0x00424D75, b"\xC7\x46\x4C\x01\x00\x00\x00"),
    (0x00424D6C, b"\xE8\x8F\x26\x05\x00"),
    (0x00424F11, b"\xE8\xEA\x24\x05\x00"),
]

# Узлы FixLoadBsa (порт Angel Death): приоритет Data Files над BSA-архивами.
# Каждый узел: (адрес, оригинал, значение патча). Узлы 4 и 6 проверяют 6
# исходных байт, а пишут 5 (jmp E9 ...) - верификатор сравнивает префиксы.
BLOODMOON_FIXLOADBSA_SITES = [
    (0x0047AA37, b"\x1a", b"\x38"),
    (0x0047AA5B, b"\x14", b"\xdc"),
    (0x0047AA5C, b"\x6a\x00\x8d\x44\x24\x1c", b"\x90\x90\x90\x90\x6a\x00"),
    (0x0047AA68, b"\x84\xc0\x0f\x85\xad\x00\x00\x00", b"\xe9\x80\x00\x00\x00"),
    (0x0047AAE5, b"\x4c", b"\x44"),
    (0x0047AAE8, b"\x6a\x00\x51\xff\xd3\x83", b"\xe9\x65\xff\xff\xff"),
    (0x0047AAED, b"\x83\xc4\x08\x83\xf8\xff\x0f\x85\x8a\x00\x00\x00",
     b"\x84\xc0\x75\x2c\xe9\x42\xff\xff\xff\x90\x90\x90"),
]
TRIBUNAL_FIXLOADBSA_SITES = [
    (0x00476367, b"\x1a", b"\x38"),
    (0x0047638B, b"\x14", b"\xdc"),
    (0x0047638C, b"\x6a\x00\x8d\x44\x24\x1c", b"\x90\x90\x90\x90\x6a\x00"),
    (0x00476398, b"\x84\xc0\x0f\x85\xad\x00\x00\x00", b"\xe9\x80\x00\x00\x00"),
    (0x00476415, b"\x4c", b"\x44"),
    (0x00476418, b"\x6a\x00\x51\xff\xd3\x83", b"\xe9\x65\xff\xff\xff"),
    (0x0047641D, b"\x83\xc4\x08\x83\xf8\xff\x0f\x85\x8a\x00\x00\x00",
     b"\x84\xc0\x75\x2c\xe9\x42\xff\xff\xff\x90\x90\x90"),
]



def text_crc(pe, sections):
    for _name, _va, vsize, rawptr, _rawsize in sections:
        if _name == ".text":
            return zlib.crc32(pe[rawptr:rawptr + vsize], 0) & 0xFFFFFFFF
    return None


def section_map(pe):
    e_lfanew = struct.unpack_from("<I", pe, 0x3C)[0]
    num = struct.unpack_from("<H", pe, e_lfanew + 6)[0]
    size_opt = struct.unpack_from("<H", pe, e_lfanew + 20)[0]
    table = e_lfanew + 24 + size_opt
    sections = []
    for i in range(num):
        off = table + i * 40
        name = pe[off:off + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", pe, off + 8)
        sections.append((name, va, vsize, rawptr, rawsize))
    return sections


def file_offset(sections, image_base, address):
    rva = address - image_base
    for _name, va, vsize, rawptr, rawsize in sections:
        if va <= rva < va + max(vsize, rawsize):
            return rawptr + (rva - va)
    return None


def read_signatures(src_path):
    """Возвращает (arrays, tables): arrays = {SIG_NAME: bytes},
    tables = {table_name: [(sig_name, address, array_name, length), ...]}."""
    text = io.open(src_path, "r", encoding="cp1251").read()
    arrays = {}
    for m in re.finditer(r"static const BYTE (SIG_[A-Z0-9_]+)\[\]\s*=\s*\{([^}]*)\};", text):
        arrays[m.group(1)] = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2)))

    tables = {}
    for tm in re.finditer(
        r"static const CodeSignature\s+(BLOODMOON_SIGNATURES|TRIBUNAL_SIGNATURES)\[\]\s*=\s*\{(.*?)\n\};",
        text, re.S):
        body = tm.group(2)
        rows = []
        for rm in re.finditer(r'\{\s*"([a-z0-9_]+)",\s*0x([0-9A-Fa-f]{8}),\s*(SIG_[A-Z0-9_]+),\s*(\d+)\s*\}', body):
            rows.append((rm.group(1), int(rm.group(2), 16), rm.group(3), int(rm.group(4))))
        tables[tm.group(1)] = rows
    return arrays, tables


def read_layout_functions(src_path):
    """Вытаскивает адреса из setup_tribunal_layout()/setup_bloodmoon_layout()
    для сверки с таблицами (ловим расхождение функция/таблица)."""
    text = io.open(src_path, "r", encoding="cp1251").read()
    result = {}
    for fn in ("setup_tribunal_layout", "setup_bloodmoon_layout"):
        m = re.search(r"static void %s\(\)\s*\{(.*?)\n\}" % fn, text, re.S)
        if not m:
            continue
        body = m.group(1)
        addrs = {}
        for am in re.finditer(r"(hook_addr_\w+|addr_\w+|unarmored_fix_addr)\s*=\s*0x([0-9A-Fa-f]+)\s*;", body):
            addrs[am.group(1)] = int(am.group(2), 16)
        for am in re.finditer(r"(game_con_printf|game_popup_print)\s*=\s*\(.*?\)0x([0-9A-Fa-f]+);", body):
            addrs[am.group(1)] = int(am.group(2), 16)
        addrs["gamedatap"] = int(re.search(r"gamedatap\s*=\s*\(DWORD\*\)0x([0-9A-Fa-f]+);", body).group(1), 16)
        result[fn] = addrs
    return result


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    forced = None
    for a in args[:]:
        if a.upper() in ("M", "MT", "MB"):
            forced = a.upper()
            args.remove(a)
    exe_path = args[0] if args else DEFAULT_EXE
    src_path = DEFAULT_SRC
    if not os.path.isfile(src_path):
        print("Не найден исходник: %s" % src_path)
        return 1
    if not os.path.isfile(exe_path):
        print("Не найден exe: %s" % exe_path)
        return 1

    arrays, tables = read_signatures(src_path)
    layouts = read_layout_functions(src_path)
    pe = open(exe_path, "rb").read()
    image_base = struct.unpack_from("<I", pe, struct.unpack_from("<I", pe, 0x3C)[0] + 52)[0]
    sections = section_map(pe)
    crc = text_crc(pe, sections)

    if forced == "M" or (forced is None and crc == VANILLA_CRC):
        mode = "M"
    elif forced == "MT" or (forced is None and crc == TRIBUNAL_CRC):
        mode = "MT"
    else:
        mode = "MB"

    if mode == "M":
        active = None
        inactive = None
    else:
        active = {"MB": "BLOODMOON_SIGNATURES", "MT": "TRIBUNAL_SIGNATURES"}[mode]
        inactive = "TRIBUNAL_SIGNATURES" if active == "BLOODMOON_SIGNATURES" else "BLOODMOON_SIGNATURES"

    print("Исходник : %s" % src_path)
    print("Exe      : %s" % exe_path)
    print("Режим    : %s (CRC .text = 0x%08X)%s" % (mode, crc, " [принудительно]" if forced else ""))
    print("")

    errors = 0

    def check_rows(rows, active_flag, prefix):
        nonlocal errors
        ok = 0
        for name, address, array_name, length in rows:
            expected = arrays.get(array_name)
            if expected is None:
                print("ОШИБКА %-34s нет массива %s" % (name, array_name))
                errors += 1
                continue
            if len(expected) != length:
                print("ОШИБКА %-34s длина массива %d != %d" % (name, len(expected), length))
                errors += 1
                continue
            offset = file_offset(sections, image_base, address)
            if offset is None:
                print("ОШИБКА %-34s адрес 0x%08X вне секций" % (name, address))
                errors += 1
                continue
            actual = pe[offset:offset + length]
            if not active_flag:
                print("N/A    %-34s 0x%08X (таблица другой версии)" % (name, address))
                continue
            if actual != expected:
                print("ОШИБКА %-34s 0x%08X ожидалось %s, получено %s"
                      % (name, address, expected.hex(" "), actual.hex(" ")))
                errors += 1
            else:
                ok += 1
                print("OK     %-34s 0x%08X %s" % (name, address, expected.hex(" ")))
        return ok

    check_rows(tables.get(active, []), True, None)
    print("")
    if mode != "M":
        # Неактивная таблица: в режиме MT печатаем BM как N/A (и наоборот).
        other = check_rows(tables.get(inactive, []), False, None)
        _ = other
        print("")

    # Сверка "функция раскладки vs таблица сигнатур" для активного режима
    layout_fn = "setup_tribunal_layout" if mode == "MT" else "setup_bloodmoon_layout"
    if mode != "M" and layout_fn in layouts:
        def norm(name):
            return name.lower().replace("_", "")
        fn_addrs = {norm(k): v for k, v in layouts[layout_fn].items()}
        table_addrs = {norm(name): (name, addr) for name, addr, _a, _l in tables.get(active, [])}
        print("Сверка %s() с таблицей %s:" % (layout_fn, active))
        for key, (name, addr) in sorted(table_addrs.items()):
            if key not in fn_addrs:
                print("ОШИБКА %-34s есть в таблице, нет в функции" % name)
                errors += 1
            elif fn_addrs[key] != addr:
                print("ОШИБКА %-34s функция 0x%08X != таблица 0x%08X" % (name, fn_addrs[key], addr))
                errors += 1
            else:
                print("OK     %-34s 0x%08X" % (name, addr))
        extra = set(fn_addrs) - set(table_addrs) - {norm("gamedatap")}
        for key in sorted(extra):
            print("INFO   %-34s 0x%08X только в функции (не сверяется байтами)" % (key, fn_addrs[key]))
        print("")

    if mode == "M":
        for addr, expected in VANILLA_NO_CD_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(expected)] if offset is not None else None
            if actual != expected:
                print("ОШИБКА no_cd_1.2.0722     0x%08X ожидалось %s, получено %s"
                      % (addr, expected.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
            else:
                print("OK     no_cd_1.2.0722     0x%08X %s (ваниль: узел патча диска)"
                      % (addr, expected.hex(" ")))
        print("")
        for addr, original, patched in VANILLA_MOVIE_PATH_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(original)] if offset is not None else None
            if actual is not None and actual == original:
                print("OK     movie_1.2.0722     0x%08X %s (оригинал - DLL пропатчит mov al,'C')"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual == patched:
                print("OK     movie_1.2.0722     0x%08X %s (уже mov al,'C')"
                      % (addr, patched.hex(" ")))
            else:
                print("ОШИБКА movie_1.2.0722     0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), patched.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        for addr, original in VANILLA_MOVIE_PATH_HOOKS:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(original)] if offset is not None else None
            if actual is not None and actual == original:
                print("OK     movie_hook_1.2.0722 0x%08X %s (оригинал - DLL поставит хук)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:1] == b"\xe8":
                print("OK     movie_hook_1.2.0722 0x%08X %s (уже хук E8)"
                      % (addr, actual.hex(" ")))
            else:
                print("ОШИБКА movie_hook_1.2.0722 0x%08X ожидалось %s или E8..., получено %s"
                      % (addr, original.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")
        for addr, original, mcp_val in VANILLA_VIDEO_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + max(len(original), len(mcp_val))] if offset is not None else None
            if actual is not None and actual[:len(original)] == original:
                print("OK     video_1.2.0722     0x%08X %s (оригинал - DLL пропатчит под HD)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:len(mcp_val)] == mcp_val:
                print("OK     video_1.2.0722     0x%08X %s (уже значение MCP)"
                      % (addr, mcp_val.hex(" ")))
            else:
                print("ОШИБКА video_1.2.0722     0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), mcp_val.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

    if mode == "MT":
        for addr, expected in TRIBUNAL_NO_CD_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(expected)] if offset is not None else None
            if actual != expected:
                print("ОШИБКА no_cd_1.3.1029     0x%08X ожидалось %s, получено %s"
                      % (addr, expected.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
            else:
                print("OK     no_cd_1.3.1029     0x%08X %s (tribunal: узел патча диска/роликов)"
                      % (addr, expected.hex(" ")))
        print("")
        for addr, original, patched in TRIBUNAL_MOVIE_PATH_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(original)] if offset is not None else None
            if actual is not None and actual == original:
                print("OK     movie_1.3.1029     0x%08X %s (оригинал - DLL пропатчит mov al,'C')"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual == patched:
                print("OK     movie_1.3.1029     0x%08X %s (уже mov al,'C')"
                      % (addr, patched.hex(" ")))
            else:
                print("ОШИБКА movie_1.3.1029     0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), patched.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        for addr, original in TRIBUNAL_MOVIE_PATH_HOOKS:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(original)] if offset is not None else None
            if actual is not None and actual == original:
                print("OK     movie_hook_1.3.1029 0x%08X %s (оригинал - DLL поставит хук)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:1] == b"\xe8":
                print("OK     movie_hook_1.3.1029 0x%08X %s (уже хук E8)"
                      % (addr, actual.hex(" ")))
            else:
                print("ОШИБКА movie_hook_1.3.1029 0x%08X ожидалось %s или E8..., получено %s"
                      % (addr, original.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")
        for addr, original, mcp_val in TRIBUNAL_VIDEO_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + max(len(original), len(mcp_val))] if offset is not None else None
            if actual is not None and actual[:len(original)] == original:
                print("OK     video_1.3.1029     0x%08X %s (оригинал - DLL пропатчит под HD)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:len(mcp_val)] == mcp_val:
                print("OK     video_1.3.1029     0x%08X %s (уже значение MCP)"
                      % (addr, mcp_val.hex(" ")))
            else:
                print("ОШИБКА video_1.3.1029     0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), mcp_val.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

        for addr, original, patched in TRIBUNAL_FIXLOADBSA_SITES:
            offset = file_offset(sections, image_base, addr)
            n = max(len(original), len(patched))
            actual = pe[offset:offset + n] if offset is not None else None
            if actual is not None and actual[:len(original)] == original:
                print("OK     fixbsa_1.3.1029    0x%08X %s (оригинал - DLL пропатчит Data Files-first)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:len(patched)] == patched:
                print("OK     fixbsa_1.3.1029    0x%08X %s (уже патч)"
                      % (addr, patched.hex(" ")))
            else:
                print("ОШИБКА fixbsa_1.3.1029    0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), patched.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

    if mode == "MB":
        for addr, expected in BLOODMOON_NO_CD_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(expected)] if offset is not None else None
            if actual != expected:
                print("ОШИБКА no_cd_1.6.1820     0x%08X ожидалось %s, получено %s"
                      % (addr, expected.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
            else:
                print("OK     no_cd_1.6.1820     0x%08X %s (bloodmoon: узел патча диска/роликов)"
                      % (addr, expected.hex(" ")))
        print("")
        for addr, original, mcp_val in BLOODMOON_VIDEO_SITES:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + max(len(original), len(mcp_val))] if offset is not None else None
            if actual is not None and actual[:len(original)] == original:
                print("OK     video_1.6.1820     0x%08X %s (оригинал - DLL пропатчит под HD)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:len(mcp_val)] == mcp_val:
                print("OK     video_1.6.1820     0x%08X %s (уже значение MCP)"
                      % (addr, mcp_val.hex(" ")))
            else:
                print("ОШИБКА video_1.6.1820     0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), mcp_val.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

        for addr, original, patched in BLOODMOON_FIXLOADBSA_SITES:
            offset = file_offset(sections, image_base, addr)
            n = max(len(original), len(patched))
            actual = pe[offset:offset + n] if offset is not None else None
            if actual is not None and actual[:len(original)] == original:
                print("OK     fixbsa_1.6.1820    0x%08X %s (оригинал - DLL пропатчит Data Files-first)"
                      % (addr, original.hex(" ")))
            elif actual is not None and actual[:len(patched)] == patched:
                print("OK     fixbsa_1.6.1820    0x%08X %s (уже патч)"
                      % (addr, patched.hex(" ")))
            else:
                print("ОШИБКА fixbsa_1.6.1820    0x%08X ожидалось %s или %s, получено %s"
                      % (addr, original.hex(" "), patched.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

    # --- HealthEngine Фаза 4: движковые хуки (NIF/DDS/VM-интерпретатор/коллизионная сетка) ---
    # Карта: docs/health-engine/04-engine-map.md. Сигнатуры совпадают с k*Sig в
    # src/3EngineHealthMonitorSystem/Modules_organs/*.cpp (ModelMonitor/TextureMonitor/
    # ScriptMonitor/PhysicsMonitor) — сверка ДОЛЖНА совпадать, иначе DLL откажется
    # ставить хук (VerifyEngineBytes).
    HE_NIF_SIG = bytes.fromhex("81eca8000000535556578d442438894c24108b4958688000000050")
    HE_DDS_SIG = bytes.fromhex("81ecc4000000538bd955568d6b04576a068d4c2420c7450000000000c7430800")
    HE_INTERP_SIG = {
        "M":  bytes.fromhex("558bec83e4f86aff68d97b710064a1000000005064892500"),
        "MT": bytes.fromhex("558bec83e4f86aff68d944720064a1000000005064892500"),
        "MB": bytes.fromhex("51538bd9b978b47c00e8d276fdff894424048b4308c1e803"),
    }
    HE_GRID_SIG = bytes.fromhex("558bec518b55088b02535657894508d94508db5dfc8b81c0")
    HE_ADDRS = {
        "M":  (0x006AE290, 0x006F2670, 0x004F8B40, 0x00482FA0),
        "MT": (0x006BAA60, 0x006FEF90, 0x004FD420, 0x00483FE0),
        "MB": (0x006C3790, 0x00707C10, 0x004FDB00, 0x00488830),
    }
    if mode in HE_ADDRS:
        print("HealthEngine Фаза 4 (движковые хуки, режим %s):" % mode)
        nif_addr, dds_addr, interp_addr, grid_addr = HE_ADDRS[mode]
        he_checks = [
            ("he_nif_validate",     nif_addr,    HE_NIF_SIG),
            ("he_dds_parse",        dds_addr,    HE_DDS_SIG),
            ("he_script_interp",    interp_addr, HE_INTERP_SIG[mode]),
            ("he_grid_cell",        grid_addr,   HE_GRID_SIG),
        ]
        for name, addr, sig in he_checks:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(sig)] if offset is not None else None
            if actual == sig:
                print("OK     %-20s 0x%08X %s" % (name, addr, sig.hex(" ")))
            else:
                print("ОШИБКА %-20s 0x%08X ожидалось %s, получено %s"
                      % (name, addr, sig.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

    # --- HealthEngine2 Фазы B–E: точки внедрения в M/MT (и MB для полноты) ---
    # Карта: docs/health-engine2/01-feature-map.md. Байты = сигнатуры VerifyBytes
    # в mw_input.cpp (EnterChar/GetKeyData/EMS), Console.cpp (jz консоли),
    # armor_fix.cpp (unarmored je), ScriptMonitor.cpp (вход тика — SEH-пролог:
    # 9 байт префикс + 15 байт хвост после маскируемого SEH-адреса).
    HE2_CHECKS = {
        "M": [
            ("he2_enterchar_m",   0x00638589, bytes.fromhex("83c9ff33c0")),
            ("he2_getkeydata_m",  0x00406664, bytes.fromhex("55680001000050ff5124")),
            ("he2_console_m",     0x004F3F10, bytes.fromhex("0f8418010000")),
            ("he2_unarmored_m",   0x0054157D, bytes.fromhex("0f846b020000")),
            ("he2_tick_prefix_m", 0x0040F5E0, bytes.fromhex("64a1000000006aff68")),
            ("he2_tick_tail_m",   0x0040F5ED, bytes.fromhex("506489250000000083ec08568bf1e8")),
        ],
        "MT": [
            ("he2_enterchar_mt",   0x00642629, bytes.fromhex("83c9ff33c0")),
            ("he2_ems_mt",         0x0063C072, bytes.fromhex("a1e0e47c00")),
            ("he2_getkeydata_mt",  0x00406724, bytes.fromhex("55680001000050ff5124")),
            ("he2_console_mt",     0x004F78B0, bytes.fromhex("0f8418010000")),
            ("he2_unarmored_mt",   0x005470ED, bytes.fromhex("0f846b020000")),
            ("he2_tick_prefix_mt", 0x0040F5F0, bytes.fromhex("64a1000000006aff68")),
            ("he2_tick_tail_mt",   0x0040F5FD, bytes.fromhex("506489250000000083ec08568bf1e8")),
        ],
        "MB": [
            ("he2_enterchar_mb",   0x0064B319, bytes.fromhex("83c9ff33c0")),
            ("he2_ems_mb",         0x00644D72, bytes.fromhex("a1287f7d00")),
            ("he2_getkeydata_mb",  0x004066B4, bytes.fromhex("55680001000050ff5124")),
            ("he2_console_mb",     0x004FCD20, bytes.fromhex("0f8418010000")),
            ("he2_unarmored_mb",   0x0054D87D, bytes.fromhex("0f846b020000")),
            ("he2_tick_mb",        0x0040FC40, bytes.fromhex("a1e0677c00538bd98b08568b712c578bce")),
        ],
    }
    if mode in HE2_CHECKS:
        print("HealthEngine2 Фазы B–E (точки внедрения, режим %s):" % mode)
        for name, addr, sig in HE2_CHECKS[mode]:
            offset = file_offset(sections, image_base, addr)
            actual = pe[offset:offset + len(sig)] if offset is not None else None
            if actual == sig:
                print("OK     %-20s 0x%08X %s" % (name, addr, sig.hex(" ")))
            else:
                print("ОШИБКА %-20s 0x%08X ожидалось %s, получено %s"
                      % (name, addr, sig.hex(" "),
                         actual.hex(" ") if actual else "(вне секций)"))
                errors += 1
        print("")

    if errors:
        print("ИТОГ: %d расхождений." % errors)
        return 1
    print("ИТОГ: все проверки совпали.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
