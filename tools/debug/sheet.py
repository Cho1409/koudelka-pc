"""Contact sheet: sheet.py OUT.png COLS img1 img2 ... (each tile 320x240, labeled with frame number)."""
import sys, re
from PIL import Image, ImageDraw

out, cols, files = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
tw, th = 320, 240
rows = (len(files) + cols - 1) // cols
sheet = Image.new('RGB', (cols * tw, rows * th), 'gray')
d = ImageDraw.Draw(sheet)
for i, f in enumerate(files):
    im = Image.open(f).convert('RGB').resize((tw, th))
    x, y = (i % cols) * tw, (i // cols) * th
    sheet.paste(im, (x, y))
    m = re.search(r'(\d+)\.png$', f)
    d.rectangle([x, y, x + 70, y + 14], fill='black')
    d.text((x + 3, y + 2), m.group(1) if m else str(i), fill='yellow')
sheet.save(out)
