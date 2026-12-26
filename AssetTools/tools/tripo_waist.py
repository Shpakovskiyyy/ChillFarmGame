"""Blender: give every Tripo farmer's Legs module a closed, modelled trouser waist.

    blender.exe -b --factory-startup --python-exit-code 1 -P tripo_waist.py -- [--out DIR] [--renders] [names]

The Legs modules were cut from one scan along a level line, with whatever the sash, coat or apron covered left with
the Torso: on their own they end in flat caps and bitten-out holes. This keeps every scanned face and builds the
trousers behind them: a hip shell with a waistband and two thigh shells, each just inside the scanned trousers and
the cover over them, painted from the trouser texels into a free corner of the atlas. Reads the accepted .blend
files and writes SK_<..>_Legs.fbx, the atlas PNG and a .blend to outputs/tripo/waist/<name>/.
"""
import argparse
from math import cos, pi, sin
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform
from mathutils.interpolate import poly_3d_calc

ASSETS = Path('W:/Dev/Hunyuan3D-2')
sys.dont_write_bytecode = True
sys.path.insert(0, str(ASSETS / 'tools'))
import tripo_recipe  # noqa: E402

TRIPO = ASSETS / 'outputs/tripo'
FARMERS = ('GirlFarmer', 'BeardedFarmer', 'YoungFarmer', 'Fisher', 'Beekeeper', 'Carpenter')
AROUND = 48          # columns of every shell
ROW = 1.4            # target ring spacing, cm
INSET = .35          # how far the shells sit inside the scanned trousers, cm
COVER_INSET = .8     # and inside whatever the torso wears over them, cm
ATLAS_MARGIN = 3     # painted texels around each atlas island
# Waist height above the pelvis bone where the legs were cut far below it (under an apron), cm per cm of hip width.
LOW_WAIST_LIFT = .55
SCRAP_COLOUR = .17   # how far from the trouser colour a covered face has to be to count as a scrap (RGB distance)
# Models whose trousers carry a red smudge of the scan under the sash, seen between its tails: texels this much bluer
# than the cloth above the crotch are repainted (the orange sash scraps are greener and stay).
SMUDGED = {'YoungFarmer': .032}


def source(name):
    if name == 'Carpenter':
        return TRIPO / 'TripoCarpenter/TripoCarpenter.blend', 'SK_TripoCarpenter', 'TripoCarpenter_BaseColor'
    return TRIPO / f'farmers/{name}/{name}.blend', f'SK_{name}', f'T_Tripo{name}_BaseColor'


def smoothstep(value):
    value = min(1., max(0., value))
    return value * value * (3 - 2 * value)


class Surface:
    """The scanned faces of one module (no closing caps), for ray casts, weights and colours."""

    def __init__(self, obj, atlas):
        mesh = obj.data
        mesh.calc_loop_triangles()
        closure = mesh.attributes.get('ModuleClosure')
        uv = mesh.uv_layers.active.data
        self.obj = obj
        self.points = [v.co.copy() for v in mesh.vertices]
        self.tris, self.uvs = [], []
        for tri in mesh.loop_triangles:
            if closure and closure.data[tri.polygon_index].value:
                continue
            self.tris.append(tuple(tri.vertices))
            textured = mesh.materials[tri.material_index].name == atlas
            self.uvs.append([uv[i].uv.copy() for i in tri.loops] if textured else None)
        self.tree = BVHTree.FromPolygons(self.points, self.tris, all_triangles=True)

    def ray(self, origin, direction, reach=45.):
        hit = self.tree.ray_cast(origin, direction, reach)
        return None if hit[0] is None else hit[3]

    def nearest(self, point):
        where, _, index, distance = self.tree.find_nearest(point)
        return where, index, distance

    def weights(self, point):
        where, index, distance = self.nearest(point)
        corners = self.tris[index]
        shares = poly_3d_calc([self.points[i] for i in corners], where)
        names = [g.name for g in self.obj.vertex_groups]
        out = {}
        for share, i in zip(shares, corners):
            for group in self.obj.data.vertices[i].groups:
                out[names[group.group]] = out.get(names[group.group], 0.) + share * group.weight
        return out, distance

    def colour(self, where, index, pixels):
        if self.uvs[index] is None:
            return None
        corners = [self.points[i] for i in self.tris[index]]
        flat = [Vector((*u, 0)) for u in self.uvs[index]]
        at = barycentric_transform(where, *corners, *flat)
        height, width = pixels.shape[:2]
        return pixels[int(at.y % 1 * height) % height, int(at.x % 1 * width) % width, :3]


