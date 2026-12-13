"""Gera o ícone do Koudelka PC: um "K" gótico dourado e gasto sobre fundo preto.

Uso: python tools/launcher/make_icon.py [saida.ico]

A letra usa a fonte blackletter instalada no Windows (Old English Text MT,
OLDENGL.TTF) só para rasterizar o glifo; a fonte não é copiada para o repo.
O dourado, o relevo e o desgaste são gerados aqui.
"""
import random
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

FONTS = [r"C:\Windows\Fonts\OLDENGL.TTF", r"C:\Windows\Fonts\georgiab.ttf"]
S = 1024  # tamanho de trabalho


def font(size):
    for f in FONTS:
        if Path(f).exists():
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def glyph_mask():
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    f = font(int(S * 0.82))
    l, t, r, b = d.textbbox((0, 0), "K", font=f)
    d.text(((S - (r - l)) / 2 - l, (S - (b - t)) / 2 - t), "K", font=f, fill=255)
    return m


def noise(scale, seed):
    rnd = random.Random(seed)
    n = Image.new("L", (S // scale, S // scale))
    n.putdata([rnd.randint(0, 255) for _ in range(n.width * n.height)])
    return n.resize((S, S), Image.BICUBIC)


def build():
    mask = glyph_mask()
    # Ouro: gradiente vertical claro -> escuro, com variação de "metal batido".
    grad = Image.new("RGB", (1, S))
    stops = [(0.0, (255, 236, 160)), (0.35, (226, 176, 70)), (0.6, (168, 112, 30)),
             (0.8, (214, 160, 58)), (1.0, (110, 66, 16))]
    for y in range(S):
        p = y / (S - 1)
        for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
            if p0 <= p <= p1:
                k = (p - p0) / (p1 - p0)
                grad.putpixel((0, y), tuple(int(a + (b - a) * k) for a, b in zip(c0, c1)))
                break
    gold = grad.resize((S, S))
    hammer = noise(24, 7).filter(ImageFilter.GaussianBlur(6))
    gold = ImageChops.multiply(gold, Image.merge("RGB", [hammer.point(lambda v: 170 + v // 3)] * 3))

    # Relevo: luz de cima/esquerda a partir do mapa de altura do glifo.
    height = mask.filter(ImageFilter.GaussianBlur(10))
    hi = ImageChops.subtract(height, ImageChops.offset(height, 6, 6))
    lo = ImageChops.subtract(ImageChops.offset(height, 6, 6), height)
    gold = ImageChops.add(gold, Image.merge("RGB", [hi.point(lambda v: v // 2)] * 3))
    gold = ImageChops.subtract(gold, Image.merge("RGB", [lo.point(lambda v: v // 2)] * 3))

    # Desgaste: riscos e falhas escuras dentro da letra.
    wear = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(wear)
    rnd = random.Random(1999)
    for _ in range(60):
        x, y = rnd.randrange(S), rnd.randrange(S)
        dx, dy = rnd.randint(-70, 70), rnd.randint(-25, 25)
        d.line((x, y, x + dx, y + dy), fill=rnd.randint(60, 160), width=rnd.randint(1, 3))
    pits = noise(6, 3).point(lambda v: 255 if v > 247 else 0).filter(ImageFilter.GaussianBlur(1.5))
    wear = ImageChops.lighter(wear, pits)
    dark = Image.new("RGB", (S, S), (40, 22, 6))
    gold = Image.composite(dark, gold, wear.point(lambda v: v * 4 // 10))
    # Bordas comidas pelo tempo.
    edge = noise(5, 11).point(lambda v: 0 if v > 238 else 255)
    mask = ImageChops.multiply(mask, edge).filter(ImageFilter.GaussianBlur(1.2))

    # Fundo preto com vinheta discreta e brilho quente atrás da letra.
    bg = Image.new("RGB", (S, S), (6, 4, 3))
    glow = mask.filter(ImageFilter.GaussianBlur(48)).point(lambda v: v * 45 // 100)
    bg = Image.composite(Image.new("RGB", (S, S), (120, 64, 10)), bg, glow)
    shadow = ImageChops.offset(mask, 14, 18).filter(ImageFilter.GaussianBlur(10))
    bg = Image.composite(Image.new("RGB", (S, S), (0, 0, 0)), bg, shadow)
    out = Image.composite(gold, bg, mask)
    # Moldura fina dourada escurecida.
    d = ImageDraw.Draw(out)
    d.rectangle((18, 18, S - 19, S - 19), outline=(92, 60, 18), width=10)
    d.rectangle((40, 40, S - 41, S - 41), outline=(50, 32, 10), width=4)
    return out


def main():
    dst = Path(sys.argv[1] if len(sys.argv) > 1 else "packaging/icon/koudelka.ico")
    dst.parent.mkdir(parents=True, exist_ok=True)
    img = build()
    img.save(dst, sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)])
    img.resize((512, 512), Image.LANCZOS).save(dst.with_suffix(".png"))
    print("ok", dst)


if __name__ == "__main__":
    main()
