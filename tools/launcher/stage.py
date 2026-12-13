"""Copia o launcher e a arte para a pasta de jogo (padrão: dist/KoudelkaPC).

Uso: python tools/launcher/stage.py [pasta_destino]

Os fundos são imagens originais em packaging/launcher_bg/bg_<pagina>.jpg
(geradas por IA para este projeto, sem arte do jogo, e por isso podem ir no
pacote do jogador). O emblema é o ícone gerado
por make_icon.py.
"""
import shutil
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
BG_DIR = ROOT / "packaging" / "launcher_bg"


def main():
    dst = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist" / "KoudelkaPC"
    exe = ROOT / "build" / "launcher" / "Koudelka Launcher.exe"
    if not exe.exists():
        sys.exit("compile antes: cmake --build build/launcher")
    out = dst / "assets" / "launcher"
    out.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, dst / exe.name)
    for src in sorted(BG_DIR.glob("bg_*.jpg")):
        im = Image.open(src).convert("RGB")
        im.thumbnail((1920, 1920), Image.LANCZOS)
        im.save(out / src.name, quality=88)
    icon = ROOT / "packaging" / "icon" / "koudelka.png"
    if icon.exists():
        Image.open(icon).resize((192, 192), Image.LANCZOS).save(out / "emblem.png")
    print("ok", dst)


if __name__ == "__main__":
    main()