def free_square(objects, atlas, size):
    """The largest square of the atlas no face uses, as (x, y, side) in texels, origin bottom left."""
    cell = 4
    cells = size // cell
    used = np.zeros((cells, cells), bool)
    for obj in objects:
        mesh = obj.data
        mesh.calc_loop_triangles()
        uv = mesh.uv_layers.active.data
        for tri in mesh.loop_triangles:
            if mesh.materials[tri.material_index].name != atlas:
                continue
            corners = np.array([uv[i].uv[:] for i in tri.loops]) % 1. * cells
            low = np.floor(corners.min(0)).astype(int).clip(0, cells - 1)
            high = np.ceil(corners.max(0)).astype(int).clip(0, cells - 1)
            used[low[1]:high[1] + 1, low[0]:high[0] + 1] = True
    table = np.zeros((cells, cells), int)
    best = (0, 0, 0)
    for y in range(cells):
        for x in range(cells):
            if not used[y, x]:
                table[y, x] = 1 + (min(table[y - 1, x], table[y, x - 1], table[y - 1, x - 1]) if x and y else 0)
                if table[y, x] > best[0]:
                    best = (table[y, x], x, y)
    side, x, y = best
    return (x - side + 1) * cell, (y - side + 1) * cell, side * cell


def rings(low, high):
    count = max(3, int(round((high - low) / ROW)) + 1)
    return np.linspace(low, high, count)


def fill(known, prior):
    """Radii on a (row, column) grid: known where the scan was hit, relaxed from those elsewhere, else the prior."""
    grid = np.where(np.isnan(known), prior, known)
    hole = np.isnan(known)
    for _ in range(200):
        around = np.roll(grid, 1, 1) + np.roll(grid, -1, 1)
        up = np.vstack((grid[1:], grid[-1:]))
        down = np.vstack((grid[:1], grid[:-1]))
        relaxed = (around + up + down) / 4
        grid = np.where(hole, .97 * relaxed + .03 * prior, grid)
    return grid


def measure(centres, prior, legs, torso, limit):
    """One radius per ring and column: inside the scanned trousers, else inside the cover, else the prior."""
    shape = (len(centres), AROUND)
    known, ceiling = np.full(shape, np.nan), np.full(shape, np.inf)
    for row, centre in enumerate(centres):
        for column in range(AROUND):
            angle = 2 * pi * column / AROUND
            direction = Vector((cos(angle), sin(angle), 0))
            hit = legs.ray(centre, direction)
            if hit is not None and hit < 1.35 * prior[row, column]:
                known[row, column] = hit - INSET
                ceiling[row, column] = hit - INSET
            over = torso.ray(centre, direction)
            if over is not None and over > .45 * prior[row, column]:
                ceiling[row, column] = min(ceiling[row, column], over - COVER_INSET)
            ceiling[row, column] = min(ceiling[row, column], limit(centre, angle))
    radius = fill(known, prior)
    radius = np.minimum(radius, ceiling)
    for _ in range(3):
        smooth = (np.roll(radius, 1, 1) + np.roll(radius, -1, 1) + 2 * radius) / 4
        smooth[1:-1] = (smooth[:-2] + 2 * smooth[1:-1] + smooth[2:]) / 4
        radius = np.minimum(smooth, ceiling)
    return np.maximum(radius, 1.5)


