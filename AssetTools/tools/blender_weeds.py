"""Models the field weeds in the style of the crops (T-080 C, painterly), with the shapes and paint of blender_crops.py.

  blender -b --factory-startup --python-exit-code 1 -P AssetTools/tools/blender_weeds.py -- <out_dir> [--render]

Works in metres, Z up, the foot at the origin. Writes SM_Weed_<Name>.fbx with two distance versions, SM_Weed_<Name>.json
and one texture for all of them, T_Weed.png. --render adds Sheet.png (all of them beside a seedling) and Field.png (a
weedy field beside crops, from the farming camera).

Dandelion and Plantain are low, for farmland. Thistle, Dock and Grass are taller, for a field that has turned to dirt.
Each has a second version, <Name>Leafy, without flowers: a field needs mostly those, or it looks like a flower bed.
They are duller and more ragged than any crop, and purple and rust belong to weeds only, so none is taken for a seedling.
"""
import math, os, sys, types
import bpy
import numpy as np
from mathutils import Vector

CROPS_SCRIPT = os.environ.get('CROPS_SCRIPT', 'W:/Dev/Hunyuan3D-2/tools/blender_crops.py')

crops = types.ModuleType('blender_crops')
with open(CROPS_SCRIPT, encoding='utf-8') as f: source = f.read().rstrip()
assert source.endswith('\nmain()'), 'blender_crops.py no longer ends with main()'
exec(compile(source[:-len('main()')], CROPS_SCRIPT, 'exec'), crops.__dict__)

GOLDEN, polar, curve, taper = crops.GOLDEN, crops.polar, crops.curve, crops.taper

# swatches
STEM, STEM_DARK, YELLOW, GOLD, PURPLE, PURPLE_LIGHT, RUST, RUST_LIGHT, STRAW, STRAW_LIGHT, PUFF, BUD, PUFF_DARK = range(13)
LEAF, DRY, GREY = 0, 1, 2  # cells


def paint():
    return [crops.paint_strip(3, ('5C6B38', '74803F', '8F954C'), 'A89B55', 1.02),
            crops.paint_strip(8, ('8A8248', 'A69A58', 'BFB06C'), 'CDBD80', 0.92),
            crops.paint_strip(5, ('5F7258', '7A8B6C', '9AA583'), 'B9B78F', 1.04),
            crops.paint_swatches(['7C8148', '626B3C', 'D9A836', 'B98432', '8A5A86', 'AB7DA3', '8C4A2E', 'A9653C',
                                  'BBA766', 'CDBB82', 'C2BBA0', '6B7A4C', 'A39C82'])]


def toothed(b, base, yaw, length, width, rise, fall, cell, teeth=4, depth=0.45, bend=0.0, thickness=0.008):
    """A leaf with ragged edges, widest near its tip: every other row is cut in."""
    steps = teeth * 2
    point, points, uvs = Vector(base), [], []
    for i in range(steps + 1):
        t = i / steps
        pitch, heading = rise - (rise + fall) * t ** 1.1, yaw + bend * t
        out, side = polar(1, heading), polar(1, heading + math.pi / 2)
        if i: point = point + (out * math.cos(pitch) + Vector((0, 0, math.sin(pitch)))) * (length / steps)
        up = Vector((0, 0, 1)) * math.cos(pitch) - out * math.sin(pitch)
        half = width / 2 * max(0.06, (0.22 + 1.05 * t) if t < 0.7 else 0.95 * (1 - ((t - 0.7) / 0.3) ** 1.6))
        if i % 2 == 0 and 0 < i < steps: half *= 1 - depth
        points.append([point - side * half + up * half * 0.35, point, point + side * half + up * half * 0.35])
        uvs.append([crops.cell_uv(cell, u, t) for u in (0.0, 0.5, 1.0)])
    b.sheet(points, uvs, thickness)


def head(b, foot, axis, radii, step, sides, swatch):
    """A flower or seed head: rings along the axis."""
    b.tube([foot + axis * step * i for i in range(len(radii))], radii, sides, swatch)


