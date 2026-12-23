"""Models and paints the main menu signpost (AMenuSign, D90).

  W:\\Dev\\Blender\\blender.exe -b --factory-startup --python-exit-code 1 -P AssetTools\\menu_sign\\make_menu_sign.py

Writes FBX files, the texture atlas and report.json into Saved/AssetBuild/MenuSign. Import them with
ue_import_menu_sign.py.

Everything here is in Unreal's axes and in centimetres: X away from the camera, Y to the right on screen,
Z up. finish() mirrors Y for Blender. The sizes match the constants in MenuSign.cpp.
"""
import json
import math
import os
import random

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, 'Saved', 'AssetBuild', 'MenuSign')
FONT = os.path.join(HERE, 'fonts', 'MPLUSRounded1c-ExtraBold.ttf')

# Shared with MenuSign.cpp.
PLANK_WIDTH, PLANK_HEIGHT, PLANK_THICKNESS = 100.0, 24.0, 7.0
PLANK_INSET = 0.75                      # the wood is a little lower than the hit box, for more rope
HOLE_Y, HOLE_TOP_Z, HOLE_BOTTOM_Z = 38.0, -5.5, -18.5
POST_Y = -66.0
POST_X = 5.0                            # behind the beam, so the beam crosses in front of the post
BEAM_BOTTOM, BEAM_TOP, BEAM_HALF_X = 58.0, 72.0, 6.0
ROPE_X = -5.0
ROPE_LENGTH = 12.0

FRONT = -PLANK_THICKNESS / 2

# ---------------------------------------------------------------- texture atlas

SIZE = 1024
PX_PER_CM = 9.3
# name: (u0, v0, u1, v1), v from the bottom as in Blender
REGIONS = {
    'wood': (0.0, 0.5, 1.0, 1.0),
    'rope': (0.0, 0.25, 1.0, 0.5),
    'end': (0.0, 0.0, 0.25, 0.25),
    'cream': (0.25, 0.0, 0.5, 0.25),
    'edge': (0.5, 0.0, 0.625, 0.25),
    'hole': (0.625, 0.0, 0.75, 0.25),
    'moss': (0.75, 0.0, 1.0, 0.25),
}


def rgb(r, g, b):
    return np.array((r, g, b), dtype=np.float32) / 255.0


def blotches(rng, w, h, cells_x, cells_y):
    """Smooth value noise in -1..1 that wraps horizontally."""
    grid = rng.uniform(-1, 1, (cells_y + 1, cells_x))
    xs = np.arange(w) * cells_x / w
    ys = np.arange(h) * cells_y / h
    x0, y0 = xs.astype(int), ys.astype(int)
    fx, fy = xs - x0, ys - y0
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    x1 = (x0 + 1) % cells_x
    top = grid[np.ix_(y0, x0)] * (1 - fx) + grid[np.ix_(y0, x1)] * fx
    low = grid[np.ix_(y0 + 1, x0)] * (1 - fx) + grid[np.ix_(y0 + 1, x1)] * fx
    return top * (1 - fy[:, None]) + low * fy[:, None]


def stroke(img, cx, cy, length, width, colour, alpha, slope=0.0, wave=0.0, phase=0.0):
    """A tapered brush stroke along x that wraps around the picture."""
    h, w, _ = img.shape
    half = int(length / 2)
    xs = np.arange(-half, half + 1)
    if len(xs) < 3:
        return
    t = xs / (half + 1)
    thick = width * np.sqrt(np.clip(1 - t * t, 0, 1)) / 2
    mid = cy + slope * xs + wave * np.sin(xs / 37.0 + phase)
    reach = int(width / 2 + 2)
    for dy in range(-reach, reach + 1):
        rows = np.round(mid).astype(int) + dy
        cover = np.clip(thick - np.abs(dy) + 0.5, 0, 1) * alpha
        keep = (rows >= 0) & (rows < h) & (cover > 0)
        cols = (cx + xs) % w
        r, c, a = rows[keep], cols[keep], cover[keep][:, None]
        img[r, c] = img[r, c] * (1 - a) + colour * a


