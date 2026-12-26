"""Blender: the farmers' backpack straps, fitted to each torso, and the pack without its old folded loops.

    blender.exe -b --factory-startup --python-exit-code 1 -P tripo_straps.py -- [--out DIR] [names]

Each farmer gets SK_<model>_Straps: two leather bands from the top of the pack over the shoulders, down the chest,
under the arms and back to the pack's lower corners, lying on the clothes, with a buckle each, skinned to the body's
skeleton and worn like any other part. Their two ends ride on the pack's own bone, so they stay joined to it.
The pack (SK_Backpack_Strapless) is the game's pack with the loops cut off. Reads the finished .blend files and
never writes them. pack_socket.json (beside this script's outputs) says where the game carries the pack on each body.
"""
import argparse
import json
from math import cos, pi, radians, sin
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tripo_recipe  # noqa: E402

ASSETS = Path('W:/Dev/Hunyuan3D-2')
TRIPO = ASSETS / 'outputs/tripo'
PACK = ASSETS / 'outputs/ue/Backpack.blend'
FARMERS = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer')
# A padded band over the shoulder, a plain webbing strap below the buckle (cm).
PADDED = {'YoungFarmer': 4.6, 'GirlFarmer': 4.4, 'BeardedFarmer': 5.6}
PAD_THICK = 1.3
WIDTH = 3.0
THICK = .75
GAP = .35            # between the clothes and the inside of the strap
STEP = 1.1           # between cross-sections
TIED = 9.            # cm of each end over which the weights go to the pack's bone
PACK_BONE = 'spine_03'
# The pack and the sewn ends follow the middle of the back: on the upper spine it stands off in a bend.
TIE_BONE = 'spine_02'
# In the pack's own space (cm, straps side +Y): where the two ends of the left strap are sewn on.
TOP_END = Vector((7.5, 7.0, 36.0))
LOW_END = Vector((12.0, 8.8, 17.0))     # nearer the middle on a narrow body
SEWN_IN = 2.5       # cm inside the ribs the lower end is sewn to the pack
SINK_MOST = 1.3     # cm the tilted pack may press into the clothes anywhere
# The old loops are what stands behind the back panel.
PANEL = 10.6
SINK = .8            # cm the panel presses into the clothes, so no daylight shows between
# Where a strap crosses the shoulder, as a share of the way to the joint; the bearded one's collar stands wide.
SPREAD = {'YoungFarmer': .56, 'GirlFarmer': .78, 'BeardedFarmer': .64}
# How high the head part's collar is taken into account: cm above the upper arm's joint, the bearded one's above the
# neck's. Higher, and a strap climbs the neck.
COLLAR = {'YoungFarmer': ('upperarm_l', 9.), 'GirlFarmer': ('upperarm_l', 6.), 'BeardedFarmer': ('neck_01', 8.5)}
ARMS = ('upperarm', 'lowerarm', 'hand', 'thumb', 'index', 'middle', 'ring', 'pinky')


