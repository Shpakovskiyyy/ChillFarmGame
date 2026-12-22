"""Joins a folder of test pictures (<Name>.png) into sheet.png, and names those too dark to judge.

  python tools/tree_sheet.py <folder> <Name> [Name ...]
"""
import os, sys
from PIL import Image, ImageDraw, ImageStat

folder, *names = sys.argv[1:]
WIDTH, HEIGHT, COLUMNS, DARK = 560, 420, 3, 45
sheet = Image.new('RGB', (WIDTH * min(COLUMNS, len(names)), HEIGHT * -(-len(names) // COLUMNS)))
dark = []
for i, name in enumerate(names):
    picture = Image.open(os.path.join(folder, f'{name}.png')).convert('RGB')
    if ImageStat.Stat(picture.convert('L')).mean[0] < DARK:
        dark.append(name)
    w, h = picture.size
    crop_h = h * 0.7
    crop_w = crop_h * WIDTH / HEIGHT
    box = [round(v) for v in ((w - crop_w) / 2, h * 0.18, (w + crop_w) / 2, h * 0.18 + crop_h)]
    tile = picture.crop(box).resize((WIDTH, HEIGHT), Image.LANCZOS)
    ImageDraw.Draw(tile).text((8, 6), name, fill='white', stroke_width=2, stroke_fill='black', font_size=20)
    sheet.paste(tile, (i % COLUMNS * WIDTH, i // COLUMNS * HEIGHT))
sheet.save(os.path.join(folder, 'sheet.png'))
print(f'{len(names)} pictures on sheet.png' + (f'; too dark: {", ".join(dark)}' if dark else ''))
sys.exit(1 if dark else 0)
