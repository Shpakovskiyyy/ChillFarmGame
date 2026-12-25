"""Bakes where each wild animal's markings may be, so the game can give every animal its own.

blender -b -P blender_mark_animals.py -- <painted_dir> <parts_dir> [Name ...]

Writes over the cut animals (blender_cut_animals.py first):
  T_<Name>.png         the paint, without the markings that differ from animal to animal
  T_<Name>_Marks.png   R how much of the animal's own coat colour a texel takes
                       G dark where it is below the animal's number (socks, ear tips, a frog's spots)
                       B pale where it is above one minus the animal's number (tail tip, paws, a fawn's spots)
                       A how much of a darker back it takes (never 0: Unreal repaints fully clear texels)
  marks.json           the dark and the pale colour of each animal
  looks/<Name>.png     eight of them, coloured as M_ToonAnimal does it
The numbers are the custom primitive data that FaunaLook.cpp hands out: hue, saturation, value, back; dark, pale.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

# coat: colours that take the animal's own tint. looks: ranges of the six numbers, as in FaunaLook.cpp.
KINDS = {
    'Fox': dict(coat=['coat'], dark='dark', pale='cream', looks=dict(hue=(-.01, .02), sat=(-.14, .08), val=(-.2, .1), back=(0, .9), dark=(.18, .62), pale=(.2, .62))),
    'Stag': dict(coat=['coat', 'mane'], dark='dark', pale='cream', looks=dict(hue=(-.006, .016), sat=(-.16, .06), val=(-.24, .08), back=(0, 1), dark=(0, 0), pale=(0, 0))),
    'Doe': dict(coat=['coat', 'neck'], dark='dark', pale='cream', looks=dict(hue=(-.006, .016), sat=(-.16, .06), val=(-.2, .1), back=(0, .9), dark=(0, 0), pale=(0, 0))),
    'Fawn': dict(coat=['coat', 'neck'], dark='dark', pale='cream', looks=dict(hue=(-.005, .014), sat=(-.1, .06), val=(-.12, .08), back=(0, .5), dark=(0, 0), pale=(.3, .75))),
    'Rabbit': dict(coat=['coat', 'ear'], dark=(.27, .2, .16), pale='cream', looks=dict(hue=(0, .035), sat=(-.3, .3), val=(-.25, .25), back=(0, .8), dark=(-.4, .6), pale=(-.5, .55))),
    'Frog': dict(coat=['coat'], dark='spot', pale='cream', looks=dict(hue=(-.035, .04), sat=(-.15, .1), val=(-.2, .06), back=(0, .6), dark=(.25, .8), pale=(0, 0))),
    'Drake': dict(coat=['back', 'breast'], dark='dark', pale='cream', looks=dict(hue=(-.01, .01), sat=(-.25, .15), val=(-.15, .1), back=(0, .5), dark=(0, 0), pale=(0, 0))),
    'DuckHen': dict(coat=['brown', 'tan'], dark='dark', pale='tan', looks=dict(hue=(-.004, .016), sat=(-.15, .1), val=(-.18, .14), back=(0, .8), dark=(0, 0), pale=(0, 0))),
    'Songbird': dict(coat=['coat', 'wing'], dark='dark', pale='cream', looks=dict(hue=(-.03, .035), sat=(-.25, .12), val=(-.18, .1), back=(0, 1), dark=(0, 0), pale=(0, 0))),
    'SongbirdFlying': dict(coat=['coat', 'wing'], dark='dark', pale='cream', looks=dict(hue=(-.03, .035), sat=(-.25, .12), val=(-.18, .1), back=(0, 1), dark=(0, 0), pale=(0, 0))),
}


def lattice(rng, place, across, count):
    """Soft noise from -1 to 1 in the animal's own space, so it runs on over seams of the unwrap."""
    grid = rng.random((count + 2,) * 3)
    p = (place + np.float32([.5, .5, 0])) * np.float32([across, count, count])
    i = np.clip(p.astype(int), 0, count)
    f = np.clip(p - i, 0, 1)
    f = f * f * (3 - 2 * f)
    total = 0
    for k in np.ndindex(2, 2, 2):
        total = total + grid[i[..., 0] + k[0], i[..., 1] + k[1], i[..., 2] + k[2]] * np.prod([f[..., a] if k[a] else 1 - f[..., a] for a in range(3)], 0)
    return total * 2 - 1


def spots(rng, place, size, allowed, count, radius, edge):
    """1 at the middle of a spot, less further out. The later spots are fainter, so a low number drops them first."""
    cm = place * np.float32(size)
    choice = cm[allowed]
    centres = []
    for _ in range(4000):
        spot = choice[rng.integers(len(choice))]
        if all(np.linalg.norm(spot - c) > radius * 2.7 for c in centres):
            centres.append(spot)
        if len(centres) == count:
            break
    field = np.zeros(allowed.shape, np.float32)
    for index, centre in enumerate(centres):
        weight = 1 - .45 * index / max(1, count - 1)
        far = np.linalg.norm(cm - centre, axis=-1)
        field = np.maximum(field, weight * (1 - far / (2 * radius) + .06 * edge))
    return np.clip(field, 0, 1), len(centres)


