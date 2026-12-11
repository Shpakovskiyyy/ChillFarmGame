"""Assemble the five final turnarounds and both relaxed hands into out/sheet.png."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps

OUT = Path('W:/Dev/Hunyuan3D-2/outputs/tripo/farmers')
CHARACTERS = (
    ('GirlFarmer', 'Girl Farmer'),
    ('BeardedFarmer', 'Bearded Farmer'),
    ('YoungFarmer', 'Young Farmer'),
    ('Fisher', 'Fisher'),
    ('Beekeeper', 'Beekeeper'),
)


def place(canvas, path, origin, size):
    with Image.open(path) as source:
        tile = ImageOps.contain(source.convert('RGB'), size, Image.Resampling.LANCZOS)
    x = origin[0] + (size[0] - tile.width) // 2
    y = origin[1] + (size[1] - tile.height) // 2
    canvas.paste(tile, (x, y))


def main():
    margin, gutter = 42, 18
    width, split = 540, 10
    half = (width - split) // 2
    canvas = Image.new('RGB', (2 * margin + width * 5 + gutter * 4, 883), '#192029')
    draw = ImageDraw.Draw(canvas)
    title = ImageFont.load_default(size=38)
    character = ImageFont.load_default(size=29)
    label = ImageFont.load_default(size=20)
    draw.text((margin, 31), 'Tripo modular farmers', font=title, fill='#fff4df')
    for col, (name, display) in enumerate(CHARACTERS):
        x = margin + col * (width + gutter)
        renders = OUT / name / 'renders'
        draw.rectangle((x, 98, x + width - 1, 840), fill='#252e39')
        draw.text((x + 14, 109), display, font=character, fill='#fff4df')
        for side, (view, caption, hand, hand_caption) in enumerate((
            ('front', 'Front', 'hands_l_after', 'Left hand'),
            ('back', 'Back', 'hands_r_after', 'Right hand'),
        )):
            at = x + side * (half + split)
            draw.text((at + 14, 153), caption, font=label, fill='#d1dae4')
            place(canvas, renders / f'{view}.png', (at, 184), (half, 365))
            draw.text((at + 14, 558), hand_caption, font=label, fill='#d1dae4')
            place(canvas, renders / f'{hand}.png', (at, 588), (half, 247))
    canvas.save(OUT / 'sheet.png', optimize=True)


if __name__ == '__main__':
    main()
