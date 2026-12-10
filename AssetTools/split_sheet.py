"""Split a 4-view turnaround sheet (front, right, back, left from left to right; flat background)
into cutout PNGs for the multi-view model.
Usage: python split_sheet.py <sheet> <out_dir> [order]   order default: front,right,back,left"""
import os, sys
import numpy as np
from PIL import Image
from rembg import new_session, remove

sheet_path, out_dir = sys.argv[1], sys.argv[2]
order = (sys.argv[3] if len(sys.argv) > 3 else 'front,right,back,left').split(',')
os.makedirs(out_dir, exist_ok=True)

sheet = Image.open(sheet_path).convert('RGB')
cut = remove(sheet, session=new_session('birefnet-general'))
alpha = np.array(cut.getchannel('A')) > 32

# find runs of occupied columns = one view each
occupied = alpha.sum(axis=0) > 2
runs, start = [], None
for x, v in enumerate(occupied):
    if v and start is None: start = x
    if not v and start is not None: runs.append((start, x)); start = None
if start is not None: runs.append((start, len(occupied)))
runs = [r for r in runs if r[1] - r[0] > 20]  # drop specks
if len(runs) != len(order):
    sys.exit(f'expected {len(order)} views, found {len(runs)}: {runs}')

# one square size for all views so they keep the same scale
rows = np.where(alpha.any(axis=1))[0]
top, bottom = rows.min(), rows.max() + 1
side = int(max(bottom - top, max(r[1] - r[0] for r in runs)) * 1.15)
for name, (l, r) in zip(order, runs):
    view = cut.crop((l, top, r, bottom))
    canvas = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    canvas.paste(view, ((side - view.width) // 2, (side - view.height) // 2))
    canvas.save(os.path.join(out_dir, f'{name}.png'))
    print(name, (l, r), '->', os.path.join(out_dir, f'{name}.png'))

# contact sheet on white for a quick visual check
prev = Image.new('RGBA', (side * len(order), side), (255, 255, 255, 255))
for i, name in enumerate(order):
    prev.alpha_composite(Image.open(os.path.join(out_dir, f'{name}.png')), (i * side, 0))
prev.convert('RGB').resize((side * len(order) // 2, side // 2)).save(os.path.join(out_dir, '_preview.jpg'))