class Body:
    """The torso without its arms, for laying a band on it."""

    def __init__(self, obj):
        mesh = obj.data
        mesh.calc_loop_triangles()
        names = {g.index: g.name for g in obj.vertex_groups}
        self.points = [obj.matrix_world @ v.co for v in mesh.vertices]
        self.weights = [{names[g.group]: g.weight for g in v.groups if g.weight > .001} for v in mesh.vertices]
        arm = [sum(w for n, w in weights.items() if n.startswith(ARMS)) > .5 for weights in self.weights]
        self.tris = [tuple(t.vertices) for t in mesh.loop_triangles if not any(arm[i] for i in t.vertices)]
        self.tree = BVHTree.FromPolygons(self.points, self.tris)
        # Weights come from the torso alone: a strap that followed the neck would lift as the head turns.
        self.torso_tris, self.torso_tree = self.tris[:], self.tree

    def add_collar(self, obj, span, top):
        """The head part brings the top of the collar over the shoulders: a strap lies on that too. Only between
        the depths of `span` and below `top`, so that beards and hair still hang over the straps."""
        mesh = obj.data
        mesh.calc_loop_triangles()
        names = {g.index: g.name for g in obj.vertex_groups}
        first = len(self.points)
        self.points += [obj.matrix_world @ v.co for v in mesh.vertices]
        self.weights += [{names[g.group]: g.weight for g in v.groups if g.weight > .001} for v in mesh.vertices]
        added = [tuple(first + i for i in t.vertices) for t in mesh.loop_triangles]
        self.tris += [t for t in added if all(span[0] < self.points[i].y < span[1] and self.points[i].z < top for i in t)]
        self.tree = BVHTree.FromPolygons(self.points, self.tris)

    def lay(self, point, clear):
        """The point moved off the body until it is `clear` from the surface, and the outward direction there."""
        where, normal, index, distance = self.tree.find_nearest(point)
        away = point - where
        outside = away.dot(normal) >= 0
        out = (away if outside else -away).normalized() if distance > 1e-4 else normal
        # Near an edge the face normal is the better guide.
        out = (out + normal).normalized()
        if not outside or distance < clear:
            point = where + out * clear
        return point, out

    def weights_at(self, point):
        where, _, index, _ = self.torso_tree.find_nearest(point)
        corners = self.torso_tris[index]
        shares = poly_3d_calc([self.points[i] for i in corners], where)
        mixed = {}
        for corner, share in zip(corners, shares):
            for name, weight in self.weights[corner].items():
                # The upper arm too: the shirt by the armpit moves with it and would swallow a strap left behind.
                if name.startswith(('pelvis', 'spine', 'clavicle', 'neck', 'upperarm')):
                    mixed[name] = mixed.get(name, 0.) + share * weight
        total = sum(mixed.values())
        return {n: w / total for n, w in mixed.items()} if total > .05 else {TIE_BONE: 1.}

    def ray(self, origin, direction, reach=80.):
        return self.tree.ray_cast(origin, direction.normalized(), reach)[0]


def catmull(points, step):
    """A smooth line through the points, resampled about every `step` cm."""
    ext = [points[0] * 2 - points[1]] + points + [points[-1] * 2 - points[-2]]
    fine = []
    for i in range(1, len(ext) - 2):
        a, b, c, d = ext[i - 1:i + 3]
        for k in range(20):
            t = k / 20
            fine.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                              + (3 * b - a - 3 * c + d) * t * t * t))
    fine.append(points[-1])
    return resample(fine, step)


def resample(line, step):
    lengths = [0.]
    for a, b in zip(line, line[1:]):
        lengths.append(lengths[-1] + (b - a).length)
    count = max(2, round(lengths[-1] / step) + 1)
    out, j = [], 0
    for i in range(count):
        at = lengths[-1] * i / (count - 1)
        while j < len(line) - 2 and lengths[j + 1] < at:
            j += 1
        span = lengths[j + 1] - lengths[j]
        out.append(line[j].lerp(line[j + 1], (at - lengths[j]) / span if span > 1e-6 else 0.))
    return out


