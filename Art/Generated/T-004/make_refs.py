from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent
source = root.parent / 'T-002'
refs = {
    'boy_farming': ('concepts/backdrops/scene_farming.png', (870, 240, 1235, 775)),
    'boy_fishing': ('concepts/backdrops/scene_fishing.png', (1110, 470, 1305, 730)),
    'girl_hud': ('ref/HUD_v1.png', (565, 455, 710, 645)),
    'bearded_resting': ('concepts/backdrops/scene_resting.png', (1025, 475, 1535, 855)),
    'bearded_evening': ('concepts/backdrops/scene_evening.png', (1085, 440, 1445, 830)),
}
(root / 'refs').mkdir(parents=True, exist_ok=True)
for name, (path, box) in refs.items():
    with Image.open(source / path) as image:
        crop = image.crop(box)
        crop.resize((crop.width * 3, crop.height * 3), Image.Resampling.LANCZOS).save(root / 'refs' / (name + '.png'))
