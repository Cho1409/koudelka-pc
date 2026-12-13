#!/usr/bin/env python3
"""Launcher translation check.

Every literal passed to T("...") / TF("...") in tools/launcher/src must have a
row in lang.cpp with all four translations (pt-BR, ja, ru, zh-CN), and each
translation must keep the same printf specifiers as the English text.

    python tools/ci/check_i18n.py
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "tools" / "launcher" / "src"
LANGS = ("pt-BR", "ja", "ru", "zh-CN")

S = r'(?:"(?:[^"\\\n]|\\.)*"\s*)+'          # one C string, maybe concatenated
CALL = re.compile(r'\bTF?\(\s*(' + S + r')\s*[,)]')
ROW = re.compile(r'\{\s*(' + S + r')\s*,\s*(' + S + r')\s*,\s*(' + S + r')\s*,\s*(' + S + r')\s*,\s*(' + S + r')\s*\}')
FMT = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t)?[diouxXeEfgGcspn])')


def norm(lit: str) -> str:
    return "".join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', lit))


def specs(s: str) -> list[str]:
    return [f for f in FMT.findall(s) if f != "%%"]  # printf order matters


def main() -> int:
    lang_src = (SRC / "lang.cpp").read_text(encoding="utf-8")
    table = lang_src[lang_src.index("kRows[]"):]
    rows: dict[str, list[str]] = {}
    problems: list[str] = []
    for m in ROW.finditer(table):
        en, *tr = (norm(g) for g in m.groups())
        if en in rows:
            problems.append(f'lang.cpp: duplicate row "{en}"')
        rows[en] = tr
        for code, t in zip(LANGS, tr):
            if not t.strip():
                problems.append(f'lang.cpp: "{en}" has no {code} text')
            elif specs(t) != specs(en):
                problems.append(f'lang.cpp: "{en}" {code} format {specs(t)} != {specs(en)}')

    used: dict[str, str] = {}
    for f in sorted(SRC.glob("*.cpp")):
        if f.name == "lang.cpp":
            continue
        text = f.read_text(encoding="utf-8")
        for m in CALL.finditer(text):
            key = norm(m.group(1))
            used.setdefault(key, f"{f.name}:{text.count(chr(10), 0, m.start()) + 1}")
    for key, where in sorted(used.items(), key=lambda kv: kv[1]):
        if key and key not in rows:
            problems.append(f'{where}: "{key}" has no row in lang.cpp')

    if problems:
        print("i18n check FAILED:")
        for p in problems:
            print("  " + p)
        return 1
    print(f"i18n check OK ({len(rows)} rows, {len(used)} literal T() calls)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