def route(body, bones, top, low, side, spread):
    """Control points of one strap, from the pack's top to its lower corner; side is +1 for the left."""
    shoulder = bones[f'upperarm_{"l" if side > 0 else "r"}'].head_local
    spine = bones[PACK_BONE].head_local
    y = shoulder.y
    x = side * abs(shoulder.x) * spread
    armpit = shoulder.z - abs(shoulder.x) * .62

    def back(px, z):
        hit = body.ray(Vector((px, y + 40, z)), Vector((0, -1, 0)))
        return hit or Vector((px, y + 6, z))

    def front(px, z):
        hit = body.ray(Vector((px, y - 40, z)), Vector((0, 1, 0)))
        return hit or Vector((px, y - 6, z))

    def above(px, py):
        hit = body.ray(Vector((px, py, shoulder.z + 30)), Vector((0, 0, -1)))
        return hit or Vector((px, py, shoulder.z + 3))

    def around(angle, z):
        """The surface `angle` degrees round from the front towards this side, at height z."""
        way = Vector((side * np.sin(np.radians(angle)), -np.cos(np.radians(angle)), 0))
        axis = Vector((0, y, z))
        for drop in (0, 1, 2, 3, 4):
            hit = body.ray(axis - Vector((0, 0, drop)) + way * 45, -way)
            if hit and (hit - axis).dot(way) > 5:
                return hit + way * lift
        return axis + way * 10

    lift = GAP + PAD_THICK / 2
    crest = above(x, y)
    chest = front(x * 1.12, armpit + 3)
    # The pack is wider than a narrow body: sewn on further in there, or its strap shows as a loop beside the waist.
    ribs = abs(around(90, low.z + 2).x)
    low = Vector((side * min(abs(low.x), ribs - SEWN_IN), low.y, low.z))
    # High in the armpit, where the sleeve covers the turn: lower down it showed from the front as a hook.
    under = max(armpit + .5, low.z + 6)
    # Under the arm the band goes round the side and straight on back to the pack: no point may turn it inwards
    # or downwards again, which showed from the front as a curl at the waist.
    flank = around(90, under)
    flank.x = side * max(abs(flank.x), abs(chest.x))

    def between(a, b, share):
        at = a.lerp(b, share)
        return at

    points = [
        top,
        back(x, crest.z - 4) + Vector((0, lift, 0)),
        above(x, y + 2.5) + Vector((0, 0, lift)),
        crest + Vector((0, 0, lift)),
        above(x, y - 2.5) + Vector((0, 0, lift)),
        front(x, crest.z - 5) + Vector((0, -lift, 0)),
        chest + Vector((0, -lift, 0)),
        between(chest, flank, .5),
        flank,
        between(flank, low, .5),
        low,
    ]
    print(f'STRAP route {side}: armpit {armpit:.1f} ribs {ribs:.1f} ' +
          ' '.join(f'({p.x:.0f},{p.y:.0f},{p.z:.0f})' for p in points), flush=True)
    return points


def settle(body, line, clear, rounds=40):
    """Draw the band tight over the body: smooth it, then keep it outside. It never sags below its lower end: over a
    belly it would slide down and climb back to the pack, a hook at the waist."""
    floor = line[-1].z - .5
    for _ in range(rounds):
        line = [line[0]] + [line[i] * .5 + (line[i - 1] + line[i + 1]) * .25 for i in range(1, len(line) - 1)] + [line[-1]]
        line = [line[0]] + [body.lay(p, clear)[0] for p in line[1:-1]] + [line[-1]]
        for p in line:
            p.z = max(p.z, floor)
        line = resample(line, STEP)
    # Folds and collar edges leave sideways kinks: a strap runs straight across them.
    for _ in range(30):
        for i in range(1, len(line) - 1):
            line[i].x = line[i].x * .5 + (line[i - 1].x + line[i + 1].x) * .25
    normals = [body.lay(p, clear)[1] for p in line]
    for _ in range(12):
        normals = [normals[0]] + [(normals[i - 1] + normals[i] * 2 + normals[i + 1]).normalized()
                                  for i in range(1, len(normals) - 1)] + [normals[-1]]
    # Under a belly the surface faces the ground, and a strap lifted that way would sag into a hook.
    for n in normals:
        if n.z < -.15:
            n.z = -.15
            n.normalize()
    return line, normals


# Around one cross-section, in half widths and half thicknesses: a flat band with soft edges.
SECTION = ((-1, -.45), (-.8, -1), (.8, -1), (1, -.45), (1, .45), (.8, 1), (-.8, 1), (-1, .45))


def outside(body, point, clear):
    where, normal, _, distance = body.tree.find_nearest(point)
    return distance >= clear and (point - where).dot(normal) >= 0


def covered(body, point, out, reach=4.):
    """How far a point has to go along `out` to be above every layer over it: a collar lies on the shirt, and under
    the collar is still nearer to the shirt's outside than to anything else."""
    hit = body.tree.ray_cast(point + out * reach, -out, reach + GAP * .6)[0]
    return 0. if hit is None else max(0., (hit - point).dot(out) + GAP * .6)


