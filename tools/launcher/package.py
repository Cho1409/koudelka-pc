"""Monta o pacote do jogador: launcher + compilador + código-fonte, sem nada do jogo.

Uso: python tools/launcher/package.py [pasta_destino] [--zip] [--webp <pasta>]

  --zip    também gera dist/KoudelkaPC-v<VERSION>-Windows-x64.zip (o arquivo do
           release no GitHub, no formato que o RecompLauncher instala)
  --webp   código do libwebp já extraído. Sem ele, usa o de build/release/_deps
           ou baixa o tarball fixado em psxrecomp/third_party/deps.manifest
           (o workflow de release roda sem disco, então sem build do jogo)

O jogador abre "Koudelka Launcher.exe", aponta o disco dele e o launcher
recompila o jogo no PC dele (como o Dino Crisis Modern Edition). O pacote leva:

  Koudelka Launcher.exe          o launcher (com o assistente de instalação)
  assets/launcher/               emblema e fundos originais
  setup/toolchain/               llvm-mingw + cmake + ninja + python (retcomm cmake-clang-v1)
  setup/source/                  este repositório e os submódulos, via git archive (HEAD)
  setup/deps/libwebp/            código do libwebp, para compilar sem internet
  setup/kdtool.exe               converte CHD e gera os pacotes HD no PC do jogador
  setup/bin/git.exe              stub: as ferramentas pedem a revisão do git e aceitam "nogit"
  recomplauncher.json            manifesto do RecompLauncher (instala, recompila e abre o jogo)

Nenhum disco, BIOS, EXE do jogo ou C gerado entra no pacote. O código-fonte é o
do commit atual (HEAD): faça commit antes de empacotar.
"""
import hashlib
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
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


# O que o build do jogador (title.py build, x86_64, sem testes nem depurador)
# nunca usa. Padrões fnmatch relativos à pasta podada; um diretório que casa sai
# inteiro. Medido no zip da v0.2.0: ~100 MB comprimidos a menos.
PRUNE_TOOLCHAIN = (
    # depurador, LSP, analisadores e utilitários de inspeção
    "bin/liblldb*", "bin/lldb*", "bin/clangd*", "bin/clang-tidy*", "bin/clang-format*",
    "bin/clang-query*", "bin/clang-doc*", "bin/clang-include*", "bin/clang-apply*",
    "bin/clang-change*", "bin/clang-move*", "bin/clang-reorder*", "bin/clang-pseudo*",
    "bin/find-all-symbols*", "bin/modularize*", "bin/pp-trace*",
    "bin/llvm-readelf*", "bin/llvm-readobj*", "bin/llvm-objdump*", "bin/llvm-pdbutil*",
    "bin/llvm-cov*", "bin/llvm-profdata*", "bin/llvm-symbolizer*", "bin/llvm-addr2line*",
    "bin/llvm-dwarfdump*", "bin/llvm-mca*", "bin/llvm-cxxfilt*", "bin/llvm-strings*",
    "bin/llvm-size*", "bin/ccache*", "bin/mingw32-make*",
    "bin/libclang_rt.asan_dynamic*",
    # atalhos e arquivos de outras arquiteturas (só compilamos x86_64)
    "bin/aarch64-*", "bin/arm64ec-*", "bin/armv7-*", "bin/i686-*", "bin/*uwp-*",
    "aarch64-w64-mingw32", "arm64ec-w64-mingw32", "armv7-w64-mingw32", "i686-w64-mingw32",
    # runtimes do clang para Linux, sanitizers, fuzzers e outras arquiteturas
    "lib/clang/*/lib/linux",
    "lib/clang/*/lib/windows/*fuzzer*", "lib/clang/*/lib/windows/*san*",
    "lib/clang/*/lib/windows/*memprof*", "lib/clang/*/lib/windows/*i386*",
    "lib/clang/*/lib/windows/*aarch64*", "lib/clang/*/lib/windows/*arm*",
    "lib/libscanbuild", "lib/libear",
    # Python embutido: só a biblioteca padrão que os scripts usam
    "python/Lib/site-packages/pip*", "python/Lib/ensurepip", "python/Lib/idlelib",
    "python/Lib/tkinter", "python/Lib/turtledemo", "python/Lib/test", "python/Lib/unittest/test",
    "python/Lib/lib2to3", "python/Lib/pydoc_data", "python/tcl", "python/DLLs/tcl86t.dll",
    "python/DLLs/tk86t.dll", "python/DLLs/_tkinter.pyd", "python/Scripts/pip*",
    "**/__pycache__",
    # documentação
    "share/doc", "share/man", "share/cmake-*/Help",
)
PRUNE_SOURCE = (
    # psxrecomp: compilador de overlays em tempo de execução (usamos
    # static_overlays = true), docs, CI e arquivos de teste do ELFIO
    "psxrecomp/overlay_toolchain", "psxrecomp/docs", "psxrecomp/.github",
    "psxrecomp/recompiler/lib/ELFIO/tests", "psxrecomp/recompiler/lib/ELFIO/examples",
    # recomp-ui: arte de PS2, que nenhum alvo do cmake usa
    "recomp-ui/assets/consoles/ps2",
)
PRUNE_WEBP = ("webp_js", "examples/*.webp", "examples/*.png", "doc", "swig", "android",
              "ios", "xcframeworkbuild.sh", "gradle", "build.gradle", "gradlew*")


