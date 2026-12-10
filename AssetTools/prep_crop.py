"""Crop a region from a scene image, remove its background, and pad it to a square with margin.
Usage: python prep_crop.py <image> <left> <top> <right> <bottom> <out.png> [rembg_model]
rembg_model: birefnet-general (default, best on busy scenes), isnet-general-use, u2net"""
import sys
from PIL import Image
from rembg import new_session, remove

src, l, t, r, b, out = sys.argv[1], *map(int, sys.argv[2:6]), sys.argv[6]
model = sys.argv[7] if len(sys.argv) > 7 else 'birefnet-general'
crop = Image.open(src).convert('RGB').crop((l, t, r, b))
cut = remove(crop, session=new_session(model))  # RGBA

bbox = cut.getchannel('A').point(lambda a: 255 if a > 16 else 0).getbbox()
cut = cut.crop(bbox)
side = int(max(cut.size) * 1.15)
canvas = Image.new('RGBA', (side, side), (0, 0, 0, 0))
canvas.paste(cut, ((side - cut.width) // 2, (side - cut.height) // 2))
canvas.save(out)
# preview on white so the cutout is easy to judge
prev = Image.new('RGBA', canvas.size, (255, 255, 255, 255))
prev.alpha_composite(canvas)
prev.convert('RGB').save(out.replace('.png', '_preview.jpg'))
print('saved', out, canvas.size)