def dandelion(b, leafy=False):
    count, turn = (8, 0.9) if leafy else (11, 0.0)
    for i in range(count):
        inner, yaw = i / (count - 1), i * GOLDEN + turn
        toothed(b, polar(0.012, yaw), yaw, 0.23 - 0.08 * inner + 0.035 * math.sin(i * 2.7 + turn), 0.075, 0.30 + 0.65 * inner,
                0.30 - 0.1 * inner, LEAF, 4, 0.52, 0.35 * math.sin(i * 1.9 + turn))
    if leafy:
        # one bud that has not opened
        b.tube([(0, 0, 0.01), polar(0.012, 2.0, 0.055)], [0.007, 0.006], 5, STEM)
        head(b, polar(0.012, 2.0, 0.05), Vector((0, 0, 1)), [0.008, 0.015, 0.012, 0.004], 0.010, 6, [BUD, STEM_DARK])
        return
    for yaw, height, lean, kind in ((0.6, 0.17, 0.06, 'open'), (2.9, 0.11, 0.08, 'open'), (4.6, 0.21, 0.05, 'clock')):
        top = polar(lean, yaw, height)
        b.tube(curve([(0, 0, 0.01), polar(lean * 0.35, yaw, height * 0.55), top], 3), taper(7, 0.008, 0.006), 5, STEM)
        axis = (Vector((0, 0, 1)) + polar(0.35, yaw)).normalized()
        if kind == 'open':
            head(b, top - axis * 0.008, axis, [0.010, 0.032, 0.036, 0.019], 0.008, 9, [YELLOW, YELLOW, GOLD])
            continue
        # the seed head: a dark heart and thin seeds standing out from it, some already blown away
        head(b, top - axis * 0.006, axis, [0.006, 0.010, 0.006], 0.007, 5, STEM_DARK)
        for i in range(15):
            z = 1 - 1.75 * (i + 0.5) / 15
            if i % 7 == 5: continue
            out = Vector((math.cos(i * GOLDEN) * math.sqrt(1 - z * z), math.sin(i * GOLDEN) * math.sqrt(1 - z * z), z))
            b.tube([top + out * 0.006, top + out * 0.020, top + out * 0.031], [0.002, 0.003, 0.0085], 4, [PUFF, PUFF_DARK])


def plantain(b, leafy=False):
    count, turn = (6, 1.3) if leafy else (9, 0.4)
    for i in range(count):
        inner, yaw = i / (count - 1), i * GOLDEN + turn
        # flat on the ground, only the newest leaves stand up
        crops.blade(b, polar(0.010, yaw), yaw, 0.20 - 0.09 * inner + 0.02 * math.sin(i * 2.3), 0.115 - 0.045 * inner, 0.22 + 0.75 * inner ** 2,
                    0.12, LEAF, 'oval', steps=5, cup=0.18, ruffle=0.005, waves=2.0, thickness=0.008, twist=0.18 * math.sin(i * 1.7 + turn))
    if leafy: return
    for yaw, height, lean in ((0.9, 0.25, 0.05), (2.6, 0.17, 0.08), (3.9, 0.22, 0.03), (5.4, 0.20, 0.09)):
        path = curve([(0, 0, 0.01), polar(lean * 0.35, yaw, height * 0.5), polar(lean, yaw, height)], 4)
        b.tube(path, taper(len(path), 0.0055, 0.004), 4, STEM)
        # the seeds are a thin rod on the upper part of the stem
        axis = (path[-1] - path[-3]).normalized()
        head(b, path[-1] - axis * 0.02, axis, [0.005, 0.0095, 0.0095, 0.0075, 0.003], 0.019, 5, [RUST_LIGHT, RUST, STRAW])


def thistle(b, leafy=False):
    if leafy:
        for i in range(9):
            inner, yaw = i / 8, i * GOLDEN + 0.7
            toothed(b, polar(0.012, yaw), yaw, 0.22 - 0.08 * inner + 0.03 * math.sin(i * 2.1), 0.088, 0.35 + 0.80 * inner, 0.35 - 0.2 * inner, GREY, 4,
                    0.60, 0.3 * math.sin(i * 1.6))
        return
    for i in range(8):
        toothed(b, polar(0.012, i * GOLDEN), i * GOLDEN, 0.23 - 0.01 * i, 0.085, 0.40 + 0.05 * i, 0.35, GREY, 4, 0.60, 0.2 * math.sin(i * 2.2))
    stem = curve([(0, 0, 0), (0.012, 0.005, 0.15), (0.0, 0.0, 0.31)], 4)
    b.tube(stem, taper(len(stem), 0.013, 0.009), 6, [STEM_DARK, STEM])
    for i in range(6):
        toothed(b, stem[2 + i % 6], 1.0 + i * GOLDEN, 0.155 - 0.012 * i, 0.062, 0.85, 0.25, GREY, 3, 0.60)
    tops = [(stem[-1], Vector((0.05, 0, 1)), 1.0)]
    for yaw, start, reach, height in ((0.8, 5, 0.085, 0.29), (3.7, 4, 0.095, 0.245)):
        end = polar(reach, yaw, height)
        b.tube(curve([stem[start], polar(reach * 0.75, yaw, (stem[start].z + height) / 2), end], 3), taper(7, 0.008, 0.007), 5, STEM)
        tops.append((end, Vector((0, 0, 1)) + polar(0.4, yaw), 0.85))
    for top, axis, size in tops:
        axis = axis.normalized()
        head(b, top - axis * 0.012, axis, [r * size for r in (0.010, 0.026, 0.029, 0.020)], 0.014 * size, 8, [BUD, STEM_DARK])
        head(b, top + axis * 0.026 * size, axis, [r * size for r in (0.018, 0.030, 0.037)], 0.017 * size, 9, [PURPLE, PURPLE_LIGHT, PURPLE])