def prune(root: Path, patterns) -> int:
    """Apaga o que casa com os padrões e devolve quantos bytes saíram."""
    freed = 0
    for pat in patterns:
        for p in sorted(root.glob(pat), key=lambda x: len(x.parts), reverse=True):
            if not p.exists():
                continue
            if p.is_dir() and not p.is_symlink():
                freed += sum(f.stat().st_size for f in p.rglob("*") if f.is_file())
                shutil.rmtree(p)
            else:
                freed += p.stat().st_size
                p.unlink()
    return freed


def fetch_webp(dest: Path) -> Path:
    """Baixa e confere (SHA-256) o libwebp fixado pelo psxrecomp."""
    manifest = ROOT / "psxrecomp" / "third_party" / "deps.manifest"
    for line in manifest.read_text(encoding="utf-8").splitlines():
        f = line.split()
        if len(f) >= 4 and f[0] == "psx_libwebp":
            name, sha, url = f[1], f[2], f[3]
            break
    else:
        sys.exit(f"psx_libwebp não está em {manifest}")
    print("  baixando", url)
    data = urllib.request.urlopen(url, timeout=120).read()
    if hashlib.sha256(data).hexdigest() != sha:
        sys.exit(f"SHA-256 do {name} não confere")
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(dest, filter="data")
    tops = [p for p in dest.iterdir()]
    return tops[0] if len(tops) == 1 and tops[0].is_dir() else dest


def player_zip(dst: Path, archive: Path, artwork: list[str]):
    """Zip com uma pasta no topo, compressão máxima e ordem estável. Mesmo se o
    launcher já rodou no destino (jogo compilado, ferramentas HD baixadas), só
    leva os componentes do setup."""
    files = ["Koudelka Launcher.exe", "recomplauncher.json", "setup/kdtool.exe",
             "setup/bin/git.exe", "assets/launcher/emblem.png"]
    files.extend("assets/launcher/" + name for name in artwork)
    archive.unlink(missing_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for name in files:
            out.write(dst / name, f"{dst.name}/{name}")
        for tree in ("setup/toolchain", "setup/deps/libwebp", "setup/source"):
            for path in sorted((dst / tree).rglob("*")):
                if path.is_file():
                    out.write(path, path.relative_to(dst.parent))


def main():
    argv = sys.argv[1:]
    webp_arg = None
    if "--webp" in argv:
        i = argv.index("--webp")
        webp_arg = Path(argv[i + 1])
        del argv[i:i + 2]
    args = [a for a in argv if not a.startswith("--")]
    dst = Path(args[0]) if args else ROOT / "dist" / "KoudelkaPC_Setup"
    launcher = ROOT / "build" / "launcher" / "Koudelka Launcher.exe"
    kdtool = ROOT / "build" / "kdtool" / "kdtool.exe"
    webp = webp_arg or ROOT / "build" / "release" / "_deps" / "psx_libwebp-src"
    if not webp.exists():
        webp = fetch_webp(Path(tempfile.mkdtemp(prefix="kpc-webp-")))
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
    backgrounds = sorted((ROOT / "packaging/launcher_bg").glob("bg_*.jpg"))
    for bg in backgrounds:
        shutil.copy2(bg, art / bg.name)
    shutil.copy2(ROOT / "recomplauncher.json", dst / "recomplauncher.json")
    print("código-fonte (HEAD)")
    copy_source(setup / "source")
    print("libwebp")
    if (setup / "deps" / "libwebp").exists():
        shutil.rmtree(setup / "deps" / "libwebp")
    shutil.copytree(webp, setup / "deps" / "libwebp", ignore=shutil.ignore_patterns(".git"))
    print("toolchain")
    copy_toolchain(setup / "toolchain")
    print("removendo o que o build não usa")
    freed = prune(setup / "toolchain", PRUNE_TOOLCHAIN)
    freed += prune(setup / "source", PRUNE_SOURCE)
    freed += prune(setup / "deps" / "libwebp", PRUNE_WEBP)
    print(f"  {freed / 1e6:.0f} MB a menos")
    if "--zip" in sys.argv:
        version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
        out = dst.parent / f"KoudelkaPC-v{version}-Windows-x64.zip"
        print("zip", out.name)
        player_zip(dst, out, [bg.name for bg in backgrounds])
    print("ok", dst)


if __name__ == "__main__":
    main()
