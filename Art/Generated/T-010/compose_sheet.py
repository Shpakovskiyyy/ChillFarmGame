import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SIZE = 2048
BACKGROUND = '#eae5da'
CARD = '#faf7ef'
INK = '#292824'
MUTED = '#655f54'
LINE = '#d9d2c4'


def font(size, bold=False):
    return ImageFont.truetype('arialbd.ttf' if bold else 'arial.ttf', size)


def paste(sheet, path, box):
    with Image.open(path) as source:
        image = source.convert('RGBA')
    image = image.crop(image.getchannel('A').getbbox())
    left, top, right, bottom = box
    scale = min((right - left) / image.width, (bottom - top) / image.height)
    dims = tuple(round(n * scale) for n in image.size)
    image = image.resize(dims, Image.Resampling.LANCZOS)
    sheet.paste(image, (left + (right - left - image.width) // 2,
                        top + (bottom - top - image.height) // 2), image)


def tool_name(entry):
    return entry['id'].replace('_', ' ').title()


def concept(concepts, entry):
    return concepts / f"tool_{entry['id']}.png"


def make_tools_sheet(out, concepts, entries):
    sheet = Image.new('RGB', (SIZE, SIZE), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    title, note, label = font(27, True), font(19), font(19, True)
    for i, entry in enumerate(entries):
        x, y = 16 + (i % 2) * 1016, 16 + (i // 2) * 508
        draw.rounded_rectangle((x, y, x + 1000, y + 492), radius=13, fill=CARD)
        draw.text((x + 20, y + 12), tool_name(entry), font=title, fill=INK)
        dimensions = (f"{entry['length_cm']} cm along {entry['length_axis']}   ·   "
                      f"{entry['triangles']:,} tris   ·   "
                      f"{entry['grip_diameter_cm']:.2f} cm grip")
        draw.text((x + 980, y + 28), dimensions, font=note, fill=MUTED, anchor='rm')
        draw.line((x + 16, y + 52, x + 984, y + 52), fill=LINE, width=2)
        paths = [concept(concepts, entry)] + [
            out / 'renders' / f"{entry['id']}_{view}.png" for view in ('front', 'side')
        ]
        for j, (path, name) in enumerate(zip(paths, ('Concept', 'Front', 'Side'))):
            left = x + 16 + j * 323
            paste(sheet, path, (left + 10, y + 64, left + 313, y + 451))
            draw.text((left + 161, y + 472), name, font=label, fill=MUTED, anchor='mm')
            if j:
                draw.line((left, y + 64, left, y + 448), fill=LINE)
    sheet.save(out / 'sheets/tools.png')


def make_sockets_sheet(out, concepts, entries):
    sheet = Image.new('RGB', (SIZE, SIZE), BACKGROUND)
    draw = ImageDraw.Draw(sheet)
    title, note = font(23, True), font(19)
    items = [(entry, placement) for entry in entries for placement in entry['placements']]
    for i, (entry, placement) in enumerate(items):
        x, y = 16 + (i % 4) * 508, 16 + (i // 4) * 677
        draw.rounded_rectangle((x, y, x + 492, y + 661), radius=13, fill=CARD)
        draw.text((x + 16, y + 11), tool_name(entry), font=title, fill=INK)
        socket = placement['socket']
        rotation = [f'{angle:+g}° {axis}' for axis, angle in zip('XYZ', placement['rotation_deg']) if angle]
        suffix = '  ·  ' + ', '.join(rotation) if rotation else ''
        draw.text((x + 16, y + 42), socket + suffix, font=note, fill=MUTED)
        draw.line((x + 16, y + 72, x + 476, y + 72), fill=LINE, width=2)
        paste(sheet, concept(concepts, entry), (x + 12, y + 110, x + 101, y + 295))
        draw.text((x + 57, y + 309), 'Concept', font=note, fill=MUTED, anchor='mm')
        path = out / 'renders' / f"{entry['id']}_{socket}.png"
        paste(sheet, path, (x + 110, y + 83, x + 480, y + 646))
    sheet.save(out / 'sheets/sockets.png')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('out', nargs='?', default='.', type=Path)
    out = parser.parse_args().out.resolve()
    concepts = Path(__file__).resolve().parents[1] / 'T-004/cutouts'
    entries = json.loads((out / 'manifest.json').read_text(encoding='utf-8'))['tools']
    (out / 'sheets').mkdir(exist_ok=True)
    make_tools_sheet(out, concepts, entries)
    make_sockets_sheet(out, concepts, entries)


if __name__ == '__main__':
    main()
