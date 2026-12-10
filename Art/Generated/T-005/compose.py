"""Create a clearly labelled comparison for the existing boy silhouette study."""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
REFERENCE = ROOT.parent / 'T-004' / 'sheets' / 'boy.png'
RENDER = ROOT / 'renders' / 'boy' / 'front.png'
OUTPUT = ROOT / 'compare' / 'boy_study.png'

def fit(image, size):
    image.thumbnail(size, Image.Resampling.LANCZOS)
    return image

canvas = Image.new('RGB', (1792, 2048), '#eeeae0')
draw = ImageDraw.Draw(canvas)
draw.text((32, 20), 'REFERENCE SHEET', fill='#31281f')
sheet = fit(Image.open(REFERENCE).convert('RGBA'), (1728, 970))
canvas.paste(sheet, ((1792 - sheet.width) // 2, 55), sheet)
draw.text((32, 1040), 'INCOMPLETE BOY SILHOUETTE STUDY - FRONT ONLY', fill='#31281f')
render = fit(Image.open(RENDER).convert('RGBA'), (850, 925))
canvas.paste(render, ((1792 - render.width) // 2, 1090), render)
OUTPUT.parent.mkdir(parents=True, exist_ok=True)
canvas.save(OUTPUT)
print('Wrote', OUTPUT)
