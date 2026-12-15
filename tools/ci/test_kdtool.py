#!/usr/bin/env python3
"""kdtool tests on synthetic images (no game data needed).

Builds a tiny ISO9660 volume with SYSTEM.CNF and a fake PS-X EXE, as both a
2048-byte .iso and a 2352-byte Mode2 .bin, then runs kdtool on them.

    python tools/ci/test_kdtool.py <path/to/kdtool.exe>
"""
from __future__ import annotations

import json
import struct
import subprocess
import sys
import shutil
import uuid
from contextlib import contextmanager
import zlib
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


def fake_mdt() -> bytes:
    # Tag 7 deliberately differs from the CLUT index. The first tile is shared.
    palette = struct.pack("<4H", 0, 31, 0x83E0, 0x7C00).ljust(512, b"\0")
    page = bytearray([1]) * 32768
    page[16:18], page[32:34], page[48] = (0, 2), (3, 2), 2
    tail = bytearray(0xB0)
    struct.pack_into("<HH", tail, 4, 320, 240)
    tail += struct.pack("<HH", 2, 1)
    tail += struct.pack("<HHB3xHH4x", 1, 1, 0, 9, 5)
    tail += struct.pack("<IIIH2x", 9, 7000, 0x010207, 3)
    for u, x in [(16, 0), (32, 16), (48, -1)]:
        tail += struct.pack("<BBBxhh", 0, u, 0, x, 0)
    tail += struct.pack("<IIIH2x", 4, 8000, 7, 1)
    tail += struct.pack("<BBBxhh", 0, 16, 0, 32, 0)
    data = b"KMC\x07" + palette + struct.pack("<IIB3xI", 128, 256, 8, len(page)) + page + tail
    section = struct.pack("<H2sIBB2s", 1, b"MK", len(data), 1, 1, b"\xab\xab") + data
    header = struct.pack("<4sIB3sII", b"mdt0", 64 + len(section), 8, b"ZZZ", 76, len(section))
    return header.ljust(76, b"\0") + section


