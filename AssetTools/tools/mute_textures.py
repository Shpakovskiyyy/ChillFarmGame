"""Tones the generated buildings' textures down to the palette of blender_farm_props.py: same patches, less neon.

  python mute_textures.py            writes outputs/ue/props_muted/T_<Name>_BaseColor.png and a before/after sheet

The originals in outputs/ue/props stay as they are. ue_import_muted_textures.py puts the results into the project.
"""
import glob
import os

import numpy as np
from PIL import Image

ROOT = 'W:/Dev/Hunyuan3D-2/outputs/ue/'
NAMES = ['Barn', 'SeedStall', 'Henhouse', 'MineEntrance', 'ShippingBin', 'Noticeboard', 'Beehive', 'CompostBin', 'Scarecrow', 'Bed',
         'Farmhouse', 'LodgeStilt', 'GeneralStore', 'Smithy', 'VillageWell']

# hue in degrees, then the new hue, saturation factor and value factor of a fully saturated colour there
ANCHORS = [(0, 9, .72, .84), (12, 13, .72, .84), (25, 27, .75, .84), (35, 33, .74, .85), (45, 41, .66, .88),
           (80, 80, .52, .80), (120, 115, .52, .80), (205, 205, .55, .80), (230, 222, .60, .90), (330, 340, .68, .82), (360, 369, .68, .82)]

# Their stone is blue enough to turn pure blue in the moonlight. It becomes the grey of the barn's foot.
GREY_STONE = ['MineEntrance']


def to_hsv(rgb):
    high, low = rgb.max(-1), rgb.min(-1)
    span = high - low
    safe = np.where(span == 0, 1, span)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    hue = np.where(high == r, (g - b) / safe % 6, np.where(high == g, (b - r) / safe + 2, (r - g) / safe + 4)) * 60
    return hue % 360, np.where(high == 0, 0, span / np.where(high == 0, 1, high)), high


def to_rgb(hue, saturation, value):
    k = (np.stack([np.full_like(hue, 5), np.full_like(hue, 3), np.full_like(hue, 1)], -1) + hue[..., None] / 60) % 6
    return value[..., None] * (1 - saturation[..., None] * np.clip(np.minimum(k, 4 - k), 0, 1))


def mute(rgb):
    hue, saturation, value = to_hsv(rgb)
    table = np.array(ANCHORS, float)
    # Greys and creams are fine already.
    weight = np.clip((saturation - .25) / .4, 0, 1)
    new_hue = np.interp(hue, table[:, 0], table[:, 1])
    factor = np.interp(hue, table[:, 0], table[:, 2])
    darker = np.interp(hue, table[:, 0], table[:, 3])
    return to_rgb((hue + (new_hue - hue) * weight) % 360, saturation * (1 + (factor - 1) * weight), value * (1 + (darker - 1) * weight))


def grey_stone(rgb):
    hue, saturation, value = to_hsv(rgb)
    blue = np.clip(np.minimum(hue - 170, 290 - hue) / 20, 0, 1)
    # The openings stay dark.
    value = value * np.interp(value, [.35, .5], [.5, 1])
    grey = value[..., None] * np.array([.90, .875, .85])
    return rgb + (grey - rgb) * blue[..., None]


def main():
    out = ROOT + 'props_muted/'
    os.makedirs(out, exist_ok=True)
    sheet = Image.new('RGB', (len(NAMES) * 190, 380))
    for i, name in enumerate(NAMES):
        source = glob.glob(f'{ROOT}props/*/SM_{name}.fbm/T_{name}_BaseColor*')[0]
        before = Image.open(source).convert('RGB')
        colours = np.asarray(before) / 255.0
        if name in GREY_STONE:
            colours = grey_stone(colours)
        after = Image.fromarray((np.clip(mute(colours), 0, 1) * 255 + .5).astype('uint8'))
        after.save(f'{out}T_{name}_BaseColor.png')
        for row, image in enumerate((before, after)):
            sheet.paste(image.resize((190, 190)), (i * 190, row * 190))
    sheet.save(out + 'sheet.png')


if __name__ == '__main__':
    main()