def paint_wood(rng, w, h):
    base = rgb(150, 92, 50)
    img = np.ones((h, w, 3), np.float32) * base
    img += blotches(rng, w, h, 7, 9)[..., None] * rgb(26, 16, 8)
    img += blotches(rng, w, h, 23, 40)[..., None] * rgb(12, 8, 4)
    tones = [rgb(108, 62, 32), rgb(128, 76, 40), rgb(176, 114, 62), rgb(192, 132, 74), rgb(120, 72, 44)]
    for _ in range(1100):
        stroke(img, int(rng.integers(w)), int(rng.integers(h)), rng.uniform(50, 300), rng.uniform(2, 9),
               tones[int(rng.integers(len(tones)))], rng.uniform(0.25, 0.65), rng.uniform(-0.03, 0.03),
               rng.uniform(0, 3), rng.uniform(0, 6.3))
    # Cracks: a dark line with a light lip under it.
    for _ in range(95):
        x, y = int(rng.integers(w)), int(rng.integers(h))
        length, slope = rng.uniform(40, 190), rng.uniform(-0.06, 0.06)
        wave, phase = rng.uniform(0, 2.5), rng.uniform(0, 6.3)
        stroke(img, x, y - 3, length * 0.9, 3.0, rgb(206, 148, 88), 0.55, slope, wave, phase)
        stroke(img, x, y, length, rng.uniform(2.5, 4.5), rgb(66, 36, 20), 0.85, slope, wave, phase)
    return img


def paint_rope(rng, w, h):
    img = np.ones((h, w, 3), np.float32) * rgb(196, 154, 94)
    img += blotches(rng, w, h, 30, 8)[..., None] * rgb(16, 12, 7)
    tones = [rgb(146, 108, 62), rgb(222, 184, 122), rgb(166, 126, 76), rgb(230, 196, 138)]
    for _ in range(1500):
        stroke(img, int(rng.integers(w)), int(rng.integers(h)), rng.uniform(20, 90), rng.uniform(1.5, 4),
               tones[int(rng.integers(len(tones)))], rng.uniform(0.35, 0.75), rng.uniform(0.12, 0.3))
    return img


def paint_end(rng, w, h):
    yy, xx = np.mgrid[0:h, 0:w]
    dx, dy = xx - w * 0.52, yy - h * 0.47
    r = np.sqrt(dx * dx + dy * dy) + blotches(rng, w, h, 9, 9) * 7
    img = np.ones((h, w, 3), np.float32) * rgb(170, 118, 68)
    img[np.mod(r, 17) < 4] = rgb(122, 78, 44)
    img += blotches(rng, w, h, 16, 16)[..., None] * rgb(14, 10, 6)
    for _ in range(5):
        a = rng.uniform(0, math.tau)
        for t in range(6, int(w * 0.45)):
            x, y = int(w * 0.52 + math.cos(a) * t), int(h * 0.47 + math.sin(a) * t)
            if 1 < x < w - 2 and 1 < y < h - 2:
                img[y - 1:y + 2, x - 1:x + 2] = rgb(88, 52, 30)
    return img


def paint_flat(rng, w, h, colour, wobble):
    img = np.ones((h, w, 3), np.float32) * colour
    return img + blotches(rng, w, h, 8, 8)[..., None] * wobble


def paint_moss(rng, w, h):
    img = np.ones((h, w, 3), np.float32) * rgb(98, 104, 42)
    tones = [rgb(72, 82, 30), rgb(122, 128, 50), rgb(140, 138, 60)]
    for _ in range(900):
        stroke(img, int(rng.integers(w)), int(rng.integers(h)), rng.uniform(5, 14), rng.uniform(4, 9),
               tones[int(rng.integers(3))], rng.uniform(0.6, 1.0))
    return img