def bake(name, painted, parts):
    kind = KINDS[name]
    data = np.load(os.path.join(painted, f'SM_{name}_places.npz'))
    labels, place, covered = data['labels'].copy(), data['share'].astype(np.float32), data['covered']
    with open(os.path.join(os.path.dirname(painted), 'wild_animals_rules', f'{name}.json')) as file:
        colours = list(json.load(file)['colours'].items())
    names = [n for n, _ in colours]
    palette = np.float32([[int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)] for _, c in colours])
    at = names.index
    with open(os.path.join(parts, 'animals.json')) as file:
        report = json.load(file)[name]
    low = np.min([[p['joint'][i] + p['low'][i] for i in range(3)] for k, p in report.items() if not k.startswith('Wing') or 'Head' not in report], 0)
    high = np.max([[p['joint'][i] + p['high'][i] for i in range(3)] for k, p in report.items() if not k.startswith('Wing') or 'Head' not in report], 0)
    # The shares are of the model as it was painted: across, along (front is -), up.
    size = (high[1] - low[1], high[0] - low[0], high[2] - low[2])

    count = labels.shape[0]
    x, y, z = place[..., 0], place[..., 1], place[..., 2]
    rng = np.random.default_rng(sum(map(ord, name)))
    edge = .65 * lattice(rng, place, 4, 9) + .35 * lattice(rng, place, 13, 34)
    dark, pale = np.ones(labels.shape, np.float32), np.zeros(labels.shape, np.float32)
    coat_index = at(kind['coat'][0])
    if name == 'Fox':
        legs = z < .42
        labels[legs & (labels == at('dark'))] = coat_index
        paint = legs & (labels == coat_index)
        dark[paint] = np.clip((z + .035 * edge) / .5, 0, 1)[paint]
        tail = (y > .17) & (z > .42)
        labels[tail & (labels == at('cream'))] = coat_index
        paint = tail & (labels == coat_index)
        pale[paint] = np.clip((y + .05 * edge - .1) / .4, 0, 1)[paint]
    elif name == 'Fawn':
        flank = (y > -.08) & (y < .345) & (z > .455) & (z < .66)
        labels[flank & (labels == at('cream'))] = coat_index
        field, made = spots(rng, place, size, flank & covered & (labels == coat_index), 22, 2.5, edge)
        paint = labels == coat_index
        pale[paint] = field[paint]
        print('[marks] Fawn spots', made)
    elif name == 'Frog':
        labels[labels == at('spot')] = coat_index
        field, made = spots(rng, place, size, covered & (labels == coat_index) & (z > .42) & (y > -.3), 22, 1.5, edge)
        paint = labels == coat_index
        dark[paint] = 1 - field[paint]
        print('[marks] Frog spots', made)
    elif name == 'Rabbit':
        paint = (labels == coat_index) & (z > .7)
        dark[paint] = np.clip((1 - z + .03 * edge)[paint] / .3, 0, 1)
        paint = (labels == coat_index) & (z < .2)
        pale[paint] = np.clip(1 - (z + .025 * edge)[paint] / .2, 0, 1)

    # The darker back: along the spine for the ones on legs, the crown and the back of the birds.
    top = {'Fox': .50, 'Stag': .44, 'Doe': .56, 'Fawn': .52, 'Rabbit': .36, 'Frog': .5, 'Drake': .5, 'DuckHen': .5, 'Songbird': .8, 'SongbirdFlying': .62}[name]
    front = {'Songbird': -.6, 'SongbirdFlying': -.6, 'Rabbit': -.6}.get(name, -.22)
    back = np.clip((z - top + .10 * edge - np.abs(x) * .35) * 30, 0, 1) * np.clip((y - front) * 25, 0, 1)
    coat = np.isin(labels, [at(c) for c in kind['coat']]).astype(np.float32)

    image = bpy.data.images.load(os.path.join(parts, f'T_{name}.png'))
    pixels = np.empty(count * count * 4, np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(count, count, 4)
    changed = labels != data['labels']
    pixels[changed, :3] = palette[coat_index]
    pixels[..., 3] = 1
    marks = np.stack([coat, dark, pale, np.clip(back * coat, .02, 1)], -1)
    spread(covered, pixels, marks)
    write(f'T_{name}', pixels, parts)
    write(f'T_{name}_Marks', marks, parts)
    choose = lambda c: [float(v) for v in (palette[at(c)] if isinstance(c, str) else c)]
    return pixels, marks, dict(dark=choose(kind['dark']), pale=choose(kind['pale']))


def spread(covered, *layers):
    """Runs the colours on past the edges of the unwrap, so that smaller mips show no seams."""
    known = covered.copy()
    for _ in range(24):
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(known, step, axis)
            fresh = near & ~known
            for layer in layers:
                layer[fresh] = np.roll(layer, step, axis)[fresh]
            known |= fresh


def write(name, pixels, folder):
    image = bpy.data.images.new(name + '_out', pixels.shape[1], pixels.shape[0], alpha=True)
    image.alpha_mode = 'CHANNEL_PACKED'
    image.pixels.foreach_set(pixels.astype(np.float32).ravel())
    image.filepath_raw = os.path.join(folder, name + '.png')
    image.file_format = 'PNG'
    image.save()


def colour(pixels, marks, tones, look):
    """M_ToonAnimal's shader, in numpy. The colours are the texture's own, not linear."""
    hue, sat, val, back, dark, pale = look
    c = pixels[..., :3]
    top, bottom = c.max(-1), c.min(-1)
    span = top - bottom
    safe = np.maximum(span, 1e-6)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    h = np.where(top == r, ((g - b) / safe) % 6, np.where(top == g, (b - r) / safe + 2, (r - g) / safe + 4)) / 6
    s = span / np.maximum(top, 1e-6)
    h, s, v = h + hue, np.clip(s * (1 + sat), 0, 1), np.clip(top * (1 + val) * (1 - .34 * back * marks[..., 3]), 0, 1)
    wheel = np.clip(np.abs(((h[..., None] + np.float32([1, 2 / 3, 1 / 3])) % 1) * 6 - 3) - 1, 0, 1)
    own = v[..., None] * (1 + s[..., None] * (wheel - 1))
    out = c + (own - c) * marks[..., :1]
    out = np.where((marks[..., 1] < dark)[..., None], np.float32(tones['dark']), out)
    out = np.where((marks[..., 2] > 1 - pale)[..., None], np.float32(tones['pale']), out)
    return np.concatenate([out, np.ones_like(out[..., :1])], -1)


def show(name, painted, parts, pixels, marks, tones):
    bpy.ops.wm.open_mainfile(filepath=os.path.join(parts, f'{name}_parts.blend'))
    scene = bpy.context.scene
    sources = [o for o in bpy.data.objects if o.type == 'MESH' and not ('Wing' in o.name and name in ('Drake', 'DuckHen'))]
    for obj in bpy.data.objects:
        obj.hide_render = True
    size = max(max(o.dimensions) for o in sources)
    height = max(o['joint'][2] + (Vector(c)).z for o in sources for c in o.bound_box)
    wide = max(size, height) * 1.5
    rng = np.random.default_rng(3)
    ranges = KINDS[name]['looks']
    for index in range(8):
        look = [rng.uniform(*ranges[k]) for k in ('hue', 'sat', 'val', 'back', 'dark', 'pale')]
        image = bpy.data.images.new(f'look{index}', pixels.shape[1], pixels.shape[0])
        image.pixels.foreach_set(colour(pixels, marks, tones, look).astype(np.float32).ravel())
        image.update()
        material = sources[0].data.materials[0].copy()
        next(n for n in material.node_tree.nodes if n.type == 'TEX_IMAGE').image = image
        row, column = divmod(index, 4)
        place = Matrix.Translation(((column - 1.5) * wide, -row * wide * 1.35, 0)) @ Matrix.Rotation(math.radians(-38), 4, 'Z')
        for source in sources:
            copy = source.copy()
            copy.data = source.data.copy()
            copy.data.materials[0] = material
            copy.matrix_world = place @ Matrix.Translation(Vector(source['joint']))
            copy.hide_render = False
            scene.collection.objects.link(copy)
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light, shading.color_type, shading.show_cavity = 'FLAT', 'TEXTURE', True
    scene.view_settings.view_transform = 'Standard'
    scene.world = scene.world or bpy.data.worlds.new('World')
    shading.background_type, shading.background_color = 'VIEWPORT', (.33, .47, .2)
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type, camera.data.clip_end, camera.data.ortho_scale = 'ORTHO', 100000, wide * 4.1
    tilt = math.radians(35)
    toward = Vector((0, -math.cos(tilt), math.sin(tilt)))
    camera.location = Vector((0, -wide * .675, height * .45)) + toward * wide * 8
    camera.rotation_euler = (-toward).to_track_quat('-Z', 'Y').to_euler()
    scene.render.resolution_x, scene.render.resolution_y = 1400, 640
    os.makedirs(os.path.join(parts, 'looks'), exist_ok=True)
    scene.render.filepath = os.path.join(parts, 'looks', f'{name}.png')
    bpy.ops.render.render(write_still=True)


def main():
    painted, parts, *names = sys.argv[sys.argv.index('--') + 1:]
    painted, parts = os.path.abspath(painted).rstrip('/\\'), os.path.abspath(parts).rstrip('/\\')
    path = os.path.join(parts, 'marks.json' if len(names) != 1 else f'marks_{names[0]}.json')
    tones = {}
    if os.path.exists(path):
        with open(path) as file:
            tones = json.load(file)
    for name in names or KINDS:
        pixels, marks, tones[name] = bake(name, painted, parts)
        show(name, painted, parts, pixels, marks, tones[name])
        print('[marks] done', name)
    with open(path, 'w') as file:
        json.dump(tones, file, indent=1)


main()
