"""End-to-end launcher tests using synthetic discs and local stand-ins for GPU tools."""
from __future__ import annotations

import os
import shutil
import struct
import subprocess
import sys
import tomllib
import zipfile
from pathlib import Path

from test_kdtool import SECTOR, both32, build_iso, dirrec, png_row, str_frame, test_folder, to_bin


def movie_disc(frames=(str_frame(1), str_frame(2))) -> bytes:
    sectors = b"".join(b"".join(f) for f in frames)
    count = len(sectors) // SECTOR
    iso = bytearray(build_iso()[0][:18*SECTOR])
    iso[16*SECTOR+80:16*SECTOR+88] = both32(20 + count)
    iso += dirrec(b"MOVIE", 19, SECTOR, True).ljust(SECTOR, b"\0")
    iso += dirrec(b"SC00.STR;1", 20, count*SECTOR, False).ljust(SECTOR, b"\0")
    return to_bin(iso + sectors)


def test(base: Path, launcher: Path, kd: Path):
    game = base / "HD teste 日本"
    setup = game / "setup"
    setup.mkdir(parents=True)
    exe = game / launcher.name
    shutil.copyfile(launcher, exe)
    shutil.copyfile(kd, setup / "kdtool.exe")
    data = base / "dados espaço"
    env = dict(os.environ, RECOMPLAUNCHER_DATA=str(data))
    log = setup / "hdpacks.log"

    def run(*args, ok=True):
        p = subprocess.run([exe, *args], cwd=base, env=env, capture_output=True, timeout=40)
        lines = p.stdout.decode("utf-8").splitlines()
        assert p.returncode == (0 if ok else 1), (args, p.returncode, lines, log.read_text("utf8") if log.exists() else "")
        assert lines and lines[-1].startswith("progress 1") == ok, lines
        for line in lines[:-1]:
            tag, number, _ = line.split(" ", 2)
            assert tag == "progress" and 0 <= float(number) <= 1
        return lines[-1]

    bg, movies = "--build-hd-backgrounds", "--build-hd-movies"
    for args in [(bg, "--scale", "3"), (movies, "--fps", "25"), (movies, "--movie", "../SC00"),
                 (movies, "--upscaler", "simple"), (bg, "--disc", "5"), ("--install-hd-tool", "unknown")]:
        run(*args, ok=False)
    # Never request a real download, including after the maintainer adds the pins.
    pins = (Path(__file__).parents[1] / "launcher/src/hdpacks.hpp").read_text("utf8")
    for tool, size in [("realesrgan", 45474481), ("rife", 431540241)]:
        if f'{size}, ""' in pins:
            assert "SHA-256" in run("--install-hd-tool", tool, ok=False)
            assert not data.exists()

    config = game / "game.toml"
    config.write_text('[game]\ndiscs = ["cenário.cue", "two.bin"]\n', "utf8")
    (game / "cenário.cue").write_text('FILE "星.bin" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:00:00\n', "utf8")
    raw = to_bin(build_iso()[0])
    (game / "星.bin").write_bytes(raw)
    (game / "two.bin").write_bytes(raw.replace(b"KMC\x07\0\0\x1f", b"KMC\x07\0\0\x1e"))
    settings = game / "settings.toml"
    settings.write_text('[video]\ninternal_resolution = "6x"\nrenderer = "vulkan"\n[audio]\nvolume = 77\n')
    simple = [bg, "--scale", "2", "--upscaler", "simple"]
    run(*simple)
    pack = game / "mods/texture-packs/SLUS-01051"
    files = list((pack / "replacements").glob("*.png"))
    assert len(files) == 4
    state = game / "mods/state.toml"
    mod, = tomllib.loads(state.read_text("utf8"))["feature"]
    assert mod["id"] == "hd-textures" and mod["enabled"]
    assert mod["package_id"] == "psx.enhancement.hd-textures"
    assert mod["values"] == dict(dump="false", replacements="true")
    assert Path(mod["resources"]["pack"]) == pack
    cfg = tomllib.loads(settings.read_text())
    assert cfg["video"] == dict(renderer="opengl", internal_resolution="6x") and cfg["audio"]["volume"] == 77
    run(*simple)
    assert log.read_text("utf8").count("Already built") == 2
    files[0].unlink()
    stale, other = setup / "hd-0123ABCD-45EF", setup / "hd-mine"
    for folder in (stale, other):
        folder.mkdir()
        (folder / "x.png").touch()
    run(*simple)
    assert not stale.exists() and (other / "x.png").exists()
    shutil.rmtree(other)
    assert files[0].exists() and log.read_text("utf8").count("Already built") == 1
    assert len(tomllib.loads(state.read_text("utf8"))["feature"]) == 1

    ci = Path(__file__).resolve().parent
    proc = base / "proc.exe"
    subprocess.run(["clang++", "-std=c++17", "-static", ci / "test_proc.cpp",
                    ci.parent / "launcher/src/proc.cpp", "-o", proc], check=True)
    subprocess.run([proc], cwd=base, timeout=6, check=True)

    stub = base / "stub.exe"
    subprocess.run(["clang", "-O1", ci / "hd_stub.c", "-o", stub], check=True)
    for tool in ["realesrgan", "rife"]:
        folder = data / "tools" / tool / "release"
        folder.mkdir(parents=True)
        shutil.copyfile(stub, folder / (tool + "-ncnn-vulkan.exe"))
    settings.write_text('[video]\ninternal_resolution = "1x"\n')
    run(bg, "--disc", "1", "--scale", "2", "--upscaler", "x4plus-anime")
    assert tomllib.loads(settings.read_text())["video"]["internal_resolution"] == "2x"
    rows = [png_row(f, 256, 512) for f in files]
    assert any(row[136:140] == bytes([60, 90, 120, 255]) for row in rows)

    (game / "星.bin").write_bytes(movie_disc())
    (game / "two.bin").write_bytes(movie_disc())
    root = game / "fmv_hd"
    env["FAIL_RIFE"] = "1"
    run(movies, "--fps", "60", ok=False)
    assert not (root / "liste.txt").exists()
    del env["FAIL_RIFE"]
    run(movies, "--scale", "2", "--fps", "60")
    assert log.read_text("utf8").count("fmv-extract") == 1
    assert (root / "liste.txt").read_text().splitlines() == ["SC00"]
    frames = root / "SC00/frames"
    assert sorted(p.name for p in frames.iterdir()) == [f"{i:06}.jpg" for i in range(8)]
    index = root / "SC00/index.bin"
    assert struct.unpack_from("<I", index.read_bytes(), 20)[0] == 4
    run(movies, "--scale", "2", "--fps", "60", "--movie", "SC00")
    assert "fmv-extract" not in log.read_text("utf8")
    run(movies, "--disc", "2", "--movie", "SC00", "--fps", "30", "--upscaler", "x4plus")
    assert len(list(frames.iterdir())) == 4
    env["FAIL_RIFE"] = "1"
    run(movies, "--fps", "60", ok=False)
    assert len(list(frames.iterdir())) == 4  # previous, complete version is still live
    del env["FAIL_RIFE"]
    assert (root / "liste.txt").read_text().splitlines() == ["SC00"]
    (root / "liste.txt").write_text("SC19\n")
    run(movies, "--disc", "1", "--fps", "30", "--upscaler", "x4plus")
    assert "fmv-extract" not in log.read_text("utf8")
    assert (root / "liste.txt").read_text().splitlines() == ["SC19", "SC00"]
    run(movies, "--disc", "1")
    assert len(list(frames.iterdir())) == 2 and "rife-v4.6" not in log.read_text("utf8")
    # Slow motion, a cut after the third frame, then a fade: only the cut holds the
    # earlier frame. The RIFE stand-in paints every output differently.
    grey = [-200, -192, -184, 16, 24, 104, 184, 264]
    (game / "星.bin").write_bytes(movie_disc([str_frame(n + 1, y) for n, y in enumerate(grey)]))
    run(movies, "--disc", "1", "--fps", "60")
    shown = [(frames / f"{i:06}.jpg").read_bytes() for i in range(32)]
    assert [i for i in range(1, 32) if shown[i] == shown[i - 1]] == [9, 10, 11]
    assert not [p for p in setup.glob("hd-*") if p.name != "hd-backgrounds"]
    shutil.copyfile(stub, game / "KoudelkaPC.exe")
    (game / "launcher.ini").write_text("[launcher]\nhd_movies = false\n")
    subprocess.run([exe, "--play"], env=env, check=True, timeout=10)
    # Only package setup inputs, even if the staging folder has been used for play.
    sys.path.insert(0, str(ci.parent / "launcher"))
    from package import player_zip
    for file in ["recomplauncher.json", "setup/bin/git.exe", "assets/launcher/emblem.png",
                 "setup/source/source.c", "setup/toolchain/compiler", "setup/deps/libwebp/lib.c",
                 "recompdata/tools/local.exe"]:
        (game / file).parent.mkdir(parents=True, exist_ok=True)
        (game / file).touch()
    player_zip(game, base / "setup.zip", [])
    with zipfile.ZipFile(base / "setup.zip") as archive:
        files = {s.split("/", 1)[1] for s in archive.namelist()}
        assert "setup/kdtool.exe" in files and "setup/source/source.c" in files
        assert len(files) == 8, files
    print("HD packs: synthetic builds, recovery, cancellation, --play and packaging OK")


if __name__ == "__main__":
    with test_folder() as folder:
        test(folder, Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