def under_arm(line, normals, at, side):
    """Redraw the band from below the buckle to the pack as one curve. There the torso has no surface of its own,
    only the hole the arm was taken from, and a band laid on its edges zigzags. Returns where the curve starts."""
    start = min(at + 3, len(line) - 5)
    first, last = line[start], line[-1]
    reach = abs(first.x) + 1.5
    third = max(3., (last - first).length / 3)
    lead = first + (first - line[start - 4]).normalized() * third
    trail = Vector((side * reach, last.y - third * 1.5, last.z))
    curve = [first * (1 - t) ** 3 + lead * 3 * t * (1 - t) ** 2 + trail * 3 * t * t * (1 - t) + last * t ** 3
             for t in (k / 80 for k in range(81))]
    drawn = resample(curve, STEP)
    out, end = normals[start], normals[-1]
    flat = Vector((side, 0, 0))
    turned = []
    for i in range(len(drawn)):
        share = i / (len(drawn) - 1)
        near = out.lerp(flat, min(1., share * 3))
        turned.append(near.lerp(end, max(0., share * 3 - 2)).normalized())
    line[start:] = drawn
    normals[start:] = turned
    return start


def band(body, line, normals, sizes, drawn):
    """Cross-section rings of a strap. A ring keeps its shape and is lifted as a whole until all of it clears the
    clothes, and the lift is evened along the strap, so folds and collars do not kink the leather."""
    frames = []
    for i, (at, out) in enumerate(zip(line, normals)):
        along = (line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]).normalized()
        across = along.cross(out).normalized()
        frames.append((at, across, across.cross(along).normalized()))
    shape = [[frames[i][1] * (u * sizes[i][0] / 2) + frames[i][2] * (v * sizes[i][1] / 2) for u, v in SECTION]
             for i in range(len(line))]
    need = []
    for i, (at, _, out) in enumerate(frames):
        lift = 0.
        # The two sewn ends lie in the pack's own leather.
        if 3 <= i < min(len(line) - 3, drawn):
            while lift < 2.5 and not all(outside(body, at + offset + out * lift, GAP * .6)
                                         for offset, (_, v) in zip(shape[i], SECTION) if v < 0):
                lift += .1
            # The inner face, finely: across it, and halfway to the neighbouring sections.
            for offset, (_, v) in zip(shape[i], SECTION):
                if v >= 0:
                    continue
                for share in (-.5, 0., .5):
                    other = line[min(max(i + (1 if share > 0 else -1), 0), len(line) - 1)]
                    base = at.lerp(other, abs(share))
                    for wide in (1., .35):
                        inner = offset + frames[i][1] * ((wide - 1) * offset.dot(frames[i][1]))
                        lift = max(lift, covered(body, base + inner, out))
        need.append(lift)
    wide = [max(need[max(i - 3, 0):i + 4]) for i in range(len(need))]
    even = [sum(wide[max(i - 3, 0):i + 4]) / len(wide[max(i - 3, 0):i + 4]) for i in range(len(wide))]
    for i, (at, _, out) in enumerate(frames):
        # None at the very end: it runs into the pack, and a lift there fades unevenly and kinks it.
        line[i] = at + out * even[i] * min(1., (len(line) - 1 - i) / 9)
        line[i].z = max(line[i].z, at.z - .3)       # a lift never drags the band down
    return [[line[i] + offset for offset in shape[i]] for i in range(len(line))]


def buckle(line, normals, at, thick):
    """A square metal frame lying on the strap: boxes as (centre, along, across, out, half sizes)."""
    along = (line[at + 1] - line[at - 1]).normalized()
    out = normals[at]
    across = along.cross(out).normalized()
    out = across.cross(along).normalized()
    centre = line[at] + out * (thick / 2 + .3)
    wide, tall, bar = WIDTH / 2 + .55, 1.7, .38
    return [(centre + along * (s * tall), along, across, out, (bar, wide + bar, bar)) for s in (-1, 1)] + \
           [(centre + across * (s * wide), along, across, out, (tall, bar, bar)) for s in (-1, 1)] + \
           [(centre, along, across, out, (tall, bar * .7, bar * .8))]


