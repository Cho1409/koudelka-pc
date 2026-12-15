#!/usr/bin/env python3
"""Repository hygiene check: no game data, no secrets, no personal paths.

Runs on every file git tracks (plus, with --untracked, files that are not
ignored but not yet added). Exits 1 on any finding. Needs no game data.

    python tools/ci/check_repo.py [--untracked]
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[2]
MAX_BYTES = 8 * 1024 * 1024

# Disc images, BIOS, memory cards, executables, raw PS1 media.
BAD_EXT = {
    ".bin", ".cue", ".chd", ".iso", ".img", ".ccd", ".sub", ".mds", ".mdf",
    ".sbi", ".ecm", ".pbp", ".mcd", ".mcr", ".mcs", ".gme", ".psv", ".srm",
    ".exe", ".dll", ".str", ".xa", ".vag", ".tim", ".vab", ".seq", ".sst",
}
BAD_NAME = re.compile(
    r"^(SLUS|SCUS|SLES|SLPS|SCPH)[_-]?\d|^overlay_captures\.json$|"
    r"^psx_(last_run_report|freeze_.*)\.json$|^(launcher\.ini|cheats\.txt|settings\.toml)$",
    re.I)
BAD_DIRS = ("Disc/", "extracted/", "build/", "dist/", "saves/", "generated/",
            "memcards/", "Koudelka_Art/", "setup/")

# Assembled at runtime so this file does not match itself.
_B = "-----" + "BEGIN"
SECRETS = [
    ("private key", re.compile(_B + r" (?:RSA |EC |DSA |OPENSSH |PGP )?PRIVATE KEY")),
    ("GitHub token", re.compile(r"\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})")),
    ("AWS key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("Anthropic key", re.compile(r"\bsk-ant-[A-Za-z0-9_-]{20,}")),
    ("OpenAI key", re.compile(r"\bsk-(?:proj-)?[A-Za-z0-9]{32,}")),
    ("Slack token", re.compile(r"\bxox[abprs]-[A-Za-z0-9-]{10,}")),
    ("Google API key", re.compile(r"\bAIza[0-9A-Za-z_-]{35}\b")),
    ("password assignment", re.compile(r"(?i)\b(?:password|passwd|secret|api_?key)\s*[:=]\s*[\"'][^\"'\s]{6,}[\"']")),
]
# C:\Users\<name>\... with a real name (placeholders and env vars are fine).
USER_PATH = re.compile(
    r"\b[A-Za-z]:[\\/]{1,2}Users[\\/]{1,2}(?!(?:Public|Default|All Users|runneradmin|<|%|\$|\{|\*|\.\.\.|USER|you|name)\b)"
    r"([A-Za-z0-9._-]{2,})", re.I)
HOME_PATH = re.compile(r"(?<![\w$])/(?:home|Users)/(?!(?:runner|user|you|name|<)\b)([a-z][a-z0-9._-]{2,})/", re.I)
EMAIL = re.compile(r"\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b")
EMAIL_OK = re.compile(
    r"(?i)(noreply|no-reply)@|@users\.noreply\.github\.com$|@(?:example|test)\.(?:com|org|net)$|"
    r"^git@github\.com$|@anthropic\.com$")


def git(*args: str) -> list[str]:
    out = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, check=True).stdout
    return [p for p in out.decode("utf-8", "replace").split("\0") if p]


def is_text(data: bytes) -> bool:
    return b"\0" not in data[:8192]


def check_binary_magic(data: bytes) -> str | None:
    if data[:8] == b"PS-X EXE":
        return "PS-X EXE (game executable)"
    for off in (0x8001, 0x9319, 0x9311):  # ISO PVD in 2048 / 2352 images
        if data[off:off + 5] == b"CD001":
            return "ISO9660 disc image"
    if len(data) == 131072 and data[:2] == b"MC":
        return "PS1 memory card"
    if data[:4] == b"CHD\0" or data[:8] == b"MComprHD":
        return "CHD disc image"
    return None


def scan(rel: str, data: bytes, problems: list[str]) -> None:
    p = PurePosixPath(rel)
    if p.suffix.lower() in BAD_EXT:
        problems.append(f"{rel}: forbidden file type {p.suffix}")
    if BAD_NAME.search(p.name):
        problems.append(f"{rel}: forbidden file name")
    if rel.startswith(BAD_DIRS):
        problems.append(f"{rel}: inside a local-only folder")
    if len(data) > MAX_BYTES:
        problems.append(f"{rel}: {len(data) // 1024} KB is over the {MAX_BYTES // 1048576} MB limit")
        return
    magic = check_binary_magic(data)
    if magic:
        problems.append(f"{rel}: looks like a {magic}")
    if not is_text(data):
        return
    text = data.decode("utf-8", "replace")
    for ln, line in enumerate(text.splitlines(), 1):
        for label, rx in SECRETS:
            if rx.search(line):
                problems.append(f"{rel}:{ln}: possible {label}")
        for rx in (USER_PATH, HOME_PATH):
            m = rx.search(line)
            if m:
                problems.append(f"{rel}:{ln}: personal path ({m.group(0)}); use %USERPROFILE% / $env:USERPROFILE / ~")
        for m in EMAIL.finditer(line):
            if not EMAIL_OK.search(m.group(0)):
                problems.append(f"{rel}:{ln}: e-mail address {m.group(0)}")


def scan_range(rng: str, problems: list[str]) -> int:
    """Every blob added or changed by any commit in <rng>, even if deleted later."""
    seen: set[tuple[str, str]] = set()
    for commit in git("rev-list", "-z", "--no-merges", rng):
        out = subprocess.run(["git", "diff-tree", "-r", "-z", "--root", "--no-commit-id",
                              "--diff-filter=AM", commit], cwd=ROOT, capture_output=True, check=True).stdout
        fields = out.split(b"\0")
        for meta, path in zip(fields[0::2], fields[1::2]):
            if not meta:
                continue
            parts = meta.decode().split()
            mode, sha = parts[1], parts[3]
            rel = path.decode("utf-8", "replace")
            if mode == "160000" or (rel, sha) in seen:
                continue
            seen.add((rel, sha))
            data = subprocess.run(["git", "cat-file", "blob", sha], cwd=ROOT,
                                  capture_output=True, check=True).stdout
            before = len(problems)
            scan(rel, data, problems)
            for i in range(before, len(problems)):
                problems[i] = f"[{commit[:9]}] {problems[i]}"
    return len(seen)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--untracked", action="store_true",
                    help="also check files not yet added (not ignored)")
    ap.add_argument("--range", metavar="A..B",
                    help="also check every file touched by the commits in A..B (history of a PR)")
    args = ap.parse_args()

    submodules = {line.split()[1] for line in
                  subprocess.run(["git", "submodule", "status"], cwd=ROOT,
                                 capture_output=True, text=True).stdout.splitlines() if line.strip()}
    files = git("ls-files", "-z")
    if args.untracked:
        files += git("ls-files", "-z", "--others", "--exclude-standard")

    problems: list[str] = []
    for rel in sorted(set(files)):
        if rel in submodules:
            continue
        p = ROOT / rel
        if not p.is_file():
            continue
        scan(rel, p.read_bytes(), problems)
    blobs = scan_range(args.range, problems) if args.range else 0
    # The committed root config is the USA release (tools/region.py stages others).
    for rel in ("game.toml", "aot/overlays.json", "seeds/ghidra_funcs.txt"):
        usa = ROOT / "regions" / "usa" / rel
        if usa.is_file() and (ROOT / rel).read_bytes() != usa.read_bytes():
            problems.append(f"{rel}: differs from regions/usa/{rel}; run `python tools/region.py usa` "
                            "before committing")
    if problems:
        print("Repository check FAILED:")
        for pr in problems:
            print("  " + pr)
        return 1
    print(f"Repository check OK ({len(set(files))} files" + (f", {blobs} blobs in {args.range}" if args.range else "") + ")")
    return 0


if __name__ == "__main__":
    sys.exit(main())