def png_row(path: Path, width: int, height: int) -> bytes:
    # Only the first RGBA scanline is needed. Above and above-left are zero
    # for every filter, so Paeth reduces to Sub. No Pillow dependency in CI.
    data = path.read_bytes()
    assert data[16:29] == struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0), path
    compressed = bytearray()
    pos = 8
    while pos < len(data):
        size, kind = struct.unpack_from(">I4s", data, pos)
        if kind == b"IDAT":
            compressed += data[pos + 8:pos + 8 + size]
        pos += size + 12
    raw = zlib.decompress(compressed)
    assert len(raw) == (width * 4 + 1) * height, path
    row = bytearray(raw[1:1 + width * 4])
    for i in range(4, len(row)):
        left = row[i - 4]
        row[i] = (row[i] + (0, left, 0, left // 2, left)[raw[0]]) % 256
    return bytes(row)


def test_background(kd: str, t: Path) -> tuple[bool, str]:
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    def write_png(path: Path, row: bytes, height: int) -> None:
        header = struct.pack(">IIBBBBB", len(row) // 4, height, 8, 6, 0, 0, 0)
        encoded = zlib.compress((b"\0" + row) * height)
        path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", encoded) + chunk(b"IEND", b""))

    source = t / "disco \u65e5\u672c"
    source.mkdir()
    (source / "test.bin").write_bytes((t / "test.bin").read_bytes())
    cue = source / "sample.cue"
    cue.write_text('FILE "test.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n', encoding="ascii")
    extracted, up, out = t / "extração 日本", t / "HD", t / "pack"
    run(kd, "bg-extract", str(cue), str(extracted))
    room = extracted / "ROOM"
    view = json.loads((room / "view.json").read_bytes())
    assert view["pages"] == view["cluts"] == 1 and len(view["tiles"]) == 4, view.keys()
    assert any(dict(group=9, depth=7000, page=0, u=48, v=0, x=-1, y=0, clut=7, blend=2,
                    semi=1).items() <= tile.items() for tile in view["tiles"]), view["tiles"]
    assert (room / "layer_bg.png").stat().st_size < 320 * 240, "sparse PNG should compress"
    bg = png_row(room / "layer_bg.png", 320, 240)
    fg = png_row(room / "layer_9.png", 320, 240)
    assert bg[:4] == bg[128:132] == bytes(4) and bg[132:136] == bytes((0, 255, 0, 255)), "background"
    assert fg[64:68] == bytes((0, 0, 255, 255)) and fg[128:132] == bytes(4), "overlay"

    # Deliberately supply zero alpha even over occupied texels. Leave layer 9 absent.
    (up / "ROOM").mkdir(parents=True)
    pixel = bytes((100, 90, 80, 0))
    write_png(up / "ROOM/layer_bg.png", bytes(64 * 4) + pixel * (640 - 64), 480)
    # Distinguish nearest-neighbour fallback from simply leaving native RGB in the atlas.
    marker = bytes((12, 34, 56, 255))
    write_png(room / "layer_9.png", fg[:64] + marker + fg[68:], 240)
    pack = ("bg-pack", str(extracted), str(up), str(out), "--scale")
    assert "1 tiles" in run(kd, *pack, "2"), "skipped tile count"
    suffix = "8D3305ADC3CDAD21-C94E52DE3EDFCA8D-64x256-0-0-128x256-P0-255.png"
    assert {p.name for p in out.glob("*.png")} == {f"texupload-{m}-{suffix}" for m in ("P8", "STP8")}, "names"
    for mode, alpha in [("P8", 255), ("STP8", 143)]:
        row = png_row(out / f"texupload-{mode}-{suffix}", 256, 512)
        green = bytes((0, 255, 0, alpha))
        assert row[128:144] == bytes(8) + (pixel[:3] + bytes([alpha])) * 2, f"{mode} mask/priority"
        assert row[256:272] == marker * 2 + green * 2, f"{mode} fallback"
        assert row[384:392] == green * 2, f"{mode} clipped tile"
    for scale in ("0", "17", "2x"):
        assert subprocess.run([kd, *pack, scale], capture_output=True).returncode != 0, scale
    write_png(up / "ROOM/layer_bg.png", pixel * 320, 240)
    assert subprocess.run([kd, *pack, "2"], capture_output=True).returncode != 0, "wrong dimensions"
    (room / "native.bin").write_bytes(bytes(32768 + 512))
    assert subprocess.run([kd, *pack, "1"], capture_output=True).returncode != 0, "bad native hash"
    return True, ""


def build_iso() -> tuple[bytes, dict[str, bytes]]:
    cnf = b"BOOT = cdrom:\\TEST.EXE;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n"
    exe = fake_exe()
    files = {"SYSTEM.CNF": cnf, "TEST.EXE": exe}
    root_lba, cnf_lba, exe_lba = 18, 19, 20
    total = exe_lba + len(exe) // SECTOR
    mdt = fake_mdt()
    mdt_lba, sub_lba, file_lba = total, total + 1, total + 2
    total = file_lba + (len(mdt) + SECTOR - 1) // SECTOR
    root = dirrec(b"\0", root_lba, SECTOR, True) + dirrec(b"\1", root_lba, SECTOR, True)
    root += dirrec(b"SYSTEM.CNF;1", cnf_lba, len(cnf), False)
    root += dirrec(b"TEST.EXE;1", exe_lba, len(exe), False)
    root += dirrec(b"MDT", mdt_lba, SECTOR, True)
    folder = dirrec(b"\0", mdt_lba, SECTOR, True) + dirrec(b"\1", root_lba, SECTOR, True)
    folder += dirrec(b"SUB", sub_lba, SECTOR, True)
    sub = dirrec(b"\0", sub_lba, SECTOR, True) + dirrec(b"\1", mdt_lba, SECTOR, True)
    sub += dirrec(b"ROOM.MDT;1", file_lba, len(mdt), False)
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
    img += folder.ljust(SECTOR, b"\0") + sub.ljust(SECTOR, b"\0") + mdt.ljust((total - file_lba) * SECTOR, b"\0")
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


def str_frame(number: int, luma: int | None = None) -> list[bytes]:
    def block(dc: int, ac: str = "") -> str:
        return f"{dc & 1023:010b}" + ac + "10"

    # Cr, Cb, Y1..Y4. Only the first macroblock of frame 2 has AC.
    flat = block(128) + block(-64) + block(0) * 4
    special = block(0) * 2 + block(0, "110" + "000001" + f"{-12 & 1023:016b}")
    special += block(0, "00000000000111110") + block(0) * 2
    # Vary both axes to detect transposed macroblocks and signature cells.
    rest = "".join(block(0) * 2 + block(4 * (3 * (i // 15) - i % 15)) * 4
                   for i in range(1, 300))
    bits = flat * 300 if number == 1 else special + rest
    if luma is not None:  # plain grey frame: 4 steps of DC are one level of luma
        bits = (block(0) * 2 + block(luma) * 4) * 300
    bits += "0111111111"
    bits += "0" * (-len(bits) % 32)
    header = struct.pack("<4H", 1824, 0x3800, 8, 2)
    data = header + b"".join(struct.pack("<H", int(bits[i:i+16], 2))
                            for i in range(0, len(bits), 16))
    return [(struct.pack("<4H2I2H", 0x160, 0x8001, i, 2, number, len(data), 320, 240)
             + header + bytes(4) + data[i*2016:(i+1)*2016]).ljust(SECTOR, b"\0")
            for i in range(2)]


def native_rgb(path: Path) -> bytes:
    # The minimal writer emits one IDAT and unfiltered RGB scanlines.
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack_from(">IIBB", data, 16) == (320, 240, 8, 2)
    size, tag = struct.unpack_from(">I4s", data, 33)
    assert tag == b"IDAT"
    rows = zlib.decompress(data[41:41+size])
    assert len(rows) == 961 * 240 and not any(rows[::961])
    return b"".join(rows[i+1:i+961] for i in range(0, len(rows), 961))


def signature(rgb: bytes) -> bytes:
    y = [(77*r + 150*g + 29*b) // 256 for r, g, b in struct.iter_unpack("BBB", rgb)]
    return bytes(sum(sum(y[i:i+20]) for i in range(start, start+6400, 320)) // 400
                 for start in (row*6400 + col*20 for row in range(12) for col in range(16)))


def check_fmv(kd: str, t: Path) -> tuple[bool, str]:
    t.mkdir()
    iso = bytearray(build_iso()[0][:18*SECTOR])
    iso[16*SECTOR+80:16*SECTOR+88] = both32(27)
    iso += dirrec(b"MOVIE", 19, SECTOR, True).ljust(SECTOR, b"\0")
    iso += dirrec(b"TEST.STR;1", 20, 7*SECTOR, False).ljust(SECTOR, b"\0")
    a, b = str_frame(1), str_frame(2)
    raw = bytearray(to_bin(iso + a[0] + a[0] + a[1] + b[0] + b[1] + bytes(2*SECTOR)))
    for offset in (18, 22):
        raw[21*2352+offset] = 0x24  # XA sector with misleading video payload
    disc = t / "v\u00eddeo \u661f.bin"
    disc.write_bytes(raw)
    cue = disc.with_suffix(".cue")
    cue.write_text(f'FILE "{disc.name}" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:00:00\n',
                   encoding="utf-8")
    out, hd, root = t / "out", t / "HD frames", t / "pack"
    # --raw keeps the exact PS1 output that the asserts below check.
    run(kd, "fmv-extract", str(cue), str(out), "--movie", "TEST", "--raw")
    movie = out / "TEST"
    assert json.loads((movie / "movie.json").read_bytes()) == dict(
        name="TEST", lba_lo=20, lba_hi=26, fps_num=15, fps_den=1, width=320, height=240, frames=2)
    assert (movie / "frames.csv").read_text().splitlines() == [
        "frame,first_lba,last_lba", "0,20,22", "1,23,24"]
    src = [movie / "frames" / f"{i:06}.png" for i in range(2)]
    first, second = map(native_rgb, src)
    assert first == bytes([173, 111, 100]) * (320*240), first[:3]
    assert second[:3] == bytes([97]*3), second[:3]
    assert second[7*960:7*960+3] == bytes([164]*3), second[7*960:7*960+3]
    # 16-bit VLC (run 27, level 1) places the coefficient at horizontal frequency 7.
    assert second[24:27] == bytes([129]*3), second[24:27]
    assert second[16*3] == 131 and second[16*960] == 127
    # The default clean-up (deblocking, smooth chroma) keeps cell averages close,
    # because the runtime recognises frames by a coarse luma signature.
    clean = t / "clean"
    run(kd, "fmv-extract", str(cue), str(clean), "--movie", "TEST")
    soft = native_rgb(clean / "TEST" / "frames" / "000001.png")
    assert soft != second
    assert max(abs(a - b) for a, b in zip(signature(soft), signature(second))) <= 2
    hd.mkdir()
    for i in range(3):
        (hd / f"{i:06}.png").write_bytes(src[i % 2].read_bytes())
    args = ["fmv-pack", str(movie), str(hd), str(root), "--sub", "2", "--lba-delay", "1", "--lba-offset", "0",
            "--quality", "94"]
    missing = subprocess.run([kd, *args], capture_output=True)
    assert missing.returncode and b"000003" in missing.stderr
    (hd / "000003.png").write_bytes(src[1].read_bytes())
    run(kd, *args)
    jpg = root / "TEST" / "frames"
    for i in range(4):
        data = (jpg / f"{i:06}.jpg").read_bytes()
        assert data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9")
    (hd / "000003.png").unlink()
    (hd / "000003.jpg").write_bytes((jpg / "000003.jpg").read_bytes())
    run(kd, *args)
    assert (root / "liste.txt").read_text().splitlines() == ["TEST"]
    header = struct.pack("<8s14I", b"FMVHD003", 2, 16, 12, 2, 15, 1, 320, 240, 320, 240, 0, 0, 20, 26)
    expected = header + signature(first) + signature(second) + struct.pack("<2i", 23, 26)
    assert (root / "TEST" / "index.bin").read_bytes() == expected
    # Default: the measured 24-sector presentation delay.
    run(kd, *args[:6])
    assert (root / "TEST" / "index.bin").read_bytes()[-8:] == struct.pack("<2i", 44, 47)
    # A second sector cannot increase the chunk count or index outside the buffer.
    struct.pack_into("<HH", raw, 22*2352+24+4, 2, 3)
    disc.write_bytes(raw)
    bad = subprocess.run([kd, "fmv-extract", str(disc), str(t / "bad")], capture_output=True)
    assert bad.returncode and not (t / "bad" / "TEST" / "movie.json").exists()
    struct.pack_into("<HH", raw, 22*2352+24+4, 1, 2)
    raw[20*2352+24+32+8:20*2352+24+32+10] = bytes(2)
    disc.write_bytes(raw)
    bad = subprocess.run([kd, "fmv-extract", str(disc), str(t / "bad")], capture_output=True)
    assert bad.returncode and b"MDEC" in bad.stderr
    return True, ""


@contextmanager
def test_folder():
    # Inherit the workspace ACL. On Windows a private 0700 temp directory
    # can deny access to the restricted token running this same test.
    path = Path(__file__).resolve().parents[2] / "build" / ("synthetic-" + uuid.uuid4().hex)
    path.mkdir(parents=True)
    try:
        yield path
    finally:
        shutil.rmtree(path)


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    kd = str(Path(sys.argv[1]).resolve())
    iso, files = build_iso()
    failures = 0
    with test_folder() as t:
        (t / "test.iso").write_bytes(iso)
        (t / "test.bin").write_bytes(to_bin(iso))
        (t / "test.exe.bin").write_bytes(files["TEST.EXE"])
        checks = [("fmv-extract / fmv-pack", lambda: check_fmv(kd, t / "FMV \u65e5 teste"))]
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
        checks.append(("bg-extract + bg-pack", lambda: test_background(kd, t)))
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