def dock(b, leafy=False):
    count, turn = (6, 0.2) if leafy else (8, 1.1)
    for i in range(count):
        yaw = i * GOLDEN + turn
        crops.blade(b, polar(0.014, yaw), yaw, 0.29 - 0.018 * i + 0.03 * math.sin(i * 2.6 + turn), 0.088, 0.75 + 0.08 * i, 0.75, LEAF, 'oval', steps=6, cup=0.25, ruffle=0.011,
                    waves=2.6, thickness=0.008, twist=0.25 * math.sin(i * 1.9 + turn))
    if leafy: return
    for yaw, height, lean in ((0.3, 0.38, 0.05), (2.6, 0.30, 0.08), (4.7, 0.34, 0.065)):
        path = curve([(0, 0, 0), polar(lean * 0.45, yaw, height * 0.5), polar(lean, yaw, height)], 5)
        b.tube(path, taper(len(path), 0.009, 0.005), 5, RUST)
        # the seeds sit in clumps that get smaller towards the tip
        for k, at in enumerate((5, 7, 9)):
            size = 1.0 - 0.2 * k
            head(b, path[at] - Vector((0, 0, 0.02)), Vector((0, 0, 1)), [r * size for r in (0.008, 0.023, 0.020, 0.005)], 0.016, 6, [RUST, RUST_LIGHT])


def grass_blade(b, base, yaw, length, width, lean, bend_at, cell):
    """A thin upright blade; bend_at is how far up it is bent over, 1 for a straight one."""
    out, side = polar(1, yaw), polar(1, yaw + math.pi / 2)
    point, points, uvs = Vector(base), [], []
    steps = 5
    for i in range(steps + 1):
        t = i / steps
        pitch = math.pi / 2 - lean * (0.4 + t) - (1.9 if t > bend_at else 0)
        if i: point = point + (out * math.cos(pitch) + Vector((0, 0, math.sin(pitch)))) * (length / steps)
        half = width / 2 * max(0.10, 1 - t ** 2.2)
        points.append([point - side * half, point + out * half * 0.35, point + side * half])
        uvs.append([crops.cell_uv(cell, u, t) for u in (0.0, 0.5, 1.0)])
    b.sheet(points, uvs, 0.005)


def grass(b, leafy=False):
    count, turn, tall = (15, 1.7, 0.21) if leafy else (24, 0.0, 0.29)
    for i in range(count):
        yaw = i * GOLDEN + turn
        r = 0.065 * math.sqrt((i + 0.5) / count)
        length = tall * (1 + 0.28 * math.sin(i * 1.7 + turn))
        grass_blade(b, polar(r, yaw), yaw + 0.7 * math.sin(i * 3.1), length, 0.019, 0.22 + 4.5 * r + 0.15 * math.sin(i * 2.9),
                    0.55 if i % 6 == 4 else 1.0, LEAF if i % 4 == 1 else DRY)
    if leafy: return
    for i, (yaw, height, lean) in enumerate(((0.5, 0.36, 0.06), (2.2, 0.30, 0.10), (3.3, 0.38, 0.03), (4.9, 0.32, 0.11))):
        path = curve([polar(0.012, yaw), polar(lean * 0.4, yaw, height * 0.55), polar(lean, yaw, height)], 4)
        b.tube(path, taper(len(path), 0.0045, 0.003), 4, STRAW)
        # a loose ear: small seeds on both sides, not one bud
        for k in range(6):
            at = path[-1] - (path[-1] - path[-4]) * 0.22 * k
            away = polar(1, yaw + (1.2 if k % 2 else -1.2) + i)
            b.tube([at, at + away * 0.012 + Vector((0, 0, 0.010)), at + away * 0.020 + Vector((0, 0, 0.026))], [0.003, 0.0065, 0.002], 4, [STRAW_LIGHT, STRAW])