def swatches(pack):
    """UV rectangles of plain leather and of buckle metal in the pack's atlas."""
    mesh = pack.data
    mesh.calc_loop_triangles()
    uv = mesh.uv_layers.active.data
    image = next(n.image for n in mesh.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE')
    w, h = image.size
    pixels = np.array(image.pixels[:], np.float32).reshape(h, w, 4)

    def colour(at):
        return pixels[int(at[1] % 1 * h) % h, int(at[0] % 1 * w) % w, :3]

    leather, metal = [], []
    for tri in mesh.loop_triangles:
        corners = [np.array(uv[i].uv[:]) for i in tri.loops]
        centre = sum(corners) / 3
        rgb = colour(centre)
        spread = float(rgb.max() - rgb.min())
        area = abs(np.cross(corners[1] - corners[0], corners[2] - corners[0]))
        samples = np.array([colour(centre * .4 + c * .6) for c in corners] + [rgb])
        flatness = float(samples.std(axis=0).mean())
        if rgb[0] > rgb[1] * 1.25 and rgb[1] > rgb[2] and .18 < rgb[0] < .5 and flatness < .03:
            leather.append((area, centre, corners))
        elif spread < .05 and .25 < rgb[0] < .7 and flatness < .06:
            metal.append((area, centre, corners))
    leather.sort(key=lambda item: -item[0])
    metal.sort(key=lambda item: -item[0])

    def inner(item):
        _, centre, corners = item
        edges = [(corners[i], corners[(i + 1) % 3]) for i in range(3)]
        radius = min(abs(np.cross(b - a, centre - a)) / np.linalg.norm(b - a) for a, b in edges)
        return centre, radius * .2       # a small patch: one shade, no seams of the atlas

    print(f'STRAP swatches: leather {len(leather)}, metal {len(metal)}', flush=True)
    return inner(leather[0]), inner(metal[0] if metal else leather[0]), mesh.materials[0].name, image


def seat(body, head, pack, origin):
    """Where the pack rests on this back: (its Unreal y, its height, degrees tipped forward). The panel may press a
    little into the clothes anywhere. The least air between wins, weighed against the bedroll going into the hair
    and the pack hanging lower."""
    head.data.calc_loop_triangles()
    hair = BVHTree.FromPolygons([head.matrix_world @ v.co for v in head.data.vertices],
                                [tuple(t.vertices) for t in head.data.loop_triangles])
    heights, depths = zip(*PROFILE)
    roll = [v.co for v in pack.data.vertices if v.co.z > 40]
    best = None
    for drop, tilt in ((d, t) for d in range(0, 7) for t in range(0, 19)):
        lean = radians(tilt)
        base = origin.z - drop
        samples = []
        for z in range(4, 39, 2):
            for x in (-7, -3.5, 3.5, 7):
                deep = float(np.interp(z, heights, depths)) - .4
                hit = body.ray(Vector((x, 80, base - deep * sin(lean) + z * cos(lean))), Vector((0, -1, 0)), 120.)
                if hit:
                    samples.append((z, hit.y + deep * cos(lean) + z * sin(lean)))
        rear = max(need for _, need in samples) - SINK_MOST      # the panel's plane, Blender y at height 0
        upper = [rear - need for z, need in samples if z >= 24]
        lower = [rear - need for z, need in samples if z <= 14]
        if not upper or not lower:
            continue
        upper, lower = sum(upper) / len(upper), sum(lower) / len(lower)
        near = 99.
        for co in roll:
            at = Vector((-co.x, rear - co.y * cos(lean) - co.z * sin(lean), base - co.y * sin(lean) + co.z * cos(lean)))
            where, normal, _, distance = hair.find_nearest(at)
            near = min(near, distance if (at - where).dot(normal) >= 0 else -distance)
        score = upper + .5 * lower + .3 * max(0., -near) + .12 * drop
        if best is None or score < best[0]:
            best = (score, -rear, base, tilt, upper, lower, near)
    print(f'STRAP seat: air upper {best[4]:.1f} lower {best[5]:.1f}, bedroll {best[6]:.1f}', flush=True)
    return best[1], best[2], best[3]


def strap_mesh(name, rings_list, buckles, body, ends, leather, metal, material, arm):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new('UVMap')
    deform = bm.verts.layers.deform.verify()
    groups = {}

    def group(bone):
        if bone not in groups:
            groups[bone] = obj.vertex_groups.new(name=bone).index
        return groups[bone]

    def vertex(point, weights):
        v = bm.verts.new(point)
        for bone, weight in sorted(weights.items(), key=lambda kv: -kv[1])[:4]:
            v[deform][group(bone)] = weight
        return v

    def face(verts, coords):
        made = bm.faces.new(verts)
        made.smooth = True
        for loop, at in zip(made.loops, coords):
            loop[uv].uv = at

    def patch(swatch, u, v):
        centre, radius = swatch
        return (centre[0] + radius * .7 * u, centre[1] + radius * .7 * v)

    for rings, line in rings_list:
        lengths = [0.]
        for a, b in zip(line, line[1:]):
            lengths.append(lengths[-1] + (b - a).length)
        weights = [body.weights_at(p) for p in line]
        for _ in range(8):
            weights = [weights[0]] + [
                {k: (weights[i - 1].get(k, 0) + 2 * weights[i].get(k, 0) + weights[i + 1].get(k, 0)) / 4
                 for k in set(weights[i - 1]) | set(weights[i]) | set(weights[i + 1])}
                for i in range(1, len(weights) - 1)] + [weights[-1]]
        rows = []
        for i, ring in enumerate(rings):
            free = min(1., max(0., (min(lengths[i], lengths[-1] - lengths[i]) - 2.) / (TIED - 2.)))
            free = free * free * (3 - 2 * free)
            mixed = {k: w * free for k, w in weights[i].items()}
            mixed[TIE_BONE] = mixed.get(TIE_BONE, 0.) + 1. - free
            rows.append([vertex(p, mixed) for p in ring])
        count = len(SECTION)
        for i in range(len(rows) - 1):
            swing = (1 if (i // 3) % 2 else -1)
            for k in range(count):
                j = (k + 1) % count
                u0, u1 = k / count * 2 - 1, (k + 1) / count * 2 - 1
                v0, v1 = swing * ((i % 3) / 3 * 2 - 1), swing * ((i % 3 + 1) / 3 * 2 - 1)
                face((rows[i][k], rows[i][j], rows[i + 1][j], rows[i + 1][k]),
                     (patch(leather, u0, v0), patch(leather, u1, v0), patch(leather, u1, v1), patch(leather, u0, v1)))
        face(list(reversed(rows[0])), [patch(leather, u, v) for u, v in reversed(SECTION)])
        face(rows[-1], [patch(leather, u, v) for u, v in SECTION])

    for boxes, weights in buckles:
        for centre, along, across, out, (a, b, c) in boxes:
            corner = {(i, j, k): vertex(centre + along * a * i + across * b * j + out * c * k, weights)
                      for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)}
            for axis in range(3):
                for sign in (-1, 1):
                    loop = []
                    for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                        key = [s, t]
                        key.insert(axis, sign)
                        loop.append(corner[tuple(key)])
                    face(loop, [patch(metal, s, t) for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1))])

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material)
    obj.parent = arm
    obj.modifiers.new('Armature', 'ARMATURE').object = arm
    return obj


