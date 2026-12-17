# -*- coding: utf-8 -*-
"""Аудит кодировок репозитория text.dll по соглашению проекта.

Правила (HealthEngine, обязательны перед релизом):
  .cpp/.h/.c          -> cp1251, CRLF (ни одного «голого» LF)
  .md/.ini/.rc/.txt,
  CMakeLists.txt, versions.txt, README.txt, HealthEngineSystem.txt
                      -> UTF-8 без BOM
Остальные файлы не проверяются. Каталоги .git, _build, _build_test,
backup, _work, release, .dsh пропускаются.

Использование:
    py tools/check_encodings.py [корень]     (по умолчанию — корень репозитория)

Вывод: только нарушения + сводка. Код возврата: 0 — чисто, 1 — есть нарушения.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)

CP1251_EXT = {".cpp", ".h", ".c"}
UTF8_EXT = {".md", ".ini", ".rc", ".txt"}
UTF8_BASENAMES = {
    "cmakelists.txt", "versions.txt", "readme.txt",
    "healthenginesystem.txt", "healthengine2.md",
}
SKIP_DIRS = {".git", "_build", "_build_test", "backup", "_reference", "libs", "tmp-re",
             "_work", "release", ".dsh"}


def check_file(path):
    """Вернуть строку-нарушение или None; 'skip' — файл не из проверяемых."""
    with open(path, "rb") as f:
        data = f.read()
    name = os.path.basename(path).lower()
    ext = os.path.splitext(name)[1].lower()

    if ext in CP1251_EXT:
        if data.startswith(b"\xef\xbb\xbf"):
            return "BOM in cp1251 file"
        try:
            data.decode("cp1251")
        except UnicodeDecodeError as e:
            return "not cp1251: %s" % e
        for i, b in enumerate(data):
            if b == 0x0A and (i == 0 or data[i - 1] != 0x0D):
                return "loneLF (LF without CR) at offset %d" % i
        return None

    if ext in UTF8_EXT or name in UTF8_BASENAMES:
        if data.startswith(b"\xef\xbb\xbf"):
            return "BOM present (must be UTF-8 without BOM)"
        try:
            data.decode("utf-8")
        except UnicodeDecodeError as e:
            return "not UTF-8: %s" % e
        return None

    return "skip"


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else REPO
    problems = []
    checked = 0
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fn in filenames:
            path = os.path.join(dirpath, fn)
            verdict = check_file(path)
            if verdict == "skip":
                continue
            checked += 1
            if verdict:
                problems.append((path, verdict))

    for path, verdict in problems:
        rel = os.path.relpath(path, root)
        print("%s: %s" % (rel, verdict))
    print("checked files: %d, problems: %d" % (checked, len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
