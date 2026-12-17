# -*- coding: utf-8 -*-
"""
save_inspector.py — разбор .ess (сейвы Morrowind) без внешних зависимостей (stdlib).
Печатает: список плагинов (MAST), гистограмму записей по типам (шт. + байт),
число изменённых CELL (флаг 0x0001), топ-5 крупнейших записей, сравнение файлов.

Особенности формата .ess (выведено эмпирически из quiksave.ess MFR):
  - заголовок: "TES3"+u32size, внутри под-записи "HEDR"(300) и пары MAST/DATA;
    поле size НЕ совпадает с фактическим концом данных (движок пишет хвостовую
    таблицу 4-байтных записей), поэтому начало записей ИЩЕТСЯ сканированием;
  - записи: type(4)+size(4)+unknown(4)+flags(4) = 16-байтный заголовок (как .esp).

Использование:  py save_inspector.py <файл.ess> [<файл2.ess> ...]
"""

import struct
import sys
import os

def u32(b, off):
    return struct.unpack('<I', b[off:off+4])[0]

def cstr(b, off, maxlen):
    end = b.find(b'\x00', off, off + maxlen)
    if end == -1:
        end = off + maxlen
    raw = b[off:end]
    for enc in ('cp1251', 'latin-1'):
        try:
            return raw.decode(enc)
        except Exception:
            continue
    return repr(raw)

def is_type(t):
    # тип = 4 печатных ASCII (буквы/цифры/подчёркивание: NPC_, LEVI, SNDG...)
    if len(t) != 4:
        return False
    for c in t:
        if not (0x20 <= c < 0x7F):
            return False
        if not ((ord('A') <= c <= ord('Z')) or (ord('0') <= c <= ord('9')) or c == 0x5F):
            return False
    return True

def parse(path):
    data = open(path, 'rb').read()
    if data[:4] != b'TES3':
        raise SystemExit('  [x] НЕ TES3-файл: ' + path)
    hs = u32(data, 4)
    hdr = data[8:8+hs]

    # Плагины: все вхождения MAST в заголовке (имя после type+size = +8)
    plugins = []
    pos = 0
    while True:
        i = hdr.find(b'MAST', pos)
        if i == -1:
            break
        plugins.append(cstr(hdr, i + 8, 64))
        pos = i + 4

    # Версия из HEDR (HEDR: type+size+version_f32...)
    version = None
    j = hdr.find(b'HEDR')
    if j != -1 and j + 12 <= len(hdr):
        version = struct.unpack('<f', hdr[j+8:j+12])[0]

    # Поиск начала записей: сканируем окно вокруг 8+hs,
    # берём первый offset, где stride-16 обход доходит до конца файла
    def try_walk(start):
        counts = {}
        bytes_per = {}
        largest = []
        cells_changed = 0
        pos = start
        while pos < len(data):
            if pos + 16 > len(data):
                return None
            t = data[pos:pos+4]
            if not is_type(t):
                return None
            sz = u32(data, pos+4)
            if pos + 16 + sz > len(data):
                return None
            flg = u32(data, pos+12)
            counts[t] = counts.get(t, 0) + 1
            bytes_per[t] = bytes_per.get(t, 0) + sz
            if t == b'CELL' and (flg & 1):
                cells_changed += 1
            largest.append((sz, t.decode('ascii')))
            pos += 16 + sz
        if pos != len(data):
            return None
        largest.sort(reverse=True)
        return counts, bytes_per, cells_changed, largest

    result = None
    start = None
    for s in range(8 + hs - 96, 8 + hs + 192, 4):
        if s < 8:
            continue
        r = try_walk(s)
        if r is not None:
            result = r
            start = s
            break
    if result is None:
        raise SystemExit('  [x] не удалось найти начало записей: ' + path)

    counts, bytes_per, cells_changed, largest = result
    return {
        'path': path, 'size': len(data), 'version': version,
        'plugins': plugins, 'start': start, 'counts': counts,
        'bytes': bytes_per, 'cells_changed': cells_changed,
        'largest': largest[:5], 'records': sum(counts.values()),
    }

def show(info):
    print('=' * 72)
    print('Файл      : %s' % info['path'])
    print('Размер    : %d байт (%.2f МБ)' % (info['size'], info['size'] / 1048576.0))
    if info['version'] is not None:
        print('Версия    : %.1f' % info['version'])
    print('Записи    : %d (начало обхода @ +0x%X)' % (info['records'], info['start']))
    print('Плагины (%d):' % len(info['plugins']))
    for p in info['plugins']:
        print('    - %s' % p)
    if info['cells_changed']:
        print('CELL с флагом "изменена": %d' % info['cells_changed'])
    print('Типы записей (шт / байт):')
    for t, n in sorted(info['counts'].items(), key=lambda kv: -info['bytes'][kv[0]]):
        print('    %-4s : %6d шт  %10d байт' % (t.decode('ascii'), n, info['bytes'][t]))
    print('Топ-5 крупнейших записей:')
    for sz, t in info['largest']:
        print('    %-4s : %d байт' % (t, sz))
    print('-' * 72)
    return info

def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    infos = []
    for path in argv[1:]:
        if not os.path.isfile(path):
            print('  [x] нет файла: %s' % path)
            continue
        infos.append(show(parse(path)))
    if len(infos) > 1:
        print('=' * 72)
        print('СРАВНЕНИЕ (разность: файл N - файл 1):')
        base = infos[0]
        for info in infos[1:]:
            print('  %s (%.2f МБ) vs %s (%.2f МБ):' % (
                os.path.basename(info['path']), info['size'] / 1048576.0,
                os.path.basename(base['path']), base['size'] / 1048576.0))
            all_t = set(base['counts']) | set(info['counts'])
            diffs = []
            for t in sorted(all_t):
                a = base['counts'].get(t, 0)
                b = info['counts'].get(t, 0)
                if a != b:
                    diffs.append('    %-4s : %+d шт' % (t.decode('ascii'), b - a))
            if diffs:
                print('\n'.join(diffs))
            else:
                print('    (типовой состав идентичен)')
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv))