def build(name, out, place, leather, metal, material_name, image_path):
    bpy.ops.wm.open_mainfile(filepath=str(TRIPO / f'farmers/{name}/{name}.blend'))
    torso = bpy.data.objects[f'SK_{name}_Torso']
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    body = Body(torso)
    bones = arm.data.bones

    # The pack in the game's component space, then into Blender's (y mirrored). It is tipped and set in depth here,
    # so that its back panel lies along the farmer's back.
    origin = Vector(place['location'])
    with bpy.data.libraries.load(str(PACK)) as (there, here):
        here.objects = ['SK_Backpack']
    pack = here.objects[0]
    origin.y, height, tilt = seat(body, bpy.data.objects[f'SK_{name}_Head'], pack, origin)
    moved, lowered, origin.z = origin.y - place['location'][1], origin.z - height, height
    target = out / name
    target.mkdir(parents=True, exist_ok=True)
    (target / 'socket.json').write_text(json.dumps({'location': [round(c, 3) for c in origin], 'yaw': 180,
                                                    'roll': -tilt}))
    print(f'STRAP {name}: pack moved {moved:.1f} cm forward, {lowered:.0f} down, tipped {tilt} degrees', flush=True)
    lean = radians(tilt)
    axes = [Vector((-1, 0, 0)), Vector((0, -cos(lean), sin(lean))), Vector((0, sin(lean), cos(lean)))]
    # After the pack is seated: hair and collar do not decide where the back is.
    spine = bones[PACK_BONE].head_local
    bone, above = COLLAR[name]
    body.add_collar(bpy.data.objects[f'SK_{name}_Head'], (spine.y - 2.5, spine.y + 10),
                    bones[bone].head_local.z + above)

    def carried(local):
        x, y, z = local.x, -local.y, local.z       # the pack's mesh in Unreal
        at = origin + axes[0] * x + axes[1] * y + axes[2] * z
        return Vector((at.x, -at.y, at.z))

    material = bpy.data.materials.new(material_name)
    material.use_nodes = True
    texture = material.node_tree.nodes.new('ShaderNodeTexImage')
    texture.image = bpy.data.images.load(str(image_path))
    material.node_tree.links.new(texture.outputs['Color'],
                                 material.node_tree.nodes['Principled BSDF'].inputs['Base Color'])

    rings_list, buckles = [], []
    for side in (1, -1):
        top = carried(Vector((TOP_END.x * side, TOP_END.y, TOP_END.z)))
        low = carried(Vector((LOW_END.x * side, LOW_END.y, LOW_END.z)))
        if (top.x > 0) != (side > 0):
            top = carried(Vector((-TOP_END.x * side, TOP_END.y, TOP_END.z)))
            low = carried(Vector((-LOW_END.x * side, LOW_END.y, LOW_END.z)))
        line = catmull(route(body, bones, top, low, side, SPREAD[name]), STEP)
        line, normals = settle(body, line, GAP + PAD_THICK / 2)
        # The buckle sits on the chest, the front-most stretch below the shoulder; the pad ends at it.
        chest = bones[f'upperarm_{"l" if side > 0 else "r"}'].head_local.z - 4.5
        front = [i for i in range(2, len(line) - 2) if line[i].y < bones[PACK_BONE].head_local.y - 3]
        at = min(front, key=lambda i: abs(line[i].z - chest))
        drawn = under_arm(line, normals, at, side)
        sizes = []
        for i in range(len(line)):
            pad = min(1., max(0., (at + 1 - i) / 4)) * min(1., max(0., (i - 1) / 5))
            sizes.append((WIDTH + (PADDED[name] - WIDTH) * pad, THICK + (PAD_THICK - THICK) * pad))
        rings_list.append((band(body, line, normals, sizes, drawn), line))
        buckles.append((buckle(line, normals, at, sizes[at][1]), body.weights_at(line[at])))
        def signed(p):
            where, normal, _, distance = body.tree.find_nearest(p)
            return distance if (p - where).dot(normal) >= 0 else -distance
        inner = [(signed(p), i) for i in range(3, drawn)
                 for p, (_, v) in zip(rings_list[-1][0][i], SECTION) if v < 0]
        worst, place_at = min(inner)
        print(f'STRAP {name} side {side}: inner face least {worst:.2f} cm at section {place_at}/{len(line)} '
              f'{tuple(round(c, 1) for c in line[place_at])}, buried points {sum(d < -.2 for d, _ in inner)}', flush=True)
        print(f'STRAP {name} side {side}: {len(line)} sections, top {tuple(round(c, 1) for c in top)}, '
              f'low {tuple(round(c, 1) for c in low)}, nearest {worst:.2f} cm', flush=True)

    model = name
    obj = strap_mesh(f'SK_{model}_Straps', rings_list, buckles, body, None, leather, metal, material, arm)
    # A stand-in pack, for looking at the fit here and nowhere else.
    bpy.context.collection.objects.link(pack)
    pack.parent = None
    pack.modifiers.clear()
    strip(pack)
    for v in pack.data.vertices:
        v.co = carried(v.co)

    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(target / f'{name}.blend'))
    preview(target, arm)
    tripo_recipe.export_fbx(str(target / f'{obj.name}.fbx'), [obj, arm], {'MESH', 'ARMATURE'})


