#!/usr/bin/env python3
"""Pick which Koudelka release the build compiles.

Every release (USA, Europe, France, Germany, Italy, Spain, Japan) has its own
boot EXE, so psxrecomp builds one release at a time. The framework reads the
title's config from fixed places (game.toml, aot/overlays.json and the seeds
file), so this script copies one release's files from regions/<id>/ over them.
The committed root files are the USA release (regions/usa/).

    python tools/region.py europe     # stage the Europe release
    python tools/region.py usa        # back to the committed USA files
    python tools/region.py --list
    python tools/region.py --detect "Disc/Koudelka (Europe) (Disc 1).cue"

Do not commit a staged non-USA game.toml: tools/ci/check_repo.py refuses it.
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = ("game.toml", "aot/overlays.json", "seeds/ghidra_funcs.txt")

# id -> (name used in disc file names, serials of discs 1-4)
REGIONS = {
    "usa": ("USA", ("SLUS-01051", "SLUS-01100", "SLUS-01101", "SLUS-01102")),
    "europe": ("Europe", ("SLES-02897", "SLES-12897", "SLES-22897", "SLES-32897")),
    "france": ("France", ("SLES-02898", "SLES-12898", "SLES-22898", "SLES-32898")),
    "germany": ("Germany", ("SLES-02899", "SLES-12899", "SLES-22899", "SLES-32899")),
    "italy": ("Italy", ("SLES-02900", "SLES-12900", "SLES-22900", "SLES-32900")),
    "spain": ("Spain", ("SLES-02901", "SLES-12901", "SLES-22901", "SLES-32901")),
    "japan": ("Japan", ("SLPS-02460", "SLPS-02461", "SLPS-02462", "SLPS-02463")),
}


def boot_name(serial: str) -> str:
    """SLES-02897 -> SLES_028.97 (the SYSTEM.CNF BOOT file)."""
    return serial[:4] + "_" + serial[5:8] + "." + serial[8:10]


def detect(image: Path) -> tuple[str, int] | None:
    """(region id, disc number) of a raw 2352-byte BIN/CUE image, or None."""
    if image.suffix.lower() == ".cue":
        for line in image.read_text(encoding="utf-8", errors="replace").splitlines():
            line = line.strip()
            if line.upper().startswith("FILE"):
                image = image.parent / line.split('"')[1]
                break
    with open(image, "rb") as f:
        def sector(lba: int) -> bytes:
            f.seek(lba * 2352 + 24)
            return f.read(2048)
        root = sector(16)[156:190]
        lba = int.from_bytes(root[2:6], "little")
        size = int.from_bytes(root[10:14], "little")
        data = b"".join(sector(lba + i) for i in range((size + 2047) // 2048))
        i = 0
        while i < len(data):
            length = data[i]
            if length == 0:
                i = (i // 2048 + 1) * 2048
                continue
            name = data[i + 33:i + 33 + data[i + 32]].split(b";")[0]
            if name == b"SYSTEM.CNF":
                cnf = sector(int.from_bytes(data[i + 2:i + 6], "little")).decode("latin-1")
                for rid, (_, serials) in REGIONS.items():
                    for n, serial in enumerate(serials, 1):
                        if boot_name(serial) in cnf:
                            return rid, n
                return None
            i += length
    return None


def stage(rid: str) -> None:
    src = ROOT / "regions" / rid
    for rel in FILES:
        shutil.copyfile(src / rel, ROOT / rel)
    print(f"Staged {REGIONS[rid][0]} ({REGIONS[rid][1][0]}): {', '.join(FILES)}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("region", nargs="?", choices=sorted(REGIONS))
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--detect", type=Path)
    args = parser.parse_args()
    if args.list:
        for rid, (name, serials) in REGIONS.items():
            print(f"{rid:8} {name:8} {' '.join(serials)}")
        return 0
    if args.detect:
        found = detect(args.detect)
        if not found:
            print("unknown")
            return 1
        print(f"{found[0]} {found[1]}")
        return 0
    if not args.region:
        parser.error("name a region, --list or --detect")
    stage(args.region)
    return 0


if __name__ == "__main__":
    sys.exit(main())