def make_atlas(path):
    rng = np.random.default_rng(90)
    atlas = np.zeros((SIZE, SIZE, 3), np.float32)
    painters = {
        'wood': paint_wood,
        'rope': paint_rope,
        'end': paint_end,
        'cream': lambda r, w, h: paint_flat(r, w, h, rgb(244, 226, 182), rgb(7, 7, 6)),
        'edge': lambda r, w, h: paint_flat(r, w, h, rgb(72, 40, 22), rgb(6, 4, 2)),
        'hole': lambda r, w, h: paint_flat(r, w, h, rgb(34, 19, 10), rgb(3, 2, 1)),
        'moss': paint_moss,
    }
    for name, (u0, v0, u1, v1) in REGIONS.items():
        x0, x1, y0, y1 = int(u0 * SIZE), int(u1 * SIZE), int(v0 * SIZE), int(v1 * SIZE)
        atlas[y0:y1, x0:x1] = painters[name](rng, x1 - x0, y1 - y0)
    image = bpy.data.images.new('T_SignAtlas', SIZE, SIZE, alpha=True)
    rgba = np.ones((SIZE, SIZE, 4), np.float32)
    rgba[..., :3] = np.clip(atlas, 0, 1)
    image.pixels.foreach_set(rgba.ravel())        # rows run bottom up, like v
    image.filepath_raw = path
    image.file_format = 'PNG'
    image.save()


# ---------------------------------------------------------------- geometry

class Mesh:
    """Faces with their own UVs and a shade, a brightness the material multiplies the texture by."""

    def __init__(self):
        self.verts, self.faces = [], []

    def v(self, co):
        self.verts.append(Vector(co))
        return len(self.verts) - 1

    def face(self, idx, uvs, shade=1.0, smooth=False):
        self.faces.append((tuple(idx), [tuple(uv) for uv in uvs], shade, smooth))


def region_uv(name, u, v):
    """u and v in 0..1 of the region, kept off its border."""
    u0, v0, u1, v1 = REGIONS[name]
    pad = 3.0 / SIZE
    return (u0 + pad + (u1 - u0 - 2 * pad) * min(max(u, 0.0), 1.0),
            v0 + pad + (v1 - v0 - 2 * pad) * min(max(v, 0.0), 1.0))


def wood_uv(along, across, offset):
    """Grain runs along; u wraps, v stays inside the wood band."""
    v0 = REGIONS['wood'][1]
    return (along * PX_PER_CM / SIZE + offset[0],
            v0 + 3.0 / SIZE + min(max(across * PX_PER_CM / SIZE + offset[1], 0.0), 0.5 - 6.0 / SIZE))


def add_block(mesh, outline_loops, offset, grain, front_shade=1.0, end_axis=None):
    """A closed shell from rings of 3D points of equal length, joined by quads and capped at both ends.
    grain is (along, across): functions of a point giving centimetres for the wood UVs."""
    along, across = grain
    rows = [[mesh.v(p) for p in ring] for ring in outline_loops]
    centre = sum((Vector(p) for ring in outline_loops for p in ring), Vector()) / (len(rows) * len(rows[0]))
    n = len(rows[0])

    def emit(idx):
        pts = [mesh.verts[i] for i in idx]
        normal = Vector((0, 0, 0))
        for a, b in zip(pts, pts[1:] + pts[:1]):
            normal.x += (a.y - b.y) * (a.z + b.z)
            normal.y += (a.z - b.z) * (a.x + b.x)
            normal.z += (a.x - b.x) * (a.y + b.y)
        middle = sum(pts, Vector()) / len(pts)
        if normal.dot(middle - centre) < 0:
            idx, pts, normal = idx[::-1], pts[::-1], -normal
        normal.normalize()
        # Painted light: upward bevels catch it, downward ones fall into shade.
        slant = max(abs(normal.x), abs(normal.y), abs(normal.z)) < 0.97
        shade = front_shade * (1.0 + (0.34 if normal.z > 0 else 0.22) * normal.z if slant else 1.0)
        if end_axis is not None and abs(normal[end_axis]) > 0.9:
            others = [i for i in range(3) if i != end_axis]
            lo = [min(p[i] for p in pts) for i in others]
            span = [max(max(p[i] for p in pts) - lo[k], 1e-3) for k, i in enumerate(others)]
            uvs = [region_uv('end', (p[others[0]] - lo[0]) / span[0], (p[others[1]] - lo[1]) / span[1])
                   for p in pts]
        else:
            uvs = [wood_uv(along(p), across(p, normal), offset) for p in pts]
        mesh.face(idx, uvs, shade)

    for a, b in zip(rows, rows[1:]):
        for i in range(n):
            j = (i + 1) % n
            emit([a[i], a[j], b[j], b[i]])
    emit(rows[0])
    emit(rows[-1])


