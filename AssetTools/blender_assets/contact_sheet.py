"""Contact sheet of procedural assets: three-quarter preview, name, triangles and size per cell.

  .venv/Scripts/python.exe blender_assets/contact_sheet.py <out.png> <SM_Name or prefix>...

A prefix (e.g. GrassDry) takes every SM_<prefix>*.json under outputs/ue/props.
"""
import glob, json, os, sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'outputs', 'ue', 'props')
CELL, COLS = 384, 6


def main(out, keys):
    reports = []
    for key in keys:
        key = key[3:] if key.startswith('SM_') else key
        for path in sorted(glob.glob(os.path.join(ROOT, '*', f'SM_{key}*.json'))):
            reports.append((path, json.load(open(path))))
    rows = (len(reports) + COLS - 1) // COLS
    sheet = Image.new('RGB', (CELL * min(COLS, len(reports)), CELL * rows), (58, 58, 58))
    draw = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype('arial.ttf', 16)
    except OSError:
        font = ImageFont.load_default()
    for i, (path, r) in enumerate(reports):
        x, y = (i % COLS) * CELL, (i // COLS) * CELL
        img = Image.open(os.path.join(os.path.dirname(path), f'preview_{r["name"]}_threequarter.png')).convert('RGB')
        sheet.paste(img.resize((CELL, CELL)), (x, y))
        s = r['size_cm']
        draw.text((x + 8, y + 6), r['name'][3:], fill=(240, 240, 240), font=font)
        draw.text((x + 8, y + CELL - 24), f'{r["triangles"]} tris  {s[0]:.0f}x{s[1]:.0f}x{s[2]:.0f} cm',
                  fill=(210, 210, 210), font=font)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    sheet.save(out)
    print(f'{out}: {len(reports)} assets')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