def point(centre, angle, radius):
    return centre + Vector((cos(angle) * radius, sin(angle) * radius, 0))


def shell(centres, radius):
    return [[point(c, 2 * pi * i / AROUND, radius[row, i]) for i in range(AROUND)] for row, c in enumerate(centres)]


def paint(pixels, island, grid, legs, cloth, band_rows, seed):
    """Texels of one island: the scan's own colour where the scan is close, the cloth colour elsewhere."""
    x0, y0, width, height = island
    noise = np.random.default_rng(seed)
    coarse = noise.normal(0, 1, (height // 6 + 3, width // 6 + 3))
    colours = np.zeros((height, width, 3))
    base, spread = cloth
    for j in range(height):
        v = j / max(1, height - 1) * (len(grid) - 1)
        row = min(int(v), len(grid) - 2)
        fv = v - row
        for i in range(width):
            u = i / width * AROUND
            column, fu = int(u) % AROUND, u - int(u)
            after = (column + 1) % AROUND
            at = (grid[row][column].lerp(grid[row][after], fu)).lerp(grid[row + 1][column].lerp(grid[row + 1][after], fu), fv)
            where, index, distance = legs.nearest(at)
            found = legs.colour(where, index, pixels)
            grain = coarse[int(j / 6), int(i / 6)] * spread * .35
            flat = base + grain
            if found is not None and np.linalg.norm(found - base) < .16:
                flat = found + (flat - found) * smoothstep((distance - .4) / 3.)
            from_top = len(grid) - 1 - v
            if from_top < band_rows:
                flat = base * .80 + grain
                if from_top > band_rows - .45:
                    flat = base * .58
                elif from_top < .25:
                    flat = base * .92
            colours[j, i] = flat
    for _ in range(2):
        colours[1:-1] = (colours[:-2] + 2 * colours[1:-1] + colours[2:]) / 4
        colours[:, 1:-1] = (colours[:, :-2] + 2 * colours[:, 1:-1] + colours[:, 2:]) / 4
    padded = np.pad(colours, ((ATLAS_MARGIN, ATLAS_MARGIN), (ATLAS_MARGIN, ATLAS_MARGIN), (0, 0)), mode='edge')
    pixels[y0 - ATLAS_MARGIN:y0 + height + ATLAS_MARGIN, x0 - ATLAS_MARGIN:x0 + width + ATLAS_MARGIN, :3] = padded
    return colours


def add_shell(bm, obj, grid, island, size, slot, weigh, *, top):
    """Stitch one painted shell into the legs, closed at both ends, UVs in its own atlas island."""
    uv = bm.loops.layers.uv.active
    deform = bm.verts.layers.deform.verify()
    closure = bm.faces.layers.int.get('ModuleClosure')
    groups = {g.name: g.index for g in obj.vertex_groups}
    x0, y0, width, height = island

    def vertex(co, own=None):
        v = bm.verts.new(co)
        weights = sorted((own or weigh(co)).items(), key=lambda kv: -kv[1])[:4]
        total = sum(w for _, w in weights)
        for name, weight in weights:
            if name not in groups:
                groups[name] = obj.vertex_groups.new(name=name).index
            v[deform][groups[name]] = weight / total
        return v

    def coord(column, row):
        return ((x0 + column / AROUND * width) / size, (y0 + row / (len(grid) - 1) * (height - 1) + .5) / size)

    def face(verts, coords):
        made = bm.faces.new(verts)
        made.material_index = slot
        made.smooth = True
        made[closure] = 0
        for loop, at in zip(made.loops, coords):
            loop[uv].uv = at

    rows = [[vertex(co) for co in ring] for ring in grid]
    for r in range(len(rows) - 1):
        for i in range(AROUND):
            j = (i + 1) % AROUND
            face((rows[r][i], rows[r][j], rows[r + 1][j], rows[r + 1][i]),
                 (coord(i, r), coord(i + 1, r), coord(i + 1, r + 1), coord(i, r + 1)))
    for ring, index, lid in ((rows[0], 0, False), (rows[-1], len(rows) - 1, True)):
        centre = sum((v.co for v in ring), Vector()) / AROUND
        if lid and top:
            centre.z -= 1.2      # a waistband with a shallow dip, not a dome
        # The centre moves with its ring: looked up on its own it lands on the pelvis and pulls out a spike in a bend.
        around = [weigh(v.co) for v in ring]
        core = vertex(centre, {k: sum(w.get(k, 0.) for w in around) / AROUND for k in set().union(*around)})
        for i in range(AROUND):
            j = (i + 1) % AROUND
            pin = coord(i + .5, index)
            face((ring[i], ring[j], core) if lid else (ring[j], ring[i], core), (pin, pin, pin))


def build(name, out):
    path, prefix, image_name = source(name)
    bpy.ops.wm.open_mainfile(filepath=str(path))
    legs_obj, torso_obj = bpy.data.objects[f'{prefix}_Legs'], bpy.data.objects[f'{prefix}_Torso']
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    atlas = f'M_Tripo{name}'
    image = next(n.image for n in bpy.data.materials[atlas].node_tree.nodes
                 if n.type == 'TEX_IMAGE' and n.image.name.startswith(image_name))
    if image.packed_file:
        image.unpack(method='REMOVE')     # or the packed original keeps being shown and embedded
        image.reload()
    size = image.size[0]
    pixels = np.empty(size * size * 4, np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(size, size, 4)
    legs, torso = Surface(legs_obj, atlas), Surface(torso_obj, atlas)

    bones = arm.data.bones
    hip = bones['thigh_l'].head_local
    knee = bones['calf_l'].head_local
    pelvis = bones['pelvis'].head_local
    hip_x = abs(hip.x)
    scan_top = max(v.co.z for v in legs_obj.data.vertices)
    waist = scan_top if scan_top > pelvis.z else pelvis.z + LOW_WAIST_LIFT * hip_x
    cy = (hip.y + pelvis.y) / 2
    probe = legs.tree.ray_cast(Vector((0, cy, knee.z)), Vector((0, 0, 1)), waist - knee.z)
    crotch = probe[0].z if probe[0] is not None else hip.z - .6 * hip_x
    closure = legs_obj.data.attributes['ModuleClosure'].data
    middle = (scan_top + min(v.co.z for v in legs_obj.data.vertices)) / 2
    caps = [p for p in legs_obj.data.polygons if closure[p.index].value and p.center.z > middle]
    lowest = min((legs_obj.data.vertices[i].co.z for p in caps for i in p.vertices), default=scan_top)

    # Trouser colour: the median of the scanned legs between the crotch and the old cut, else of all of them.
    samples = []
    for index, tri in enumerate(legs.tris):
        centre = sum((legs.points[i] for i in tri), Vector()) / 3
        if centre.z > knee.z and legs.uvs[index] is not None:
            samples.append(legs.colour(centre, index, pixels))
    samples = np.array(samples)
    base = np.median(samples, axis=0)
    near = samples[np.linalg.norm(samples - base, axis=1) < .12]
    cloth = base, float(near.std(axis=0).mean())

    hips_z = rings(min(crotch + .8, waist - 6), waist)
    hip_centres = [Vector((0, cy, z)) for z in hips_z]
    prior = np.array([[1 / np.hypot(cos(2 * pi * i / AROUND) / (1.85 * hip_x), sin(2 * pi * i / AROUND) / (1.25 * hip_x))
                       for i in range(AROUND)] for _ in hips_z])
    hips = measure(hip_centres, prior, legs, torso, lambda centre, angle: 99.)
    # The lowest rings tuck in so the barrel does not stick out under the legs' crotch.
    hips[0] *= .90
    grids = {'hips': shell(hip_centres, hips)}

    low = max(knee.z - 10., min(lowest, scan_top) - 4.)
    low = min(low, crotch - 5.)
    for side, sign in (('l', 1), ('r', -1)):
        top = min(crotch + 6., waist - 2.)
        zs = rings(low, top)
        start, end = bones[f'thigh_{side}'].head_local, bones[f'calf_{side}'].head_local
        centres = []
        for z in zs:
            t = min(1., max(0., (start.z - z) / (start.z - end.z)))
            c = start.lerp(end, t)
            centres.append(Vector((c.x, c.y, z)))
        prior = np.full((len(zs), AROUND), .92 * hip_x)

        def limit(centre, angle, sign=sign):
            inward = -cos(angle) * sign
            return (abs(centre.x) - .15) / inward if inward > .05 else 99.

        grids[side] = shell(centres, measure(centres, prior, legs, torso, limit))

    # Scraps the cut left on the legs under the sash, coat or apron: not trouser cloth, or the ragged edge of an
    # apron cut. Only where the torso covers them, so nothing that shows on the whole character changes.
    under_apron = scan_top < pelvis.z
    scraps = set()
    mesh = legs_obj.data
    mesh.calc_loop_triangles()
    uv = mesh.uv_layers.active.data
    for tri in mesh.loop_triangles:
        centre = sum((mesh.vertices[i].co for i in tri.vertices), Vector()) / 3
        if closure[tri.polygon_index].value or centre.z < (lowest if under_apron else crotch - 3.):
            continue
        outward = Vector((centre.x, centre.y - cy, 0)).normalized()
        if torso.tree.ray_cast(centre + outward * .05, outward, 12.)[0] is None:
            continue
        at = sum((uv[i].uv for i in tri.loops), Vector((0, 0))) / 3
        colour = pixels[int(at.y % 1 * size) % size, int(at.x % 1 * size) % size, :3]
        if under_apron or np.linalg.norm(colour - base) > SCRAP_COLOUR:
            scraps.add(tri.polygon_index)

    if name in SMUDGED:
        painted = 0
        for tri in mesh.loop_triangles:
            if closure[tri.polygon_index].value or mesh.materials[tri.material_index].name != atlas:
                continue
            if max(mesh.vertices[i].co.z for i in tri.vertices) < crotch:
                continue
            a, b, c = (np.array(uv[i].uv[:]) % 1. * size for i in tri.loops)
            first = np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1
            last = np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1
            area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if (last - first).max() > size // 4 or abs(area) < 1e-6:
                continue
            xs, ys = np.meshgrid(np.arange(first[0], last[0]).clip(0, size - 1), np.arange(first[1], last[1]).clip(0, size - 1))
            inside = np.ones(xs.shape, bool)
            for start, end in ((a, b), (b, c), (c, a)):
                edge = end - start
                side = (edge[0] * (ys + .5 - start[1]) - edge[1] * (xs + .5 - start[0])) * np.sign(area)
                inside &= side > -1.5 * np.linalg.norm(edge)      # a texel and a half beyond the edge, for filtering
            texel = pixels[ys, xs, :3] - base
            smudge = inside & (texel[..., 2] > SMUDGED[name]) & (texel[..., 1] < .035)      # redder than cloth, not orange
            pixels[ys[smudge], xs[smudge], :3] = base
            painted += int(smudge.sum())
        print(f'WAIST {name}: {painted} smudged texels repainted', flush=True)

    bx, by, square = free_square([o for o in bpy.data.objects if o.name.startswith(prefix)], atlas, size)
    inner = square - 4 * ATLAS_MARGIN
    if inner < 60:
        raise RuntimeError(f'{name}: only {square} free texels in the atlas')
    half = inner // 2
    m = ATLAS_MARGIN
    islands = {'hips': (bx + m, by + m + half + 2 * m, inner + 2 * m, half),
               'l': (bx + m, by + m, half, half), 'r': (bx + m + half + 2 * m, by + m, half, half)}
    band = 2.6 / ROW
    for seed, (key, grid) in enumerate(grids.items()):
        paint(pixels, islands[key], grid, legs, cloth, band if key == 'hips' else 0, seed + 11)

    def weigh(co):
        own, distance = legs.weights(co)
        if distance < 1.2:
            return own
        over, _ = torso.weights(co)
        share = smoothstep((distance - 1.2) / 3.)
        mixed = {k: (1 - share) * own.get(k, 0.) + share * over.get(k, 0.) for k in own.keys() | over.keys()}
        # Trousers never follow the arms, hands or head.
        kept = {k: w for k, w in mixed.items() if k.startswith(('pelvis', 'spine_01', 'spine_02', 'thigh', 'calf'))}
        return kept or {'pelvis': 1.}

    # Weights come from the scan, so take them before the mesh changes.
    cached = {tuple(co): weigh(co) for grid in grids.values() for ring in grid for co in ring}

    def weigh_cached(co):
        return cached.get(tuple(co)) or weigh(co)

    # Below the crotch a trouser leg follows its own leg. Where the scan there is apron or coat, its weights hang the
    # cloth from the pelvis and the leg tears away from it.
    for side in 'lr':
        for ring in grids[side]:
            for co in ring:
                if co.z >= crotch:
                    continue
                own = cached[tuple(co)]
                leg = {k: w for k, w in own.items() if k in (f'thigh_{side}', f'calf_{side}')}
                if sum(leg.values()) < .6:
                    calf = smoothstep((knee.z + 4. - co.z) / 8.)
                    leg = {f'thigh_{side}': 1. - calf, f'calf_{side}': calf}
                share = smoothstep((crotch - co.z) / 4.)
                total = sum(leg.values())
                cached[tuple(co)] = {k: (1. - share) * own.get(k, 0.) + share * leg.get(k, 0.) / total
                                     for k in own.keys() | leg.keys()}

    mesh = legs_obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    # The old flat caps of the top go: the shells behind close the trousers, with real cloth where they were.
    old = [bm.faces[i] for i in sorted({p.index for p in caps} | scraps)]
    bmesh.ops.delete(bm, geom=old, context='FACES')
    slot = next(i for i, mat in enumerate(mesh.materials) if mat.name == atlas)
    if under_apron:
        # The scan hung some of the trousers from the pelvis with the apron; in a bend those tear into long flaps.
        deform = bm.verts.layers.deform.verify()
        groups = {g.name: g.index for g in legs_obj.vertex_groups}
        hung = {i for n, i in groups.items() if n == 'pelvis' or n.startswith('spine')}
        for v in bm.verts:
            share = smoothstep((crotch - v.co.z) / 4.)
            moved = sum(w for i, w in v[deform].items() if i in hung) * share
            if moved <= 0.:
                continue
            side = 'l' if v.co.x > 0 else 'r'
            calf = smoothstep((knee.z + 4. - v.co.z) / 8.)
            for i in hung & set(v[deform].keys()):
                v[deform][i] *= 1. - share
            for bone, part in ((f'thigh_{side}', 1. - calf), (f'calf_{side}', calf)):
                v[deform][groups[bone]] = v[deform].get(groups[bone], 0.) + moved * part
    for key, grid in grids.items():
        add_shell(bm, legs_obj, grid, islands[key], size, slot, weigh_cached, top=key == 'hips')
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    print(f'WAIST {name}: waist {waist:.1f} crotch {crotch:.1f} thighs from {low:.1f}, {len(old)} cap and scrap faces out, '
          f'atlas square {square}, legs {len(mesh.polygons)} triangles, cloth {(base * 255).round()}', flush=True)

    out.mkdir(parents=True, exist_ok=True)
    png = out / f'{image_name}.png'
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    image.filepath_raw = str(png)
    image.file_format = 'PNG'
    image.save()
    image.reload()
    image.pack()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(out / f'{name}.blend'))
    tripo_recipe.export_fbx(str(out / f'{legs_obj.name}.fbx'), [legs_obj, arm], {'MESH', 'ARMATURE'})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=TRIPO / 'waist')
    parser.add_argument('names', nargs='*')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    for name in args.names or FARMERS:
        build(name, args.out / name)


main()