def plank_outline(rng, width, height, chamfer, jitter):
    """Octagon in (y, z) with extra points on the long edges, around (0, 0)."""
    w, h = width / 2, height / 2

    def j():
        return rng.uniform(-jitter, jitter)

    top = [(-w + chamfer, h + j() * 0.5), (-w * 0.45, h + j()), (0.0, h + j()), (w * 0.45, h + j()),
           (w - chamfer, h + j() * 0.5)]
    right = [(w + j() * 0.5, h - chamfer), (w + j(), 0.0), (w + j() * 0.5, -h + chamfer)]
    bottom = [(-y, -h + j()) for y, _ in top]
    left = [(-y, -z) for y, z in right]
    return top + right + bottom + left


def plank_rings(outline, half_x, bevel, centre_z):
    """Front face, front bevel, back bevel, back face."""
    def shrunk(x, by):
        rows = []
        for y, z in outline:
            ry = y - math.copysign(min(by, abs(y)), y)
            rz = z - math.copysign(min(by, abs(z)), z)
            rows.append(Vector((x, ry, rz + centre_z)))
        return rows

    return [shrunk(-half_x, bevel), shrunk(-half_x + bevel, 0.0), shrunk(half_x - bevel, 0.0), shrunk(half_x, bevel)]


def tube(mesh, path, radius, sides, shade=1.0, closed=False, twist=0.0, v_offset=0.0, caps=True):
    """A rope or stick along a path of points."""
    count = len(path)
    rows, lengths = [], [0.0]
    for i in range(1, count):
        lengths.append(lengths[-1] + (path[i] - path[i - 1]).length)
    side = None
    for i, p in enumerate(path):
        if closed:
            tangent = path[(i + 1) % count] - path[i - 1]
        else:
            tangent = path[min(i + 1, count - 1)] - path[max(i - 1, 0)]
        tangent.normalize()
        if side is None:
            side = tangent.orthogonal().normalized()
        side = (side - tangent * side.dot(tangent)).normalized()
        up = tangent.cross(side)
        r = radius(i / (count - 1)) if callable(radius) else radius
        rows.append([mesh.v(p + (side * math.cos(a) + up * math.sin(a)) * r)
                     for a in (math.tau * k / sides + twist * i for k in range(sides))])
    last = count if closed else count - 1
    for i in range(last):
        a, b = rows[i], rows[(i + 1) % count]
        u0 = lengths[i] / 14.0 + v_offset
        u1 = u0 + (path[(i + 1) % count] - path[i]).length / 14.0
        for k in range(sides):
            m = (k + 1) % sides
            va, vb = k / sides, (k + 1) / sides
            mesh.face([a[k], a[m], b[m], b[k]],
                      [rope_uv(u0, va), rope_uv(u0, vb), rope_uv(u1, vb), rope_uv(u1, va)], shade, True)
    if caps and not closed:
        for row, flip in ((rows[0], True), (rows[-1], False)):
            idx = row[::-1] if flip else row
            mesh.face(idx, [rope_uv(0.5 + 0.02 * math.cos(math.tau * k / sides), 0.5 + 0.3 * math.sin(math.tau * k / sides))
                            for k in range(sides)], shade * 0.8)


def rope_uv(u, v):
    u0, v0, u1, v1 = REGIONS['rope']
    return (u, v0 + 3.0 / SIZE + (v1 - v0 - 6.0 / SIZE) * v)


