"""Copia o launcher e a arte para a pasta de jogo (padrão: dist/KoudelkaPC).

Uso: python tools/launcher/stage.py [pasta_destino]

A arte de fundo vem de Koudelka_Art/ (material de referência local do Adso,
fora do git). Cada página tem um fundo; as imagens são reduzidas para 1920 px
e gravadas em assets/launcher/bg_<pagina>.jpg. O emblema é o ícone gerado
por make_icon.py.
"""
import shutil
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "Koudelka_Art"
# página -> arquivo em Koudelka_Art (o primeiro que existir)
BACKGROUNDS = {
    "home": ["r2_6b438eb2-6a53-4123-ba6c-bb513a342a6e.jpg"],
    "discs": ["356902-koudelka-wallpaper.jpg"],
    "saves": ["357079-koudelka-wallpaper.jpg"],
    "video": ["r2_e1c1f6f7-39ab-4e89-9b68-7b07d3edcdbc.jpg"],
    "sound": ["r2_51191ca7-5b09-44a4-adac-2ba777439dc9.jpg"],
    "controls": ["354498-koudelka-wallpaper.jpg"],
    "cheats": ["353459-koudelka-wallpaper.jpg"],
    "mods": ["354093-koudelka-wallpaper.jpg"],
    "install": ["353711-koudelka-wallpaper.jpg"],
    "about": ["353579-koudelka-wallpaper.jpg"],
}


def main():
    dst = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "dist" / "KoudelkaPC"
    exe = ROOT / "build" / "launcher" / "Koudelka Launcher.exe"
    if not exe.exists():
        sys.exit("compile antes: cmake --build build/launcher")
    out = dst / "assets" / "launcher"
    out.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, dst / exe.name)
    for page, names in BACKGROUNDS.items():
        src = next((ART / n for n in names if (ART / n).exists()), None)
        if not src:
            print("sem arte para", page)
            continue
        im = Image.open(src).convert("RGB")
        im.thumbnail((1920, 1920), Image.LANCZOS)
        im.save(out / f"bg_{page}.jpg", quality=88)
    icon = ROOT / "packaging" / "icon" / "koudelka.png"
    if icon.exists():
        Image.open(icon).resize((192, 192), Image.LANCZOS).save(out / "emblem.png")
    print("ok", dst)


if __name__ == "__main__":
    main()
