"""Repaints a prepared animal (SM_<Name>.blend from blender_prep.py) with the few flat colours of its drawing.

The generator only paints what the four drawings show, so inner legs and bellies come out blotched. Every texel gets
its place on the body from the UVs; it takes the nearest drawing colour, and the rules for the animal then decide the
places the drawings do not show.

blender -b SM_<Name>.blend -P blender_repaint_animal.py -- <rules.json> <out_dir>

rules.json: {"colours": {"coat": "D0652F", ...}, "size": 1024, "rules": [...], "eyes": {...}}
A rule: {"paint": "dark", "z": [0, 0.24], "x": [..], "y": [..], "only": ["coat"], "inner": true}. Ranges are shares of the
animal's height (z) and of its length and width measured from the middle (-0.5 to 0.5); "inner" keeps to faces that
look towards the middle line or down, "down" to faces that look down; "uneven" roughens the upper z edge by up to that share;
"side" keeps to texels at least that far from the middle line, "oval": [y, z, half y, half z] to a spot seen from the side; "only" keeps to texels that have one of those colours now. Later rules win.
"painted" gives the shade (or list of shades) the generator used for each colour, when it differs from the drawing.
"eyes": {"paint": "dark", "at": [y, z], "size": [half width, half height], "min_x": ...} in shares, painted on both sides.
"""
import json
import os
import sys

import bpy
import numpy as np