def twisted(mesh, path, radius, turns_length, shade=1.0, closed=False, sides=6):
    """Three strands laid around a path, as one rope of the given outer radius."""
    count = len(path)
    side = None
    frames, length = [], 0.0
    for i, p in enumerate(path):
        if closed:
            tangent = path[(i + 1) % count] - path[i - 1]
        else:
            tangent = path[min(i + 1, count - 1)] - path[max(i - 1, 0)]
        tangent.normalize()
        if side is None:
            side = tangent.orthogonal().normalized()
        side = (side - tangent * side.dot(tangent)).normalized()
        if i:
            length += (p - path[i - 1]).length
        frames.append((p, side.copy(), tangent.cross(side), length))
    for strand in range(3):
        points = []
        for p, s, up, run in frames:
            a = math.tau * (strand / 3 + run / turns_length)
            points.append(p + (s * math.cos(a) + up * math.sin(a)) * radius * 0.47)
        tube(mesh, points, radius * 0.56, sides, shade * (1.0 if strand else 1.08), closed=closed,
             v_offset=strand * 0.33)


def blob(mesh, centre, size, region, rng, shade=1.0, lumps=0.25):
    """A lumpy low-poly ball, for moss and pebbles."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.0)
    ids = {}
    for v in bm.verts:
        k = 1.0 + rng.uniform(-lumps, lumps)
        ids[v.index] = mesh.v(Vector(centre) + Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2])) * k)
    u, w = rng.uniform(0.1, 0.7), rng.uniform(0.1, 0.7)
    for f in bm.faces:
        mesh.face([ids[v.index] for v in f.verts],
                  [region_uv(region, u + v.co.x * 0.15, w + v.co.y * 0.15) for v in f.verts],
                  shade * (1.0 + 0.25 * f.normal.z))
    bm.free()


def disc(mesh, centre, radius, depth, sides, side_region, face_region, rng, shade=1.0, face_shade=1.0):
    """A short peg along X standing out towards the camera from centre."""
    x0 = centre[0]
    rings = []
    for x, r in ((x0, radius), (x0 - depth * 0.7, radius), (x0 - depth, radius * 0.72)):
        rings.append([mesh.v((x, centre[1] + r * math.cos(math.tau * i / sides),
                              centre[2] + r * math.sin(math.tau * i / sides))) for i in range(sides)])
    u = rng.uniform(0.1, 0.5)
    for k, (a, b) in enumerate(zip(rings, rings[1:])):
        for i in range(sides):
            j = (i + 1) % sides
            lit = shade * (1.0 + 0.35 * math.sin(math.tau * (i + 0.5) / sides))
            idx = [a[i], b[i], b[j], a[j]]
            mesh.face(idx, [region_uv(side_region, u, 0.5), region_uv(side_region, u + 0.08, 0.5),
                            region_uv(side_region, u + 0.08, 0.56), region_uv(side_region, u, 0.56)], lit)
    mesh.face(rings[-1][::-1],
              [region_uv(face_region, 0.5 + 0.3 * math.cos(math.tau * i / sides),
                         0.5 + 0.3 * math.sin(math.tau * i / sides)) for i in reversed(range(sides))], face_shade)


def finish(name, mesh):
    """Mirrors into Blender's axes, makes the object and exports it."""
    data = bpy.data.meshes.new(name)
    data.from_pydata([(v.x, -v.y, v.z) for v in mesh.verts], [], [f[0][::-1] for f in mesh.faces])
    uvs = data.uv_layers.new(name='UVMap')
    colours = data.color_attributes.new('Col', 'FLOAT_COLOR', 'CORNER')
    loop = 0
    for poly, (idx, face_uvs, shade, smooth) in zip(data.polygons, mesh.faces):
        poly.use_smooth = smooth
        for uv in face_uvs[::-1]:
            uvs.data[loop].uv = uv
            c = min(max(shade / 2.0, 0.0), 1.0)
            colours.data[loop].color = (c, c, c, 1.0)
            loop += 1
    data.update()
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    material = bpy.data.materials.get('Sign') or bpy.data.materials.new('Sign')
    data.materials.append(material)
    export(name, obj)