def preview(target, arm):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE'
    scene.render.resolution_x = scene.render.resolution_y = 700
    cam = bpy.data.cameras.new('preview')
    cam.type = 'ORTHO'
    cam.ortho_scale = 62
    cam.clip_end = 2000
    camera = bpy.data.objects.new('preview', cam)
    scene.collection.objects.link(camera)
    scene.camera = camera
    centre = arm.matrix_world @ arm.data.bones[PACK_BONE].head_local
    for view, way in (('front', (0, -1, .1)), ('side', (1, 0, .05)), ('back', (0, 1, .1)), ('quarter', (.8, -.8, .35)),
                      ('rear', (.8, .8, .5))):
        way = Vector(way).normalized()
        camera.location = centre + way * 300
        camera.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = str(target / f'{view}.png')
        bpy.ops.render.render(write_still=True)


# The back panel's own surface down the middle, (height, depth): between and around the loops.
PROFILE = ((0, 9.5), (6, 10.3), (18, 10.2), (24, 9.6), (30, 8.9), (33, 8.4), (36, 8.0), (39, 7.8), (44, 8.6))


def strip(pack):
    """Press the folded loops down into the pack's back panel, which lies against the farmer: nothing is cut open."""
    heights, depths = zip(*PROFILE)
    pressed = 0
    for v in pack.data.vertices:
        c = v.co
        if abs(c.x) >= 15 or not 3.5 < c.z < 41.5:
            continue
        under = float(np.interp(c.z, heights, depths)) - .12 * max(0., abs(c.x) - 7) - .4
        if c.y > under:
            c.y = under + (c.y - under) * .01
            pressed += 1
    pack.data.update()
    print(f'STRAP pack: {pressed} vertices pressed into the back', flush=True)


