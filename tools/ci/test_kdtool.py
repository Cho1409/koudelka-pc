#!/usr/bin/env python3
"""kdtool tests on synthetic images (no game data needed).

Builds a tiny ISO9660 volume with SYSTEM.CNF and a fake PS-X EXE, as both a
2048-byte .iso and a 2352-byte Mode2 .bin, then runs kdtool on them.

    python tools/ci/test_kdtool.py <path/to/kdtool.exe>
"""
from __future__ import annotations

import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SECTOR = 2048


def both16(v: int) -> bytes:
    return struct.pack("<H", v) + struct.pack(">H", v)


def both32(v: int) -> bytes:
    return struct.pack("<I", v) + struct.pack(">I", v)


def dirrec(name: bytes, lba: int, size: int, is_dir: bool) -> bytes:
    n = len(name)
    rec = bytes([0, 0]) + both32(lba) + both32(size) + bytes([126, 1, 1, 0, 0, 0, 0])
    rec += bytes([2 if is_dir else 0, 0, 0]) + both16(1) + bytes([n]) + name
    if (33 + n) % 2:
        rec += b"\0"
    return bytes([len(rec)]) + rec[1:]


def fake_exe() -> bytes:
    text = struct.pack("<8I",
                       0x0C004004,   # jal 0x80010010
                       0x00000000,
                       0x03E00008,   # jr $ra
                       0x00000000,
                       0x03E00008,   # 0x80010010: jr $ra
                       0x00000000, 0, 0)
    text = text.ljust(SECTOR, b"\0")
    hdr = bytearray(SECTOR)
    hdr[0:8] = b"PS-X EXE"
    struct.pack_into("<10I", hdr, 0x10, 0x80010000, 0, 0x80010000, len(text), 0, 0, 0, 0, 0x801FFFF0, 0)
    hdr[0x4C:0x4C + 20] = b"Synthetic test image"
    return bytes(hdr) + text


def build_iso() -> tuple[bytes, dict[str, bytes]]:
    cnf = b"BOOT = cdrom:\\TEST.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n"
    exe = fake_exe()
    files = {"SYSTEM.CNF": cnf, "TEST.EXE": exe}
    root_lba, cnf_lba, exe_lba = 18, 19, 20
    total = exe_lba + len(exe) // SECTOR
    root = dirrec(b"\0", root_lba, SECTOR, True) + dirrec(b"\1", root_lba, SECTOR, True)
    root += dirrec(b"SYSTEM.CNF;1", cnf_lba, len(cnf), False)
    root += dirrec(b"TEST.EXE;1", exe_lba, len(exe), False)
    pvd = bytearray(SECTOR)
    pvd[0:7] = b"\x01CD001\x01"
    pvd[40:72] = b"KDTOOL_TEST".ljust(32)
    pvd[80:88] = both32(total)
    pvd[120:124] = both16(1)
    pvd[124:128] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[156:190] = dirrec(b"\0", root_lba, SECTOR, True)
    pvd[881] = 1
    term = bytearray(SECTOR)
    term[0:7] = b"\xffCD001\x01"
    img = bytes(16 * SECTOR) + bytes(pvd) + bytes(term) + root.ljust(SECTOR, b"\0")
    img += cnf.ljust(SECTOR, b"\0") + exe
    assert len(img) == total * SECTOR
    return img, files


def to_bin(iso: bytes) -> bytes:
    out = bytearray()
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    for lba in range(len(iso) // SECTOR):
        a = lba + 150
        msf = bytes(int(str(x), 16) for x in (a // 4500, a // 75 % 60, a % 75))  # BCD
        out += sync + msf + b"\x02" + b"\0\0\x08\0\0\0\x08\0" + iso[lba * SECTOR:(lba + 1) * SECTOR] + bytes(280)
    return bytes(out)


def run(kd: str, *args: str) -> str:
    r = subprocess.run([kd, *args], capture_output=True)
    out = r.stdout.decode("utf-8", "replace") + r.stderr.decode("utf-8", "replace")
    if r.returncode != 0:
        raise AssertionError(f"kdtool {' '.join(args)} -> exit {r.returncode}\n{out}")
    return out


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    kd = str(Path(sys.argv[1]).resolve())
    iso, files = build_iso()
    failures = 0
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "test.iso").write_bytes(iso)
        (t / "test.bin").write_bytes(to_bin(iso))
        (t / "test.exe.bin").write_bytes(files["TEST.EXE"])
        checks = []
        for img in ("test.iso", "test.bin"):
            p = str(t / img)
            checks += [
                (f"info {img}", lambda p=p: ("KDTOOL_TEST" in (o := run(kd, "info", p)) and "TEST.EXE" in o, o)),
                (f"ls {img}", lambda p=p: ("SYSTEM.CNF" in (o := run(kd, "ls", p)), o)),
            ]
            for name, data in files.items():
                out = t / f"{img}.{name}"
                checks.append((f"extract {name} from {img}",
                               lambda p=p, name=name, data=data, out=out:
                               (run(kd, "extract", p, name, str(out)) is not None and out.read_bytes() == data, "bytes differ")))
            dump = t / f"dump_{img}"
            checks.append((f"dump {img}", lambda p=p, dump=dump: (
                run(kd, "dump", p, str(dump)) is not None and (dump / "SYSTEM.CNF").read_bytes() == files["SYSTEM.CNF"], "dump mismatch")))
        exe = str(t / "test.exe.bin")
        checks.append(("exe", lambda: ("0x80010000" in (o := run(kd, "exe", exe)) and "Synthetic test image" in o, o)))
        checks.append(("funcs", lambda: ("80010010" in (o := run(kd, "funcs", exe)).upper(), o)))
        bad = t / "bad.exe"
        bad.write_bytes(b"\0" * 4096)
        checks.append(("exe rejects non-EXE",
                       lambda: (subprocess.run([kd, "exe", str(bad)], capture_output=True).returncode != 0, "accepted garbage")))
        for name, fn in checks:
            try:
                ok, detail = fn()
            except Exception as e:  # noqa: BLE001
                ok, detail = False, str(e)
            print(f"{'ok  ' if ok else 'FAIL'} {name}")
            if not ok:
                failures += 1
                print("     " + str(detail).strip().replace("\n", "\n     ")[:1500])
    print(f"kdtool tests: {len(checks) - failures}/{len(checks)} passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