REPORT = {}


def export(name, obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + '.fbx'), use_selection=True, object_types={'MESH'},
                             apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z',
                             axis_up='Y', mesh_smooth_type='FACE', colors_type='LINEAR')
    obj.data.calc_loop_triangles()
    xs = [v.co for v in obj.data.vertices]
    REPORT[name] = dict(triangles=len(obj.data.loop_triangles),
                        size_cm=[round(max(p[i] for p in xs) - min(p[i] for p in xs), 1) for i in range(3)])
    print('[sign]', name, REPORT[name], flush=True)


# ---------------------------------------------------------------- parts

def make_plank(index):
    rng = random.Random(400 + index)
    mesh = Mesh()
    height = PLANK_HEIGHT - 2 * PLANK_INSET
    centre_z = -PLANK_HEIGHT / 2
    outline = plank_outline(rng, PLANK_WIDTH + rng.uniform(0.5, 2.5), height, 5.5 + rng.uniform(-0.8, 0.8), 0.55)
    rings = plank_rings(outline, PLANK_THICKNESS / 2, 1.5, centre_z)
    offset = (rng.random(), 0.02 + 0.06 * index)
    add_block(mesh, rings, offset,
              (lambda p: p.y + 60.0,
               lambda p, n: (p.z - centre_z + height / 2) if abs(n.z) < 0.6 else (p.x + 5.0)),
              end_axis=1)
    # Holes the ropes go into, with a worn rim.
    for side in (-1, 1):
        for z in (HOLE_TOP_Z, HOLE_BOTTOM_Z):
            disc(mesh, (FRONT + 0.05, side * HOLE_Y, z), 3.3, 0.18, 14, 'edge', 'edge', rng, 1.0, 1.0)
            disc(mesh, (FRONT - 0.1, side * HOLE_Y, z), 2.5, 0.14, 14, 'hole', 'hole', rng)
        for z in (-4.6, -PLANK_HEIGHT + 4.6):
            disc(mesh, (FRONT, side * 45.5, z + rng.uniform(-0.3, 0.3)), 2.0, 1.2, 8, 'wood', 'end', rng, 1.05, 1.1)
    finish(f'SM_SignPlank{index}', mesh)


def make_post():
    rng = random.Random(7)
    mesh = Mesh()
    sides = 8
    rings = []
    levels = [-175, -140, -112, -86, -60, -34, -8, 18, 44, 66, 80, 84]
    for k, z in enumerate(levels):
        r = 9.6 - 1.2 * k / len(levels) + rng.uniform(-0.5, 0.5)
        if z <= -112:
            r += 1.2
        if k == len(levels) - 1:
            r *= 0.62
        ring = []
        for i in range(sides):
            a = math.tau * (i + 0.5) / sides
            rr = r * (1.0 + rng.uniform(-0.07, 0.07))
            ring.append(Vector((POST_X + rr * math.cos(a), POST_Y + rr * math.sin(a), z + rng.uniform(-0.7, 0.7))))
        rings.append(ring)
    add_block(mesh, rings, (0.13, 0.04),
              (lambda p: p.z + 200.0,
               lambda p, n: (math.atan2(p.y - POST_Y, p.x - POST_X) + math.pi) * 8.4), end_axis=2)

    # The brace under the beam. It stays above the top plank however the plank swings.
    # Set back from the post's front face, so the post hides the foot of the brace.
    low, high = Vector((3.0, POST_Y + 3.0, 35.0)), Vector((3.0, POST_Y + 21.0, BEAM_BOTTOM + 1.5))
    axis = (high - low).normalized()
    across = Vector((0.0, -axis.z, axis.y))
    brace = []
    for p, grow in ((low, 0.0), (low.lerp(high, 0.5), -0.3), (high, 0.0)):
        half = 3.3 + grow
        brace.append([p + Vector((x, 0, 0)) + across * s * half for x, s in
                      ((-3.6, -0.7), (-3.6, 0.7), (-2.6, 1), (3.0, 1), (3.6, 0.0), (3.0, -1), (-2.6, -1))])
    add_block(mesh, brace, (0.55, 0.2), (lambda p: p.y * axis.y + p.z * axis.z + 100.0,
                                         lambda p, n: p.y * across.y + p.z * across.z + 30.0), 0.92)

    # Moss in a few dense patches, flat against the wood.
    for angle, height, count in ((0.82, 30.0, 16), (1.22, -46.0, 20), (0.9, 74.0, 9)):
        for _ in range(count):
            a = math.pi * angle + rng.gauss(0.0, 0.16)
            z = height + rng.gauss(0.0, 2.6)
            blob(mesh, (POST_X + math.cos(a) * 8.5, POST_Y + math.sin(a) * 8.5, z),
                 (0.8, rng.uniform(1.0, 2.0), rng.uniform(0.8, 1.8)), 'moss', rng, 0.82, 0.3)
    finish('SM_SignPost', mesh)