def export_pack(out):
    bpy.ops.wm.open_mainfile(filepath=str(PACK))
    pack = bpy.data.objects['SK_Backpack']
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    arm.animation_data_clear()
    for bone in arm.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    strip(pack)
    pack.name = pack.data.name = 'SK_Backpack_Strapless'
    target = out / 'pack'
    target.mkdir(parents=True, exist_ok=True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(target / 'Backpack_Strapless.blend'))
    preview_pack(target)
    tripo_recipe.export_fbx(str(target / 'SK_Backpack_Strapless.fbx'), [pack, arm], {'MESH', 'ARMATURE'})


def preview_pack(target):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE'
    scene.render.resolution_x = scene.render.resolution_y = 700
    cam = bpy.data.cameras.new('preview')
    cam.type = 'ORTHO'
    cam.ortho_scale = 62
    cam.clip_end = 2000
    camera = bpy.data.objects.new('preview', cam)
    scene.collection.objects.link(camera)
    scene.camera = camera
    for view, way in (('back', (0, 1, 0)), ('quarter', (.7, 1, .4))):
        way = Vector(way).normalized()
        camera.location = Vector((0, 0, 26)) + way * 200
        camera.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = str(target / f'{view}.png')
        bpy.ops.render.render(write_still=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=TRIPO / 'straps')
    parser.add_argument('names', nargs='*')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    places = json.loads((TRIPO / 'straps/pack_socket.json').read_text())
    export_pack(args.out)

    bpy.ops.wm.open_mainfile(filepath=str(PACK))
    leather, metal, material_name, image = swatches(bpy.data.objects['SK_Backpack'])
    args.out.mkdir(parents=True, exist_ok=True)
    image_path = args.out / 'pack/T_Backpack_BaseColor.png'
    image.filepath_raw = str(image_path)
    image.file_format = 'PNG'
    image.save()
    for name in args.names or FARMERS:
        build(name, args.out, places[name], leather, metal, material_name, image_path)


main()
