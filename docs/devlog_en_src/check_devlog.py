#!/usr/bin/env python3
"""Check the Russian and English development logs.

Validates:
  * tables of contents match the H2 headings (count, order, anchors);
  * all internal anchors and local Markdown links resolve;
  * the URL multiset is identical in both languages;
  * structure counts match: headings, lists, tables, quotes, rules.

Run:
    python docs/devlog_en_src/check_devlog.py
"""

from __future__ import annotations

import re
import sys
from collections import Counter
from pathlib import Path
from urllib.parse import unquote

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
RU = ROOT / "docs" / "devlog.md"
EN = ROOT / "docs" / "devlog_en.md"

HEADING_RE = re.compile(r"^(#{1,6})\s+(.*)$")
LINK_RE = re.compile(r"\]\(([^)]+)\)")
ANCHOR_LINK_RE = re.compile(r"\]\(#([^)]+)\)")
URL_RE = re.compile(r"https?://[^\s)>\]]+")
SCHEME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")


def slug(text: str) -> str:
    s = text.strip().lower()
    s = re.sub(r"<[^>]+>", "", s)
    s = re.sub(r"[^\w\s-]", "", s, flags=re.UNICODE)
    s = re.sub(r"\s", "-", s)
    return s


def visible_lines(text: str) -> list[str]:
    """Return lines outside fenced code blocks."""
    result = []
    in_fence = False
    for line in text.splitlines():
        if line.lstrip().startswith("```"):
            in_fence = not in_fence
            continue
        if not in_fence:
            result.append(line)
    return result


def headings(lines: list[str]) -> list[tuple[int, str, str]]:
    result = []
    used: Counter[str] = Counter()
    for line in lines:
        match = HEADING_RE.match(line)
        if not match:
            continue
        level = len(match.group(1))
        text = match.group(2).strip()
        base = slug(text)
        n = used[base]
        used[base] += 1
        anchor = base if n == 0 else f"{base}-{n}"
        result.append((level, text, anchor))
    return result


def toc_entries(lines: list[str], title: str) -> list[str] | None:
    start = None
    for i, line in enumerate(lines):
        match = HEADING_RE.match(line)
        if match and len(match.group(1)) == 2 and match.group(2).strip() == title:
            start = i + 1
            break
    if start is None:
        return None
    entries = []
    for line in lines[start:]:
        if HEADING_RE.match(line):
            break
        match = re.match(r"^\s*[-*]\s+\[[^\]]*\]\(#([^)]+)\)\s*$", line)
        if match:
            entries.append(match.group(1))
    return entries


def structure(lines: list[str]) -> dict[str, int]:
    stats: dict[str, int] = {"H1": 0, "H2": 0, "H3": 0}
    table_rows = 0
    table_blocks = 0
    in_table = False
    for line in lines:
        heading = HEADING_RE.match(line)
        if heading:
            key = f"H{len(heading.group(1))}"
            stats[key] = stats.get(key, 0) + 1
        if re.match(r"^\s*[-*]\s+", line):
            stats["bullet_items"] = stats.get("bullet_items", 0) + 1
        if re.match(r"^\s*\d+[.)]\s+", line):
            stats["numbered_items"] = stats.get("numbered_items", 0) + 1
        if line.lstrip().startswith(">"):
            stats["quote_lines"] = stats.get("quote_lines", 0) + 1
        if line.strip() == "---":
            stats["horizontal_rules"] = stats.get("horizontal_rules", 0) + 1
        is_table_row = line.strip().startswith("|")
        if is_table_row:
            table_rows += 1
            if not in_table:
                table_blocks += 1
        in_table = is_table_row
    stats["table_blocks"] = table_blocks
    stats["table_rows"] = table_rows
    return stats


def validate_links(label: str, path: Path, lines: list[str], headings_list) -> list[str]:
    errors: list[str] = []
    anchors = {anchor for _, _, anchor in headings_list}
    for anchor in ANCHOR_LINK_RE.findall("\n".join(lines)):
        if anchor not in anchors:
            errors.append(f"{label}: bad internal anchor #{anchor}")

    for target in LINK_RE.findall("\n".join(lines)):
        target = target.strip()
        if not target or target.startswith("#"):
            continue
        if SCHEME_RE.match(target):
            continue
        path_part = unquote(target.split("#", 1)[0].split("?", 1)[0])
        if not path_part:
            continue
        if not (path.parent / path_part).exists():
            errors.append(f"{label}: missing local link target {target!r}")
    return errors


def main() -> int:
    errors: list[str] = []
    docs = [(RU, "docs/devlog.md", "Содержание"), (EN, "docs/devlog_en.md", "Contents")]
    parsed = []

    for path, label, toc_title in docs:
        if not path.exists():
            errors.append(f"{label}: file not found")
            continue
        text = path.read_text(encoding="utf-8")
        lines = visible_lines(text)
        heading_list = headings(lines)
        parsed.append((path, label, lines, heading_list))

        errors.extend(validate_links(label, path, lines, heading_list))

        entries = toc_entries(lines, toc_title)
        expected = [
            anchor
            for level, title, anchor in heading_list
            if level == 2 and title not in ("Contents", "Содержание")
        ]
        if entries is None:
            errors.append(f"{label}: TOC section {toc_title!r} not found")
        elif entries != expected:
            errors.append(
                f"{label}: TOC does not match H2 headings "
                f"(TOC {len(entries)}, headings {len(expected)})"
            )
            for i in range(max(len(entries), len(expected))):
                got = entries[i] if i < len(entries) else "<missing>"
                want = expected[i] if i < len(expected) else "<missing>"
                if got != want:
                    errors.append(f"  first TOC difference at #{i + 1}: got {got!r}, want {want!r}")
                    break

    if len(parsed) == 2:
        _, _, ru_lines, _ = parsed[0]
        _, _, en_lines, _ = parsed[1]
        ru_stats = structure(ru_lines)
        en_stats = structure(en_lines)
        for key in sorted(set(ru_stats) | set(en_stats)):
            if ru_stats.get(key, 0) != en_stats.get(key, 0):
                errors.append(
                    f"structure mismatch: {key}: RU={ru_stats.get(key, 0)} EN={en_stats.get(key, 0)}"
                )
        ru_urls = Counter(URL_RE.findall("\n".join(ru_lines)))
        en_urls = Counter(URL_RE.findall("\n".join(en_lines)))
        missing = ru_urls - en_urls
        extra = en_urls - ru_urls
        if missing or extra:
            errors.append(
                f"URL mismatch: missing in EN {dict(missing)}, extra in EN {dict(extra)}"
            )

    if errors:
        print("DEVLOG CHECK FAILED:")
        for error in errors:
            print(f"  {error}")
        return 1

    print("Devlog checks passed.")
    for _, label, lines, heading_list in parsed:
        stats = structure(lines)
        urls = len(URL_RE.findall("\n".join(lines)))
        summary = ", ".join(f"{k}={v}" for k, v in sorted(stats.items()))
        print(f"{label}: {summary}, urls={urls}")
        print(f"  total headings={len(heading_list)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