def make_beam():
    rng = random.Random(11)
    mesh = Mesh()
    mid = (BEAM_BOTTOM + BEAM_TOP) / 2
    half_z = (BEAM_TOP - BEAM_BOTTOM) / 2
    rings = []
    ys = [-77.5, -76.0, -52.0, -30.0, -8.0, 14.0, 34.0, 54.0, 55.6]
    for k, y in enumerate(ys):
        shrink = 1.3 if k in (0, len(ys) - 1) else 0.0
        hx, hz = BEAM_HALF_X - shrink, half_z - shrink
        ring = []
        for x, z in ((-1, -0.62), (-1, 0.62), (-0.62, 1), (0.62, 1), (1, 0.62), (1, -0.62), (0.62, -1), (-0.62, -1)):
            wobble = 0.0 if abs(abs(y) - 34.0) < 12 else rng.uniform(-0.45, 0.45)
            ring.append(Vector((x * hx + wobble, y, mid + z * hz + wobble)))
        rings.append(ring)
    add_block(mesh, rings, (0.3, 0.3), (lambda p: p.y + 100.0,
                                        lambda p, n: (p.z - mid + 9.0) if abs(n.z) < 0.6 else (p.x + 9.0)),
              end_axis=1)
    # The wooden pin through the post.
    disc(mesh, (-BEAM_HALF_X + 0.2, POST_Y, mid), 4.8, 2.6, 6, 'wood', 'end', rng, 1.15, 1.15)
    for centre, count in ((-60.0, 22), (-18.0, 18), (48.0, 10)):
        for _ in range(count):
            y = centre + rng.gauss(0.0, 2.8)
            front = rng.random() < 0.35
            blob(mesh, (-BEAM_HALF_X * 0.8 if front else rng.uniform(-4, 1), y,
                        BEAM_TOP - (abs(rng.gauss(0.0, 1.6)) + 0.4 if front else 0.3)),
                 (1.4, rng.uniform(1.4, 2.6), rng.uniform(0.6, 1.1)), 'moss', rng, 0.85, 0.3)
    finish('SM_SignBeam', mesh)


def make_loop():
    """Two turns of rope around the beam, origin under the beam where the hanging ropes start."""
    mesh = Mesh()
    mid = (BEAM_TOP - BEAM_BOTTOM) / 2
    for side in (-1, 1):
        path = []
        for i in range(30):
            a = math.tau * i / 30
            c, s = math.cos(a), math.sin(a)
            # A rounded square hugging the beam.
            x = (BEAM_HALF_X + 1.2) * math.copysign(abs(c) ** 0.55, c)
            z = mid + (mid + 1.2) * math.copysign(abs(s) ** 0.55, s)
            path.append(Vector((x, side * 2.1 + side * 0.5 * s, z)))
        twisted(mesh, path, 2.3, 9.0, closed=True)
    finish('SM_SignLoop', mesh)


