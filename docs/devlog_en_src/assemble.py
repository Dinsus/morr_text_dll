#!/usr/bin/env python3
"""Assemble docs/devlog_en.md from the tracked English translation parts.

Usage:
    python docs/devlog_en_src/assemble.py           # regenerate the document
    python docs/devlog_en_src/assemble.py --check   # verify it is up to date
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
OUT = ROOT / "docs" / "devlog_en.md"

expected = [
    "Glossary",
    "Versions at a Glance",
    "0. Background (2004–2025)",
    "1. The Birth of Text.dll 2025 — First Steps (September–October 2025)",
    "2. v3.01.1 — The Console Stops Crashing the Game (October 13, 2025)",
    "3. v3.01.2 — Breaking the Monoliths into Modules (October 27, 2025)",
    "4. v3.01.3 — Bilingual Support and Order in the Logs (November 6, 2025)",
    "5. v3.01.4 — Port to All Russian Editions (November 16–17, 2026)",
    '6. v3.02 — "Deep Scanner" (November 17–18, 2026)',
    "7. v3.02 — Version Parity: HealthEngine2 (November 18–20, 2026)",
    "8. v3.02.1 — HealthEngine3: Memory, Saves, Cells (November 20–22, 2026)",
    "9. v3.02.2 — SaveCleaner v1.0: Clean Saves (November 22–23, 2026)",
    "10. v3.02.3 — SaveCleaner v1.1: Rematch (November 23–24, 2026)",
    "11. v3.02.3 — Bilingual Support, Dictionaries, and mark_topic for Plain M (November 24, 2026)",
    "12. v3.02.3 — The 1.4.1313 Stand and the Cell-Change Hook (November 25, 2026)",
    "13. v3.02.3 — Code Audit (November 28, 2026)",
    "14. v3.02.3 — G.7–G.11: Closing the Audit and the Release Pipeline (December 16, 2026)",
    "15. v3.02.3 — Status as of December 16, 2026",
    "16. v3.02.3 — Developer tools and CI (December 17, 2026)",
    "Appendix A. Old Plans That Never Became Code (based on the thoughts and correspondence of the team members Landishi, Luna, and Zvezda, the files they sent each other, and their findings)",
    "Appendix B. Project Philosophy",
    "Appendix C. Sources and Acknowledgments",
    "Appendix D. Lessons and Pitfalls",
    "Appendix E. The Dream Team (unofficial)",
]


def slug(text: str) -> str:
    s = text.strip().lower()
    s = re.sub(r"<[^>]+>", "", s)
    s = re.sub(r"[^\w\s-]", "", s, flags=re.UNICODE)
    s = re.sub(r"\s", "-", s)
    return s


def main() -> int:
    args = sys.argv[1:]
    if args not in ([], ["--check"]):
        print("usage: assemble.py [--check]")
        return 2
    check_only = args == ["--check"]

    source_files = ["front.md"] + [f"part_{i:02d}.md" for i in range(11)]
    missing = [str(HERE / name) for name in source_files if not (HERE / name).exists()]
    if missing:
        print("MISSING SOURCES:")
        for path in missing:
            print(path)
        return 1

    front = (HERE / "front.md").read_text(encoding="utf-8").strip("\n")
    parts = [
        (HERE / f"part_{i:02d}.md").read_text(encoding="utf-8").strip("\n")
        for i in range(11)
    ]

    headings: list[str] = []
    for part in parts:
        for line in part.splitlines():
            match = re.match(r"^##\s+(.*)$", line)
            if match:
                headings.append(match.group(1).strip())

    if headings != expected:
        print("HEADING MISMATCH")
        for i in range(max(len(headings), len(expected))):
            got = headings[i] if i < len(headings) else "<missing>"
            want = expected[i] if i < len(expected) else "<missing>"
            if got != want:
                print(f"{i}: got   {got!r}")
                print(f"{i}: want  {want!r}")
        print(f"count got={len(headings)} want={len(expected)}")
        return 2

    used: dict[str, int] = {}
    toc_lines = []
    for heading in headings:
        base = slug(heading)
        n = used.get(base, 0)
        used[base] = n + 1
        anchor = base if n == 0 else f"{base}-{n}"
        toc_lines.append(f"- [{heading}](#{anchor})")

    toc_block = "## Contents\n\n" + "\n".join(toc_lines)
    body = "\n\n".join([front, toc_block] + parts)

    # Normalize horizontal rules: blank line before and after a standalone ---.
    lines = body.splitlines()
    fixed: list[str] = []
    for i, line in enumerate(lines):
        if line.strip() == "---":
            if fixed and fixed[-1].strip() != "":
                fixed.append("")
            fixed.append("---")
            if i + 1 < len(lines) and lines[i + 1].strip() != "":
                fixed.append("")
        else:
            fixed.append(line)
    body = "\n".join(fixed).rstrip() + "\n"

    # Validate all internal anchors.
    anchors = set()
    counts: dict[str, int] = {}
    for line in body.splitlines():
        match = re.match(r"^##\s+(.*)$", line)
        if match:
            base = slug(match.group(1).strip())
            n = counts.get(base, 0)
            counts[base] = n + 1
            anchors.add(base if n == 0 else f"{base}-{n}")
    links = re.findall(r"\]\(#([^)]+)\)", body)
    bad = [link for link in links if link not in anchors]
    if bad:
        print("BAD INTERNAL LINKS:")
        for link in bad:
            print(link)
        return 3

    summary = (
        f"lines={len(body.splitlines())} chars={len(body)} "
        f"headings={len(headings)} internal_links={len(links)}"
    )

    if check_only:
        if not OUT.exists():
            print(f"MISSING OUTPUT: {OUT}")
            print("Run: python docs/devlog_en_src/assemble.py")
            return 4
        # Compare as text so a CRLF checkout on Windows is not mistaken for drift.
        actual = OUT.read_text(encoding="utf-8")
        if actual != body:
            print(f"OUT OF DATE: {OUT}")
            print("Run: python docs/devlog_en_src/assemble.py")
            actual_lines = actual.splitlines()
            expected_lines = body.splitlines()
            for i in range(max(len(actual_lines), len(expected_lines))):
                got = actual_lines[i] if i < len(actual_lines) else "<missing>"
                want = expected_lines[i] if i < len(expected_lines) else "<missing>"
                if got != want:
                    print(f"first difference at line {i + 1}:")
                    print(f"  current : {got[:200]}")
                    print(f"  expected: {want[:200]}")
                    break
            return 4
        print(f"OK: {OUT} matches the sources")
        print(summary)
        return 0

    OUT.write_bytes(body.encode("utf-8"))
    print(f"written: {OUT}")
    print(summary)
    for i, heading in enumerate(headings):
        print(f"{i:02d} {heading}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
