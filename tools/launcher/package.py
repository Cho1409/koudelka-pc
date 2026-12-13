"""Monta o pacote do jogador: launcher + compilador + código-fonte, sem nada do jogo.

Uso: python tools/launcher/package.py [pasta_destino] [--with-art] [--zip]

O jogador abre "Koudelka Launcher.exe", aponta o disco dele e o launcher
recompila o jogo no PC dele (como o Dino Crisis Modern Edition). O pacote leva:

  Koudelka Launcher.exe          o launcher (com o assistente de instalação)
  assets/launcher/               emblema (e fundos, só com --with-art)
  setup/toolchain/               llvm-mingw + cmake + ninja + python (retcomm cmake-clang-v1)
  setup/source/                  este repositório e os submódulos, via git archive (HEAD)
  setup/deps/libwebp/            código do libwebp, para compilar sem internet
  setup/kdtool.exe               converte CHD em BIN/CUE
  setup/bin/git.exe              stub: as ferramentas pedem a revisão do git e aceitam "nogit"

Nenhum disco, BIOS, EXE do jogo ou C gerado entra no pacote. O código-fonte é o
do commit atual (HEAD): faça commit antes de empacotar.
"""
import io
import os
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIP_TOOLCHAIN = ("aarch64-", "arm64ec-", "armv7-", "i686-")
FORBIDDEN = (".cue", ".chd", ".iso", ".mcd", ".mcr")


def git_archive(repo: Path, dest: Path):
    data = subprocess.run(["git", "-C", str(repo), "archive", "--format=tar", "HEAD"],
                          check=True, capture_output=True).stdout
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(dest, filter="data")


def copy_source(dest: Path):
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    git_archive(ROOT, dest)
    subs = subprocess.run(["git", "-C", str(ROOT), "submodule", "foreach", "--recursive", "--quiet",
                           "echo $displaypath"], check=True, capture_output=True, text=True).stdout.split()
    for sub in subs:
        print("  submódulo", sub)
        git_archive(ROOT / sub, dest / sub)
    # Recusa qualquer dado de jogo que tenha escapado para o nosso código (os
    # submódulos são públicos e têm só fixtures sintéticas).
    subdirs = [dest / s for s in subs]
    for p in dest.rglob("*"):
        if not p.is_file() or any(d in p.parents for d in subdirs):
            continue
        big_bin = p.suffix.lower() == ".bin" and p.stat().st_size > 8 * 1024 * 1024  # imagem de disco
        if p.suffix.lower() in FORBIDDEN or big_bin or p.name.upper().startswith("SLUS_"):
            sys.exit(f"arquivo proibido no pacote: {p}")


def copy_toolchain(dest: Path):
    src = Path(os.environ.get("PSXRECOMP_TOOLCHAIN_DIR",
                              Path.home() / ".local/share/retcomm/toolchains/cmake-clang-v1/latest"))
    stamp = src / "retcomm-toolchain.json"
    if (dest / "retcomm-toolchain.json").exists() and \
            (dest / "retcomm-toolchain.json").read_bytes() == stamp.read_bytes():
        print("  toolchain já está no pacote")
        return
    if dest.exists():
        shutil.rmtree(dest)
    ignore = lambda d, names: [n for n in names if Path(d) == src and n.startswith(SKIP_TOOLCHAIN)]
    shutil.copytree(src, dest, ignore=ignore)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dst = Path(args[0]) if args else ROOT / "dist" / "KoudelkaPC_Setup"
    launcher = ROOT / "build" / "launcher" / "Koudelka Launcher.exe"
    kdtool = ROOT / "build" / "kdtool" / "kdtool.exe"
    webp = ROOT / "build" / "release" / "_deps" / "psx_libwebp-src"
    for need in (launcher, kdtool, webp):
        if not need.exists():
            sys.exit(f"falta {need} (compile o launcher, o kdtool e um build de release antes)")
    setup = dst / "setup"
    setup.mkdir(parents=True, exist_ok=True)
    print("launcher e kdtool")
    shutil.copy2(launcher, dst / launcher.name)
    shutil.copy2(kdtool, setup / "kdtool.exe")
    (setup / "bin").mkdir(exist_ok=True)
    shutil.copy2(ROOT / "build" / "launcher" / "git.exe", setup / "bin" / "git.exe")
    art = dst / "assets" / "launcher"
    art.mkdir(parents=True, exist_ok=True)
    from PIL import Image
    Image.open(ROOT / "packaging/icon/koudelka.png").resize((192, 192), Image.LANCZOS).save(art / "emblem.png")
    if "--with-art" in sys.argv:
        # Fundos com a arte local de Koudelka_Art: só para uso pessoal, não distribua.
        subprocess.run([sys.executable, str(ROOT / "tools/launcher/stage.py"), str(dst)], check=True)
    print("código-fonte (HEAD)")
    copy_source(setup / "source")
    print("libwebp")
    if (setup / "deps" / "libwebp").exists():
        shutil.rmtree(setup / "deps" / "libwebp")
    shutil.copytree(webp, setup / "deps" / "libwebp", ignore=shutil.ignore_patterns(".git"))
    print("toolchain")
    copy_toolchain(setup / "toolchain")
    if "--zip" in sys.argv:
        print("zip")
        shutil.make_archive(str(dst), "zip", dst.parent, dst.name)
    print("ok", dst)


if __name__ == "__main__":
    main()