def make_rope():
    """A straight length along Z from the origin, bent into place by a spline mesh."""
    mesh = Mesh()
    twisted(mesh, [Vector((0, 0, ROPE_LENGTH * i / 18)) for i in range(19)], 2.45, ROPE_LENGTH, sides=6)
    finish('SM_SignRope', mesh)


def make_knot():
    """Origin in the middle of the knot; the tail goes down and back into the plank's hole."""
    mesh = Mesh()
    for k, (z, tilt, radius) in enumerate(((1.7, 0.30, 2.3), (-0.2, -0.26, 2.7), (-1.9, 0.20, 2.2))):
        path = []
        for i in range(18):
            a = math.tau * i / 18
            path.append(Vector((math.cos(a) * radius * 0.82, math.sin(a) * radius,
                                z + math.sin(a + k * 2.1) * radius * tilt)))
        twisted(mesh, path, 1.75, 7.0, closed=True, sides=5)
    tail = [Vector((0.0, 0, -1.0)), Vector((-0.1, 0, -2.8)), Vector((0.3, 0, -4.6)), Vector((1.2, 0, -5.8)),
            Vector((2.4, 0, -6.2))]
    twisted(mesh, tail, 2.0, 9.0, sides=6)
    finish('SM_SignKnot', mesh)


# ---------------------------------------------------------------- lettering

CAP_HEIGHT = 9.6
LABELS = {'Continue': 'Continue', 'NewGame': 'New Game', 'Settings': 'Settings', 'Quit': 'Quit'}


def text_mesh(font, text, size, offset, extrude, bevel):
    curve = bpy.data.curves.new('Text', 'FONT')
    curve.body = text
    curve.font = font
    curve.size = size
    curve.align_x = 'CENTER'
    curve.offset = offset
    curve.extrude = extrude
    curve.bevel_depth = bevel
    curve.bevel_resolution = 0
    curve.resolution_u = 4
    obj = bpy.data.objects.new('Text', curve)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(obj)
    return mesh


def add_text(mesh, data, back_x, region, shade_front, shade_side):
    """Text space (x right, y up, z out of the page) into the sign's: y right, z up, towards -x."""
    lift = -PLANK_HEIGHT / 2 - CAP_HEIGHT / 2
    low = min(v.co.z for v in data.vertices)
    ids = [mesh.v((back_x - (v.co.z - low), v.co.x, v.co.y + lift)) for v in data.vertices]
    for poly in data.polygons:
        front = poly.normal.z > 0.5
        if poly.normal.z < -0.5:
            continue        # the back is inside the wood
        idx = [ids[i] for i in poly.vertices][::-1]
        uvs = [region_uv(region, 0.5 + data.vertices[i].co.x / 100.0, 0.5 + data.vertices[i].co.y / 40.0)
               for i in poly.vertices][::-1]
        mesh.face(idx, uvs, shade_front if front else shade_side)


def make_labels():
    font = bpy.data.fonts.load(FONT)
    probe = text_mesh(font, 'H', 10.0, 0.0, 0.0, 0.0)
    size = 10.0 * CAP_HEIGHT / (max(v.co.y for v in probe.vertices) - min(v.co.y for v in probe.vertices))
    for name, text in LABELS.items():
        mesh = Mesh()
        # The dark edge that lifts the cream off the wood, then the letters on top of it.
        add_text(mesh, text_mesh(font, text, size, 0.42, 0.2, 0.0), FRONT + 0.1, 'edge', 1.0, 0.8)
        add_text(mesh, text_mesh(font, text, size, -0.06, 0.4, 0.14), FRONT - 0.1, 'cream', 1.0, 0.84)
        finish(f'SM_SignLabel{name}', mesh)


def main():
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.scale_length = 0.01
    make_atlas(os.path.join(OUT, 'T_SignAtlas.png'))
    for index in range(4):
        make_plank(index)
    make_post()
    make_beam()
    make_loop()
    make_rope()
    make_knot()
    make_labels()
    with open(os.path.join(OUT, 'report.json'), 'w') as file:
        json.dump(REPORT, file, indent=2)


main()