def rgb(text):
    return np.array([int(text[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255


def rasterize(mesh, size):
    """Position and normal of the surface under every texel; covered marks the texels a face uses."""
    mesh.calc_loop_triangles()
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers.active.data.foreach_get('uv', uv)
    uv = uv.reshape(-1, 2) * size - 0.5
    co = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get('co', co)
    co = co.reshape(-1, 3)
    position = np.zeros((size, size, 3), np.float32)
    normal = np.zeros((size, size, 3), np.float32)
    covered = np.zeros((size, size), bool)
    for tri in mesh.loop_triangles:
        a, b, c = (uv[i] for i in tri.loops)
        lo = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1, 0)
        hi = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1, size - 1)
        det = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(det) < 1e-9 or (hi < lo).any():
            continue
        xs, ys = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
        v = ((xs - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (ys - a[1])) / det
        w = ((b[0] - a[0]) * (ys - a[1]) - (xs - a[0]) * (b[1] - a[1])) / det
        u = 1 - v - w
        slack = -0.02
        inside = (u >= slack) & (v >= slack) & (w >= slack)
        px, py = xs[inside], ys[inside]
        weights = np.stack([u[inside], v[inside], w[inside]], 1)
        position[py, px] = weights @ co[list(tri.vertices)]
        normal[py, px] = tri.normal
        covered[py, px] = True
    return position, normal, covered


def noise(share, cells, seed):
    """Smooth noise over the body, -1 to 1, with that many cells along the height."""
    points = (share + np.array([0.5, 0.5, 0], np.float32)) * np.array([cells * 0.4, cells, cells], np.float32)
    grid = np.random.default_rng(seed).random((cells + 2,) * 3)
    base = np.clip(points.astype(int), 0, cells)
    part = np.clip(points - base, 0, 1)
    part = part * part * (3 - 2 * part)
    total = 0
    for corner in np.ndindex(2, 2, 2):
        weight = np.prod([part[:, :, i] if corner[i] else 1 - part[:, :, i] for i in range(3)], axis=0)
        total = total + weight * grid[tuple(base[:, :, i] + corner[i] for i in range(3))]
    return total * 2 - 1


def bleed(labels, covered, steps=12):
    """Runs the colours past the edges of the UV islands, so that no seam shows."""
    labels, known = labels.copy(), covered.copy()
    for _ in range(steps):
        for axis, shift in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near, near_known = np.roll(labels, shift, axis), np.roll(known, shift, axis)
            take = ~known & near_known
            labels[take] = near[take]
            known |= take
    return labels


def main():
    rules_path, out_dir = sys.argv[sys.argv.index('--') + 1:][:2]
    with open(rules_path) as file:
        spec = json.load(file)
    obj = next(o for o in bpy.data.objects if o.type == 'MESH' and o.name.startswith('SM_'))
    image = next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE')
    size = spec.get('size', 1024)
    if image.size[0] != size:
        image.scale(size, size)

    pixels = np.empty(size * size * 4, np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(size, size, 4)
    names = list(spec['colours'])
    palette = np.stack([rgb(spec['colours'][n]) for n in names])
    # What the generator painted for each colour; one colour can come out in several shades.
    painted = {n: spec.get('painted', spec['colours'])[n] for n in names}
    shades = [(names.index(n), rgb(shade)) for n, given in painted.items() for shade in ([given] if isinstance(given, str) else given)]
    source = np.stack([shade for _, shade in shades])
    nearest = np.argmin(((pixels[:, :, None, :3] - source[None, None]) ** 2).sum(-1), -1)
    labels = np.array([owner for owner, _ in shades])[nearest]

    position, normal, covered = rasterize(obj.data, size)
    points = position[covered]
    lo, hi = points.min(0), points.max(0)
    share = (position - lo) / (hi - lo)
    share[:, :, :2] -= 0.5
    print('[repaint] bounds', lo.round(2), hi.round(2))

    def between(axis, limits):
        return (share[:, :, axis] >= limits[0]) & (share[:, :, axis] <= limits[1])

    for rule in spec.get('rules', []):
        take = covered.copy()
        for axis, key in enumerate('xyz'):
            if key in rule and not (key == 'z' and 'uneven' in rule):
                take &= between(axis, rule[key])
        if 'uneven' in rule:
            # A fur edge: a slow wave that differs from leg to leg, and small tufts on it.
            edge = rule['uneven'] * (0.65 * noise(share, 9, 3) + 0.35 * noise(share, 34, 4))
            take &= (share[:, :, 2] >= rule['z'][0]) & (share[:, :, 2] <= rule['z'][1] + edge)
        if 'only' in rule:
            take &= np.isin(labels, [names.index(n) for n in rule['only']])
        if rule.get('inner'):
            take &= (normal[:, :, 0] * np.sign(position[:, :, 0]) < 0.25) | (normal[:, :, 2] < -0.5)
        if 'side' in rule:
            take &= np.abs(share[:, :, 0]) >= rule['side']
        if 'oval' in rule:
            y, z, half_y, half_z = rule['oval']
            take &= ((share[:, :, 1] - y) / half_y) ** 2 + ((share[:, :, 2] - z) / half_z) ** 2 <= 1
        if rule.get('down'):
            take &= normal[:, :, 2] < -0.35
        labels[take] = names.index(rule['paint'])
        print(f"[repaint] {rule['paint']}: {int(take.sum())} texels, rule {rule}")

    eyes = spec.get('eyes')
    if eyes:
        clear = np.zeros_like(covered)
        paint = np.zeros_like(covered)
        away = np.abs(share[:, :, 0]) >= eyes.get('min_x', 0)
        across, up = eyes.get('axis', 'y'), eyes['at'][1]
        along = share[:, :, 1] if across == 'y' else np.abs(share[:, :, 0])
        for grow, target in ((eyes.get('clear', 1.8), clear), (1.0, paint)):
            target |= covered & away & (((along - eyes['at'][0]) / (eyes['size'][0] * grow)) ** 2
                                        + ((share[:, :, 2] - up) / (eyes['size'][1] * grow)) ** 2 <= 1) & between(1, eyes.get('y', [-1, 1]))
        labels[clear & (labels == names.index(eyes['paint']))] = names.index(eyes['around'])  # the smudge, not the muzzle
        labels[paint] = names.index(eyes['paint'])

    labels = bleed(labels, covered)
    pixels[:, :, :3] = palette[labels]
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    image.pack()
    os.makedirs(out_dir, exist_ok=True)
    np.savez_compressed(os.path.join(out_dir, obj.name + '_places.npz'), labels=labels.astype(np.uint8), share=share.astype(np.float16), covered=covered)
    image.filepath_raw = os.path.join(out_dir, image.name + '.png')
    image.file_format = 'PNG'
    image.save()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, obj.name + '.blend'))
    print('[repaint] done', names)


main()