WEEDS = {'Dandelion': dandelion, 'Plantain': plantain, 'Thistle': thistle, 'Dock': dock, 'Grass': grass}
LOW, TALL = ('Dandelion', 'Plantain'), ('Grass', 'Thistle', 'Dock')
VERSIONS = [name + kind for name in WEEDS for kind in ('', 'Leafy')]

make_crop = crops.make


def make(name):
    """Weeds are built like the stages of one crop, so they share its texture."""
    base, _, kind = name.partition('_')
    if base != 'Weed': return make_crop(name)
    builder = crops.Builder()
    WEEDS[kind.removesuffix('Leafy')](builder, kind.endswith('Leafy'))
    return base, builder, paint()


crops.make = make


def render(built, out_dir):
    scene, camera = crops.studio()
    for versions in built.values():
        for version in versions: version.hide_render = True
    rng = np.random.default_rng(4)
    bpy.ops.mesh.primitive_plane_add(size=90)
    grass_ground = bpy.context.object
    grass_ground.data.materials.append(crops.flat('Ground', '7F9A3E'))
    soil, dirt = crops.flat('Soil', '6B4428'), crops.flat('Dirt', '9C7A4F')

    def shoot(name, width, height):
        scene.render.resolution_x, scene.render.resolution_y = width, height
        scene.render.filepath = os.path.join(out_dir, name)
        bpy.ops.render.render(write_still=True)

    def slab(x, y, width, depth, material):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, 0.01))
        slab_object = bpy.context.object
        slab_object.scale = (width, depth, 0.05)
        slab_object.data.materials.append(material)
        return slab_object

    def place(name, x, y, size=1.0):
        plant = bpy.data.objects.new('Plant', built[name][0].data)
        plant.location, plant.scale, plant.rotation_euler.z = (x, y, 0.03), (size,) * 3, rng.uniform(0, 6.28)
        scene.collection.objects.link(plant)
        return plant

    # all of them at one scale, a seedling at the end
    row = ['Weed_' + n for n in VERSIONS] + ['Cabbage_Sprout']
    things = [slab(0, 0, len(row) * 0.5 + 0.2, 1.0, soil)] + [place(n, (i - (len(row) - 1) / 2) * 0.5, 0) for i, n in enumerate(row)]
    crops.look(camera, (0, 0, 0.12), 13.6, 0.0, 0.50)
    shoot('Sheet.png', 2000, 480)
    for thing in things: bpy.data.objects.remove(thing)

    # a field: weeds on farmland on the left, crops in the middle, a field gone to dirt on the right
    slab(-1.5, 0, 5.0, 4.0, soil)
    slab(2.5, 0, 3.0, 4.0, dirt)
    for y in range(4):
        for x in range(8):
            px, py = x - 3.5, y - 1.5
            if 2 <= x < 5:
                place(('Carrot_Young', 'Cabbage', 'Tomato_Sprout')[x - 2], px, py)
                continue
            # one main kind in a tile, a few of another; big ones in clumps, small ones round them, a third of them in flower
            names, clumps, count = (LOW, 2, 4) if x < 2 else (TALL, 4, 12)
            main = names[rng.integers(len(names))]
            hearts = [Vector((*rng.uniform(-0.40, 0.40, 2), 0)) for _ in range(clumps)]
            for k in range(count):
                at = hearts[k % clumps] + polar(abs(rng.normal(0, 0.10 if x < 2 else 0.17)), rng.uniform(0, 6.28))
                kind = main if rng.random() < 0.6 else names[rng.integers(len(names))]
                size = (1.05 if k < clumps else rng.uniform(0.5, 0.9)) * (0.85 if x < 2 else 1.0)
                name = kind + ('' if rng.random() < (0.6 if k < clumps else 0.2) else 'Leafy')
                place('Weed_' + name, px + min(0.46, max(-0.46, at.x)), py + min(0.46, max(-0.46, at.y)), size)
    camera.data.lens = 50
    crops.look(camera, (0, 0, 0.1), 11.5, 0.0, 0.87)
    shoot('Field.png', 1800, 1050)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    out_dir = arguments[0]
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    built = {f'Weed_{n}': crops.build(f'Weed_{n}', out_dir) for n in VERSIONS}
    if '--render' not in arguments: return
    compared = os.path.join(out_dir, 'compare')
    os.makedirs(compared, exist_ok=True)
    for name in ('Cabbage', 'Cabbage_Sprout', 'Carrot', 'Carrot_Young', 'Tomato', 'Tomato_Sprout'): built[name] = crops.build(name, compared)
    render(built, out_dir)


main()
