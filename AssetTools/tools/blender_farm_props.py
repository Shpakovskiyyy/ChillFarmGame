"""Models the farm's workshops and other small things that have no generated model: chamfered boards, drums and stones
with one small painted texture for all of them.

  blender -b --factory-startup --python-exit-code 1 -P tools/blender_farm_props.py -- <out_dir> [Name ...] [--render]

Works in metres, Z up, front at -Y, the foot at the origin, no wider than a tile of 1 m. Writes SM_<Name>.fbx, SM_<Name>_LOD1.fbx,
SM_<Name>.json and T_FarmProps.png; --render adds a sheet of all of them.
"""
import json, math, os, sys, zlib
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

TEXTURE = 1024
GRID = 4  # the texture holds 4 x 4 painted cells
CELL = TEXTURE // GRID
WOOD, DARK, LIGHT, STAVE, STONE, SLATE, METAL, BRASS, CREAM, BLUE, RED, STRAW, CLAY, WATER, EDGES, PLAIN = range(16)
# dark, middle and light tone, and the worn edge
TONES = {WOOD: ('8A5830', '9C6739', 'AB7645', 'C39259'), DARK: ('5F3E25', '6C482C', '7A5434', '93694A'),
         LIGHT: ('B0834E', 'BF935C', 'CDA36C', 'DDBB86'), STAVE: ('8A5830', '9C6739', 'AB7645', 'C39259'),
         STONE: ('7C7F87', '8B8E95', '9A9DA2', 'B4B5B6'), SLATE: ('55585F', '62656C', '6F7278', '8A8C90'),
         METAL: ('565A60', '666A70', '777B80', '9A9D9F'), BRASS: ('A07A35', 'B38C44', 'C49E55', 'DDBD79'),
         CREAM: ('CDBF9F', 'DCD0B2', 'E8DEC4', 'F1EAD6'), BLUE: ('476478', '55748A', '65859A', '86A2B2'),
         RED: ('8E4032', 'A04D3C', 'B05B48', 'C67D68'), STRAW: ('B8954F', 'C8A660', 'D7B874', 'E6CD93'),
         CLAY: ('96583C', 'A8674A', 'B87759', 'CC9478'), WATER: ('4B7C93', '5A8DA3', '6E9FB2', '93BAC6')}
PLAINS = ['1B1715', '2C2622', 'F6D98A', 'E08A34', 'F2B648', 'C9483A', '6E8B45', '89A457', 'EFE3C0', 'D9A441', 'A8B7B0', '3A4A52', '7A4A2C', 'FFFFFF', '4A3A30', 'B9B2A6']
SMOOTH_ANGLE = 40
LEVEL = 0


def srgb(text):
    return np.array([int(text[i:i + 2], 16) for i in (0, 2, 4)], dtype=float) / 255


def noise(across, along, seed):
    """Smooth noise in -1..1 over a cell, with its own number of waves each way."""
    grid = np.random.default_rng(seed).uniform(-1, 1, (along + 1, across + 1))
    def axis(cells):
        t = np.linspace(0, cells, CELL, endpoint=False)
        i = t.astype(int)
        f = t - i
        return i, f * f * (3 - 2 * f)
    (i, f), (j, g) = axis(along), axis(across)
    a = grid[i][:, j] * (1 - g) + grid[i][:, j + 1] * g
    b = grid[i + 1][:, j] * (1 - g) + grid[i + 1][:, j + 1] * g
    return a * (1 - f[:, None]) + b * f[:, None]


def paint(cell):
    image = np.zeros((CELL, CELL, 3))
    if cell in (EDGES, PLAIN):
        step = CELL // 4
        colours = PLAINS if cell == PLAIN else [TONES[m][3] if m in TONES else 'FFFFFF' for m in range(16)]
        for index, colour in enumerate(colours):
            row, column = divmod(index, 4)
            image[row * step:(row + 1) * step, column * step:(column + 1) * step] = srgb(colour)
        return image
    dark, middle, light, edge = (srgb(tone) for tone in TONES[cell])
    grain = cell in (WOOD, DARK, LIGHT, STAVE, STRAW)
    field = noise(7, 2, cell * 9 + 1) if grain else noise(3, 3, cell * 9 + 1)
    image[:] = middle
    image[field < -0.22] = dark
    image[field > 0.28] = light
    if grain:
        # a few thin lines along the grain
        image[np.abs(noise(9, 2, cell * 9 + 2)) < 0.035] = dark * 0.90
    if cell == STAVE:
        u = np.abs((np.arange(CELL) + 0.5) / CELL * 2 - 1) + 0.03 * noise(2, 5, 77)
        image[u > 0.86] = dark * 0.72
    if cell == STRAW:
        image[np.abs(noise(9, 2, 5)) < 0.03] = dark * 0.92
    return image


def cell_uv(cell, u, v):
    inset = 3 / CELL
    u, v = min(max(u, inset), 1 - inset), min(max(v, inset), 1 - inset)
    return ((cell % GRID + u) / GRID, (cell // GRID + v) / GRID)


def spot_uv(cell, index):
    row, column = divmod(index, 4)
    return cell_uv(cell, (column + 0.5) / 4, (row + 0.5) / 4)


class Builder:
    def __init__(self, name):
        self.vertices, self.faces, self.uvs = [], [], []
        self.rng = np.random.default_rng(zlib.crc32(name.encode()))

    def add(self, vertices, faces, uvs):
        base = len(self.vertices)
        self.vertices += [tuple(v) for v in vertices]
        self.faces += [tuple(base + i for i in face) for face in faces]
        self.uvs += [list(uv) for uv in uvs]

    def box(self, centre, size, cell, turn=(0, 0, 0), chamfer=0.012, wobble=0.004, plain=None):
        """A board or a block with worn edges. turn is in degrees; its grain runs along the longest side."""
        half = Vector(size) / 2
        chamfer = min(chamfer, min(half) * 0.45)
        rotation = Euler([math.radians(a) for a in turn]).to_matrix()
        centre = Vector(centre)
        signs = [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
        moved = {s: Vector(self.rng.uniform(-wobble, wobble, 3)) for s in signs}

        def point(s, axis):
            """The corner's copy that lies on the face across the given axis."""
            return Vector(s[i] * (half[i] - (0 if i == axis else chamfer)) for i in range(3)) + moved[s]
        vertices, index = [], {}

        def vertex(s, axis):
            key = (s, None if LEVEL else axis)
            if key not in index:
                index[key] = len(vertices)
                local = Vector(s[i] * half[i] for i in range(3)) + moved[s] if LEVEL else point(s, axis)
                vertices.append((centre + rotation @ local, local))
            return index[key]
        faces, uvs = [], []
        long_axis = max(range(3), key=lambda i: size[i])

        def face(corners, axis):
            ids = [vertex(s, a) for s, a in corners]
            normal = (vertices[ids[1]][1] - vertices[ids[0]][1]).cross(vertices[ids[2]][1] - vertices[ids[0]][1])
            middle = sum((vertices[i][1] for i in ids), Vector())
            if normal.dot(middle) < 0: ids.reverse()
            faces.append(tuple(ids))
            if plain is not None: uvs.append([spot_uv(PLAIN, plain)] * len(ids))
            elif axis is None: uvs.append([spot_uv(EDGES, cell)] * len(ids))
            else:
                v_axis = long_axis if axis != long_axis else max((i for i in range(3) if i != axis), key=lambda i: size[i])
                u_axis = 3 - axis - v_axis
                spread = 0.55
                u0, v0 = self.rng.uniform(0, max(0.0, 1 - size[u_axis] / spread)), self.rng.uniform(0, max(0.0, 1 - size[v_axis] / 1.2))
                uvs.append([cell_uv(cell, u0 + (vertices[i][1][u_axis] + half[u_axis]) / max(spread, size[u_axis]),
                                    v0 + (vertices[i][1][v_axis] + half[v_axis]) / max(1.2, size[v_axis])) for i in ids])
        for axis in range(3):
            a, b = [i for i in range(3) if i != axis]
            for side in (-1, 1):
                def corner(p, q):
                    s = [0, 0, 0]
                    s[axis], s[a], s[b] = side, p, q
                    return tuple(s)
                face([(corner(p, q), axis) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))], axis)
        if not LEVEL:
            for axis in range(3):
                a, b = [i for i in range(3) if i != axis]
                for p in (-1, 1):
                    for q in (-1, 1):
                        def end(t):
                            s = [0, 0, 0]
                            s[axis], s[a], s[b] = t, p, q
                            return tuple(s)
                        face([(end(-1), a), (end(1), a), (end(1), b), (end(-1), b)], None)
            for s in signs: face([(s, 0), (s, 1), (s, 2)], None)
        self.add([v for v, _ in vertices], faces, uvs)

    def beam(self, start, end, width, depth, cell, **more):
        """A board from one point to another."""
        start, end = Vector(start), Vector(end)
        way = end - start
        turn = way.to_track_quat('Z', 'Y').to_euler()
        self.box((start + end) / 2, (width, depth, way.length), cell, [math.degrees(a) for a in turn], **more)

    def drum(self, centre, profile, sides, cell, axis='Z', plain=None, cap=None, wobble=0.0, start=0.0):
        """A round body: profile is (radius, height) from the bottom up. Staves get a side each; caps are flat."""
        if LEVEL and sides > 6: sides = max(6, sides * 2 // 3)
        frame = {'Z': Matrix.Identity(3), 'X': Euler((0, math.pi / 2, 0)).to_matrix(), 'Y': Euler((-math.pi / 2, 0, 0)).to_matrix()}[axis]
        centre = Vector(centre)
        rings = []
        for radius, height in profile:
            rings.append([centre + frame @ Vector(((radius + self.rng.uniform(-wobble, wobble)) * math.cos(start + 2 * math.pi * s / sides),
                                                   (radius + self.rng.uniform(-wobble, wobble)) * math.sin(start + 2 * math.pi * s / sides), height)) for s in range(sides)])
        faces, uvs = [], []
        low, high = profile[0][1], profile[-1][1]
        around = 1 if cell == STAVE else max(1, round(2 * math.pi * max(r for r, _ in profile) / 0.55))
        for i in range(len(rings) - 1):
            for s in range(sides):
                faces.append((i * sides + s, i * sides + (s + 1) % sides, (i + 1) * sides + (s + 1) % sides, (i + 1) * sides + s))
                v = [(profile[k][1] - low) / max(high - low, 0.3) for k in (i, i + 1)]
                if plain is not None: uvs.append([spot_uv(PLAIN, plain)] * 4)
                elif cell == STAVE: uvs.append([cell_uv(cell, 0.02, v[0]), cell_uv(cell, 0.98, v[0]), cell_uv(cell, 0.98, v[1]), cell_uv(cell, 0.02, v[1])])
                else:
                    u = (s * around / sides) % 1
                    w = u + around / sides
                    uvs.append([cell_uv(cell, u, v[0]), cell_uv(cell, w, v[0]), cell_uv(cell, w, v[1]), cell_uv(cell, u, v[1])])
        top = cap if cap is not None else (LIGHT if cell == STAVE else cell)
        for ring, flip in ((0, True), (len(rings) - 1, False)):
            if profile[ring][0] < 0.004: continue
            ids = [ring * sides + s for s in range(sides)]
            faces.append(tuple(reversed(ids)) if flip else tuple(ids))
            angles = [2 * math.pi * s / sides for s in range(sides)]
            if flip: angles.reverse()
            reach = min(0.48, profile[ring][0])
            uvs.append([spot_uv(PLAIN, plain) if plain is not None else cell_uv(top, 0.5 + reach * math.cos(a), 0.5 + reach * math.sin(a)) for a in angles])
        self.add([v for ring in rings for v in ring], faces, uvs)

    def stone(self, centre, size, cell=STONE, turn=0.0):
        self.box(centre, size, cell, (self.rng.uniform(-6, 6), self.rng.uniform(-6, 6), turn), chamfer=min(size) * 0.28, wobble=min(size) * 0.13)

    def hoop(self, centre, radius, height, thickness=0.035, sides=12, axis='Z'):
        h = thickness / 2
        self.drum(centre, [(radius, height - h), (radius, height + h)], sides, METAL, axis=axis)


# --- the props

def legs(b, half_x, half_y, height, wide=0.07, cell=DARK):
    for x in (-half_x, half_x):
        for y in (-half_y, half_y): b.box((x, y, height / 2), (wide, wide, height), cell)


def boards(b, count, centre, size, cell, axis=0, gap=0.006, turn=(0, 0, 0)):
    """Boards side by side along an axis, filling the size."""
    rotation = Euler([math.radians(a) for a in turn]).to_matrix()
    step = size[axis] / count
    for i in range(count):
        offset = Vector((0, 0, 0))
        offset[axis] = (i + 0.5) * step - size[axis] / 2
        one = list(size)
        one[axis] = step - gap
        b.box(Vector(centre) + rotation @ offset, one, cell, turn, chamfer=0.008)


def workbench(b):
    legs(b, 0.38, 0.22, 0.62, 0.085)
    boards(b, 4, (0, 0, 0.655), (0.95, 0.62, 0.07), WOOD, axis=1)
    b.box((0, 0, 0.18), (0.80, 0.46, 0.04), WOOD)
    b.box((0, -0.24, 0.55), (0.72, 0.04, 0.10), DARK)
    # a saw, a hammer, a vice and a block being worked
    b.box((-0.20, -0.06, 0.70), (0.34, 0.10, 0.012), METAL, (0, 0, 14), chamfer=0.002)
    b.box((-0.40, -0.11, 0.705), (0.10, 0.13, 0.03), DARK, (0, 0, 14))
    b.beam((0.10, -0.20, 0.705), (0.30, -0.12, 0.705), 0.03, 0.03, LIGHT)
    b.box((0.32, -0.112, 0.715), (0.055, 0.14, 0.055), METAL, (0, 0, 22))
    b.box((0.12, 0.14, 0.75), (0.34, 0.13, 0.12), LIGHT, (0, 0, -7))
    b.box((0.41, 0.10, 0.75), (0.07, 0.20, 0.14), METAL)
    b.stone((-0.22, 0.02, 0.27), (0.22, 0.20, 0.14))
    b.box((0.18, 0.02, 0.26), (0.30, 0.26, 0.12), STRAW)


def strongbox(b):
    legs(b, 0.32, 0.20, 0.30, 0.08)
    b.box((0, 0, 0.30), (0.78, 0.54, 0.05), WOOD)
    boards(b, 4, (0, 0, 0.51), (0.68, 0.46, 0.36), WOOD, axis=2, gap=0.004)
    # the lid is half a drum
    b.drum((-0.35, 0, 0.68), [(0.235, 0), (0.235, 0.70)], 12, STAVE, axis='X', cap=WOOD)
    for x in (-0.27, 0.27):
        b.box((x, -0.235, 0.51), (0.06, 0.02, 0.36), METAL, chamfer=0.004)
        b.hoop((x, 0, 0.68), 0.245, 0, 0.06, 12, axis='X')
    b.box((0, -0.245, 0.66), (0.13, 0.03, 0.15), BRASS)
    b.box((0, -0.263, 0.645), (0.02, 0.006, 0.05), WOOD, plain=0)


def market_stall(b):
    for x in (-0.44, 0.44):
        b.box((x, -0.24, 0.90), (0.06, 0.06, 1.80), DARK)
        b.box((x, 0.24, 1.02), (0.06, 0.06, 2.04), DARK)
    boards(b, 5, (0, -0.24, 0.40), (0.84, 0.035, 0.66), WOOD, axis=0)
    boards(b, 3, (0, 0, 0.78), (0.96, 0.58, 0.05), LIGHT, axis=1)
    b.box((0, 0.24, 1.72), (0.88, 0.04, 0.05), DARK)
    # striped cloth sloping to the front, with its edge hanging down
    for i in range(6):
        x = (i - 2.5) * 0.172
        cloth = BLUE if i % 2 == 0 else CREAM
        b.box((x, -0.03, 1.94), (0.172, 0.78, 0.025), cloth, (21, 0, 0), chamfer=0.004, wobble=0)
        b.box((x, -0.40, 1.74), (0.172, 0.02, 0.14), cloth, chamfer=0.004, wobble=0)
    for x, fruit in ((-0.28, 5), (0.02, 9), (0.31, 6)):
        b.box((x, -0.02, 0.86), (0.26, 0.36, 0.10), WOOD)
        for k in range(6):
            b.drum((x + (k % 2 - 0.5) * 0.11, (k // 2 - 1) * 0.10 - 0.02, 0.895), [(0.02, 0), (0.05, 0.03), (0.05, 0.06), (0.02, 0.09)], 6, STONE, plain=fruit)


def sign(b):
    b.box((0, 0.02, 0.50), (0.09, 0.09, 1.0), DARK)
    boards(b, 3, (0, -0.045, 0.80), (0.80, 0.04, 0.46), LIGHT, axis=2)
    for z in (0.68, 0.92): b.box((0, -0.075, z), (0.10, 0.02, 0.05), METAL, chamfer=0.004)
    b.stone((0.09, 0.05, 0.05), (0.17, 0.15, 0.12))
    b.stone((-0.10, -0.02, 0.04), (0.15, 0.13, 0.10), turn=30)


def mine_ladder(b):
    for x in (-0.22, 0.22): b.beam((x, -0.06, 0), (x, 0.06, 3.0), 0.07, 0.07, WOOD)
    for i in range(9): b.box((0, -0.06 + 0.04 * (0.25 + i * 0.32), 0.25 + i * 0.32), (0.50, 0.05, 0.05), LIGHT)


def mine_rock(b):
    b.stone((0, 0, 0.26), (0.80, 0.72, 0.60), SLATE, 20)
    b.stone((0.26, -0.22, 0.16), (0.44, 0.40, 0.36), STONE, 50)
    b.stone((-0.30, -0.10, 0.20), (0.38, 0.46, 0.42), STONE, -25)
    b.stone((0.06, 0.12, 0.52), (0.44, 0.40, 0.30), SLATE, 70)


def mine_clay(b):
    for x, y, size, high in ((0, 0, 0.70, 0.20), (0.24, -0.16, 0.46, 0.14), (-0.26, 0.12, 0.42, 0.13), (-0.16, -0.26, 0.34, 0.09)):
        b.drum((x, y, -0.02), [(size * 0.50, 0), (size * 0.42, high * 0.6), (size * 0.24, high)], 9, CLAY, wobble=0.02)


def fence_post(b, cell=DARK):
    b.box((0, 0, 0.40), (0.13, 0.13, 0.80), cell, chamfer=0.022)
    b.box((0, 0, 0.815), (0.10, 0.10, 0.05), cell, chamfer=0.02)


def fence_rail(b, cell=WOOD):
    """Two rails from the middle of the tile to its edge, along X."""
    for z in (0.30, 0.58): b.box((0.25, 0, z), (0.50, 0.055, 0.10), cell, wobble=0)


def gate_post(b):
    fence_post(b, WOOD)
    b.drum((0, 0, 0.86), [(0.045, 0), (0.05, 0.03), (0.02, 0.08)], 8, METAL)


def gate_rail(b):
    fence_rail(b, LIGHT)
    b.beam((0.09, -0.04, 0.27), (0.47, -0.04, 0.61), 0.05, 0.03, LIGHT)
    b.box((0.10, 0, 0.44), (0.05, 0.075, 0.42), METAL, chamfer=0.006, wobble=0)


def sprinkler(b, tier):
    high = 0.10 + 0.12 * tier
    for i in range(3 + tier):
        a = 2 * math.pi * i / (3 + tier)
        b.stone((0.15 * math.cos(a), 0.15 * math.sin(a), 0.03), (0.13, 0.11, 0.08), turn=math.degrees(a))
    pipe = METAL if tier == 1 else BRASS
    b.drum((0, 0, 0), [(0.045, 0), (0.035, high)], 8, pipe)
    b.drum((0, 0, high), [(0.03, 0), (0.075, 0.025), (0.075, 0.05), (0.03, 0.075)], 10, pipe)
    for i in range(2 + tier):
        a = 2 * math.pi * i / (2 + tier)
        out = Vector((math.cos(a), math.sin(a), 0))
        b.beam(Vector((0, 0, high + 0.04)) + out * 0.05, Vector((0, 0, high + 0.075)) + out * (0.13 + 0.025 * tier), 0.028, 0.028, pipe, chamfer=0.004, wobble=0)


def rain_barrel(b):
    b.drum((0, 0, 0), [(0.27, 0), (0.335, 0.20), (0.35, 0.40), (0.335, 0.60), (0.285, 0.80)], 12, STAVE, cap=WATER)
    for r, z in ((0.312, 0.10), (0.352, 0.30), (0.352, 0.50), (0.318, 0.70)): b.hoop((0, 0, 0), r, z)
    b.drum((0, 0, 0.79), [(0.30, 0), (0.30, 0.035)], 12, DARK, cap=WATER)
    b.box((0, -0.36, 0.16), (0.05, 0.10, 0.05), BRASS)


def jar(b, x, y, z, fruit, scale=1.0):
    s = scale
    b.drum((x, y, z), [(0.050 * s, 0), (0.060 * s, 0.02 * s), (0.060 * s, 0.11 * s), (0.045 * s, 0.135 * s)], 8, STONE, plain=fruit)
    b.drum((x, y, z + 0.13 * s), [(0.062 * s, 0), (0.055 * s, 0.03 * s)], 8, CREAM)


def preserve_bench(b):
    legs(b, 0.32, 0.22, 0.44)
    boards(b, 3, (0, 0, 0.46), (0.80, 0.58, 0.05), WOOD, axis=1)
    b.box((0, 0, 0.14), (0.68, 0.46, 0.04), WOOD)
    b.drum((-0.14, 0.02, 0.485), [(0.15, 0), (0.19, 0.05), (0.19, 0.20), (0.205, 0.22)], 12, METAL, plain=None, cap=RED)
    b.box((-0.36, 0.02, 0.64), (0.05, 0.10, 0.03), METAL)
    b.box((0.08, 0.02, 0.64), (0.05, 0.10, 0.03), METAL)
    b.beam((-0.18, 0.00, 0.66), (-0.05, 0.10, 0.92), 0.025, 0.025, LIGHT)
    for i, fruit in enumerate((5, 9, 6)): jar(b, 0.24 + (i % 2) * 0.10, -0.14 + i * 0.14, 0.485, fruit, 1.25)
    for i, fruit in enumerate((9, 5, 6, 5)): jar(b, -0.24 + i * 0.16, -0.08, 0.16, fruit, 1.2)


def seed_maker(b):
    legs(b, 0.24, 0.20, 0.30)
    boards(b, 3, (0, 0, 0.42), (0.58, 0.50, 0.30), WOOD, axis=2)
    b.drum((0, 0, 0.56), [(0.10, 0), (0.14, 0.06), (0.26, 0.24), (0.27, 0.27)], 8, LIGHT, cap=STRAW)
    b.box((0, -0.29, 0.40), (0.18, 0.12, 0.05), LIGHT, (-24, 0, 0))
    b.drum((0.28, 0, 0.45), [(0.045, 0), (0.045, 0.06)], 8, METAL, axis='X')
    b.box((0.36, 0, 0.52), (0.03, 0.04, 0.20), METAL)
    b.box((0.40, 0, 0.61), (0.10, 0.045, 0.045), LIGHT)
    b.drum((0, -0.36, 0), [(0.10, 0), (0.12, 0.10), (0.10, 0.16)], 8, CREAM, cap=STRAW)


def sap_tap(b):
    """A bucket hanging from a frame, a spout above it."""
    for x in (-0.32, 0.32): b.beam((x, 0, 0), (x * 0.88, 0, 0.92), 0.07, 0.07, DARK)
    b.box((0, 0, 0.90), (0.72, 0.08, 0.07), WOOD)
    b.drum((0, 0, 0.16), [(0.15, 0), (0.19, 0.30)], 10, STAVE, cap=STRAW)
    for r, z in ((0.163, 0.06), (0.186, 0.25)): b.hoop((0, 0, 0.16), r, z, 0.03, 10)
    for x in (-0.18, 0.18): b.beam((x, 0, 0.45), (0, 0, 0.72), 0.018, 0.018, METAL, chamfer=0.002)
    b.box((0, 0, 0.78), (0.03, 0.03, 0.18), METAL, chamfer=0.004)
    b.box((0, -0.08, 0.84), (0.045, 0.16, 0.035), BRASS, (18, 0, 0))


def crab_pot(b):
    b.box((0, 0, 0.04), (0.64, 0.56, 0.06), DARK)
    for x in (-0.28, 0.28):
        for y in (-0.24, 0.24): b.box((x, y, 0.20), (0.045, 0.045, 0.32), DARK)
    for z in (0.12, 0.20, 0.28):
        for y in (-0.245, 0.245): b.box((0, y, z), (0.58, 0.025, 0.035), STRAW)
        for x in (-0.285, 0.285): b.box((x, 0, z), (0.025, 0.50, 0.035), STRAW)
    boards(b, 5, (0, 0, 0.375), (0.62, 0.54, 0.035), WOOD, axis=0, gap=0.03)
    # a coil of rope and a float
    b.drum((-0.10, 0, 0.39), [(0.13, 0), (0.15, 0.02), (0.15, 0.05), (0.12, 0.07)], 10, STRAW)
    b.drum((0.17, 0.05, 0.39), [(0.05, 0), (0.095, 0.05), (0.095, 0.10), (0.05, 0.15)], 10, RED)


def mill(b):
    for i in range(7):
        a = 2 * math.pi * i / 7
        b.stone((0.30 * math.cos(a), 0.30 * math.sin(a), 0.12), (0.25, 0.20, 0.24), turn=math.degrees(a) + 90)
    b.drum((0, 0, 0.18), [(0.34, 0), (0.35, 0.03), (0.35, 0.19), (0.33, 0.22)], 14, STONE)
    b.drum((0, 0, 0.42), [(0.29, 0), (0.30, 0.02), (0.30, 0.14), (0.28, 0.17)], 14, SLATE)
    b.drum((0, 0, 0.59), [(0.07, 0), (0.06, 0.04)], 8, STRAW)
    b.box((0.20, -0.10, 0.70), (0.05, 0.05, 0.24), LIGHT)
    b.box((0, -0.40, 0.30), (0.16, 0.14, 0.04), LIGHT, (-14, 0, 0))


def bread_oven(b):
    for i in range(4):
        for j in range(2):
            b.stone(((i - 1.5) * 0.215, -0.32, 0.10 + j * 0.18), (0.23, 0.20, 0.19))
            b.stone(((i - 1.5) * 0.215, 0.32, 0.10 + j * 0.18), (0.23, 0.20, 0.19))
        for x in (-0.33, 0.33): b.stone((x, (i - 1.5) * 0.17, 0.10 + (i % 2) * 0.18), (0.20, 0.22, 0.20))
    b.box((0, 0, 0.20), (0.66, 0.62, 0.36), SLATE)
    b.box((0, 0, 0.40), (0.88, 0.86, 0.06), STONE, chamfer=0.02)
    b.drum((0, 0.04, 0.42), [(0.37, 0), (0.37, 0.12), (0.32, 0.26), (0.20, 0.36), (0.06, 0.40)], 14, CLAY, wobble=0.006)
    b.drum((0, -0.36, 0.565), [(0.155, -0.02), (0.155, 0.10)], 10, STONE, axis='Y')
    b.drum((0, -0.375, 0.555), [(0.112, -0.02), (0.112, 0.02)], 10, STONE, axis='Y', plain=0)
    b.box((0, -0.41, 0.435), (0.32, 0.10, 0.03), STONE)
    b.drum((0.12, 0.20, 0.66), [(0.075, 0), (0.07, 0.34), (0.095, 0.36), (0.095, 0.42)], 8, CLAY, cap=SLATE)


def cider_press(b):
    b.box((0, 0, 0.09), (0.86, 0.60, 0.10), DARK)
    b.drum((0, 0, 0.14), [(0.34, 0), (0.36, 0.07)], 14, LIGHT)
    b.drum((0, 0, 0.21), [(0.255, 0), (0.265, 0.18), (0.255, 0.36)], 12, STAVE, cap=RED)
    for z in (0.07, 0.29): b.hoop((0, 0, 0.21), 0.268, z)
    for x in (-0.39, 0.39): b.box((x, 0, 0.66), (0.09, 0.11, 1.22), DARK)
    b.box((0, 0, 1.22), (0.92, 0.15, 0.13), WOOD, chamfer=0.02)
    b.drum((0, 0, 0.60), [(0.23, 0), (0.23, 0.05)], 12, WOOD)
    b.drum((0, 0, 0.64), [(0.045, 0), (0.045, 0.78)], 8, METAL)
    b.box((0, 0, 1.40), (0.52, 0.045, 0.045), LIGHT, (0, 0, 28))
    b.box((0, -0.36, 0.20), (0.09, 0.12, 0.04), LIGHT, (-12, 0, 0))
    b.drum((0, -0.40, 0), [(0.085, 0), (0.105, 0.16)], 9, STAVE, cap=BRASS)


def smoke_house(b):
    for x in (-0.36, 0.36):
        for y in (-0.36, 0.36): b.stone((x, y, 0.05), (0.18, 0.18, 0.14))
    for side in (-1, 1):
        boards(b, 5, (side * 0.38, 0, 0.66), (0.045, 0.76, 1.10), WOOD, axis=1)
    boards(b, 5, (0, 0.38, 0.66), (0.76, 0.045, 1.10), WOOD, axis=0)
    boards(b, 5, (0, -0.38, 0.66), (0.76, 0.045, 1.10), WOOD, axis=0)
    for x in (-0.39, 0.39):
        for y in (-0.39, 0.39): b.box((x, y, 0.66), (0.08, 0.08, 1.14), DARK)
    boards(b, 3, (0, -0.415, 0.58), (0.40, 0.03, 0.88), LIGHT, axis=0)
    for z in (0.32, 0.84): b.box((0, -0.437, z), (0.38, 0.02, 0.06), DARK)
    b.box((0.14, -0.445, 0.58), (0.03, 0.03, 0.09), METAL)
    # gables and a board roof
    for y in (-0.36, 0.36):
        b.box((0, y, 1.27), (0.52, 0.04, 0.16), WOOD)
        b.box((0, y, 1.41), (0.26, 0.04, 0.16), WOOD)
    for side in (-1, 1):
        for i in range(4):
            b.box((side * 0.245, (i - 1.5) * 0.24, 1.385), (0.62, 0.232, 0.045), SLATE, (0, side * 38, 0), chamfer=0.01)
    b.box((0, 0, 1.585), (0.09, 0.98, 0.07), DARK)
    b.drum((0.18, 0.18, 1.35), [(0.07, 0), (0.07, 0.34), (0.09, 0.35), (0.09, 0.40)], 8, STONE, cap=SLATE)


def drying_rack(b):
    for x in (-0.42, 0.42):
        for y in (-0.17, 0.17): b.beam((x, y, 0), (x, y * 0.15, 1.24), 0.055, 0.055, DARK)
        b.box((x, 0, 0.30), (0.05, 0.30, 0.05), WOOD)
    for z in (0.70, 1.17): b.box((0, 0, z), (0.92, 0.045, 0.045), LIGHT)
    for i, (z, kind) in enumerate(((1.15, 'herb'), (1.15, 'fish'), (1.15, 'herb'), (1.15, 'fish'), (0.68, 'fish'), (0.68, 'herb'), (0.68, 'fish'))):
        x = (i - 1.5) * 0.20 if i < 4 else (i - 5) * 0.24
        b.box((x, 0, z - 0.04), (0.012, 0.012, 0.08), STRAW, chamfer=0.001)
        if kind == 'herb': b.drum((x, 0, z - 0.30), [(0.025, 0), (0.07, 0.08), (0.05, 0.16), (0.015, 0.24)], 7, STONE, plain=6 + i % 2)
        else:
            b.drum((x, 0, z - 0.33), [(0.055, 0), (0.018, 0.05), (0.045, 0.13), (0.04, 0.20), (0.012, 0.26)], 6, STONE, plain=10)


def cider_cask(b):
    for y in (-0.17, 0.17):
        b.box((0, y, 0.07), (0.74, 0.09, 0.12), DARK)
        for x in (-0.24, 0.24): b.box((x, y, 0.16), (0.14, 0.09, 0.12), DARK, (0, 38 if x < 0 else -38, 0))
    b.drum((0, 0, 0.47), [(0.27, -0.36), (0.335, -0.18), (0.35, 0.0), (0.335, 0.18), (0.27, 0.36)], 14, STAVE, axis='Y')
    for r, y in ((0.305, -0.27), (0.35, -0.10), (0.35, 0.10), (0.305, 0.27)): b.hoop((0, 0, 0.47), r, y, 0.04, 14, axis='Y')
    b.drum((0, 0, 0.80), [(0.035, 0), (0.03, 0.06)], 7, LIGHT)
    b.box((0, -0.40, 0.27), (0.045, 0.10, 0.045), BRASS)
    b.box((0, -0.43, 0.31), (0.09, 0.025, 0.025), BRASS)


def butter_churn(b):
    b.drum((0, 0, 0), [(0.22, 0), (0.20, 0.30), (0.165, 0.60)], 12, STAVE)
    for r, z in ((0.218, 0.09), (0.204, 0.30), (0.183, 0.50)): b.hoop((0, 0, 0), r, z)
    b.drum((0, 0, 0.59), [(0.19, 0), (0.19, 0.045), (0.07, 0.06)], 12, DARK)
    b.drum((0, 0, 0.62), [(0.022, 0), (0.022, 0.52)], 7, LIGHT)
    b.box((0, 0, 1.10), (0.20, 0.045, 0.045), LIGHT)
    b.drum((0.30, -0.16, 0), [(0.10, 0), (0.125, 0.12), (0.12, 0.15)], 10, CLAY, cap=CREAM)


def cheese_shelf(b):
    for x in (-0.42, 0.42):
        for y in (-0.21, 0.21): b.box((x, y, 0.62), (0.065, 0.065, 1.24), DARK)
    for z in (0.16, 0.56, 0.96): boards(b, 3, (0, 0, z), (0.80, 0.50, 0.04), WOOD, axis=1)
    b.beam((-0.40, 0.23, 0.18), (0.40, 0.23, 1.14), 0.05, 0.025, DARK)
    for x, z, r, h, cell in ((-0.20, 0.18, 0.17, 0.15, STRAW), (0.19, 0.18, 0.16, 0.13, CREAM), (-0.21, 0.58, 0.16, 0.13, CREAM), (0.18, 0.58, 0.18, 0.16, STRAW),
                             (-0.18, 0.98, 0.17, 0.14, STRAW), (0.20, 0.98, 0.14, 0.12, RED)):
        b.drum((x, -0.01, z), [(r * 0.94, 0), (r, 0.02), (r, h - 0.02), (r * 0.94, h)], 12, cell)


def loom(b):
    for x in (-0.42, 0.42):
        b.box((x, 0.10, 0.64), (0.075, 0.075, 1.28), DARK)
        b.beam((x, -0.30, 0), (x, 0.10, 0.70), 0.065, 0.065, DARK)
        b.box((x, -0.06, 0.06), (0.08, 0.56, 0.08), DARK)
    b.drum((-0.46, 0.10, 1.20), [(0.05, 0), (0.05, 0.92)], 9, LIGHT, axis='X')
    b.drum((-0.46, -0.06, 0.40), [(0.055, 0), (0.055, 0.92)], 9, LIGHT, axis='X')
    # the cloth so far and the threads above it
    for i, cell in enumerate((BLUE, CREAM, RED, CREAM, BLUE)):
        low, high = 0.42 + i * 0.075, 0.42 + (i + 1) * 0.075
        def at(z): return (0, -0.06 + 0.16 * (z - 0.40) / 0.80, z)
        b.beam(at(low), at(high), 0.66, 0.022, cell, chamfer=0.002, wobble=0)
    for i in range(13): b.beam(((i - 6) * 0.052, 0.02, 0.79), ((i - 6) * 0.052, 0.10, 1.20), 0.012, 0.010, CREAM, chamfer=0.001, wobble=0)
    b.box((0, 0.015, 0.86), (0.78, 0.05, 0.07), WOOD)
    b.box((0.10, -0.03, 0.83), (0.20, 0.04, 0.04), LIGHT)


def lamp_post(b):
    for i in range(5):
        a = 2 * math.pi * i / 5
        b.stone((0.10 * math.cos(a), 0.10 * math.sin(a), 0.05), (0.15, 0.13, 0.13), turn=math.degrees(a))
    b.box((0, 0, 0.90), (0.105, 0.105, 1.80), DARK, chamfer=0.02)
    for x in (-1, 1): b.beam((x * 0.03, 0, 1.58), (x * 0.13, 0, 1.79), 0.035, 0.035, WOOD)
    b.box((0, 0, 1.81), (0.32, 0.32, 0.04), DARK)
    for x in (-0.125, 0.125):
        for y in (-0.125, 0.125): b.box((x, y, 1.97), (0.028, 0.028, 0.30), METAL, chamfer=0.004, wobble=0)
    b.drum((0, 0, 2.11), [(0.25, 0), (0.25, 0.025), (0.10, 0.15), (0.03, 0.19)], 4, SLATE, start=math.pi / 4)
    b.drum((0, 0, 2.29), [(0.03, 0), (0.045, 0.03), (0.01, 0.07)], 7, METAL)


def lantern(b):
    """The lamp post's glass, a model of its own so that it can shine. Its middle is at the origin."""
    b.box((0, 0, 0), (0.215, 0.215, 0.27), CREAM, chamfer=0.01, wobble=0, plain=2)


def campfire(b):
    for i in range(8):
        a = 2 * math.pi * i / 8
        b.stone((0.33 * math.cos(a), 0.33 * math.sin(a), 0.055), (0.20, 0.16, 0.14), STONE if i % 2 else SLATE, math.degrees(a) + 90)
    b.drum((0, 0, 0), [(0.27, 0), (0.24, 0.03)], 10, SLATE, plain=1)
    for i in range(5):
        a = 2 * math.pi * i / 5 + 0.3
        b.beam((0.22 * math.cos(a), 0.22 * math.sin(a), 0.05), (-0.05 * math.cos(a), -0.05 * math.sin(a), 0.36), 0.075, 0.075, DARK if i % 2 else WOOD, chamfer=0.02)


def flame(b):
    """Tongues of fire, drawn in one shining colour. The foot is at the origin."""
    for x, y, size, high in ((0, 0, 0.13, 0.52), (0.10, -0.05, 0.08, 0.32), (-0.09, -0.06, 0.085, 0.36), (0.0, 0.10, 0.075, 0.30)):
        b.drum((x, y, 0), [(size * 0.55, 0), (size, high * 0.25), (size * 0.62, high * 0.60), (0.002, high)], 7, STONE, plain=3)


def bridge_plank(b):
    """One board across a bridge of two tiles, along Y. Its top is at the origin."""
    b.box((0, 0, -0.03), (0.23, 2.04, 0.06), WOOD, chamfer=0.014, wobble=0.004)


def bridge_plank_old(b):
    b.box((0, 0, -0.03), (0.21, 1.96, 0.06), DARK, chamfer=0.018, wobble=0.012)


def bridge_post(b):
    b.box((0, 0, 0.27), (0.13, 0.13, 0.62), DARK, chamfer=0.022)
    b.box((0, 0, 0.595), (0.16, 0.16, 0.05), WOOD, chamfer=0.018)


def bridge_rail(b):
    """A metre of rail along X, stretched to the length needed. Its middle is at the origin."""
    b.box((0, 0, 0), (1.0, 0.09, 0.08), WOOD, wobble=0)
    b.box((0, 0, -0.22), (1.0, 0.055, 0.055), WOOD, wobble=0)


PROPS = {'Workbench': workbench, 'Strongbox': strongbox, 'MarketStall': market_stall, 'Sign': sign, 'MineLadder': mine_ladder, 'MineRock': mine_rock,
         'MineClay': mine_clay, 'FencePost': fence_post, 'FenceRail': fence_rail, 'GatePost': gate_post, 'GateRail': gate_rail,
         'Sprinkler1': lambda b: sprinkler(b, 1), 'Sprinkler2': lambda b: sprinkler(b, 2), 'Sprinkler3': lambda b: sprinkler(b, 3),
         'RainBarrel': rain_barrel, 'PreserveBench': preserve_bench, 'SeedMaker': seed_maker, 'SapTap': sap_tap, 'CrabPot': crab_pot, 'Mill': mill,
         'BreadOven': bread_oven, 'CiderPress': cider_press, 'SmokeHouse': smoke_house, 'DryingRack': drying_rack, 'CiderCask': cider_cask,
         'ButterChurn': butter_churn, 'CheeseShelf': cheese_shelf, 'Loom': loom, 'LampPost': lamp_post, 'Lantern': lantern, 'Campfire': campfire,
         'Flame': flame, 'BridgePlank': bridge_plank, 'BridgePlankOld': bridge_plank_old, 'BridgePost': bridge_post, 'BridgeRail': bridge_rail}


def save_texture(path):
    image = np.ones((TEXTURE, TEXTURE, 4), dtype=np.float32)
    for cell in range(GRID * GRID):
        row, column = cell // GRID * CELL, cell % GRID * CELL
        image[row:row + CELL, column:column + CELL, :3] = paint(cell)
    texture = bpy.data.images.new('T_FarmProps', TEXTURE, TEXTURE)
    texture.pixels.foreach_set(image.ravel())
    texture.filepath_raw, texture.file_format = path, 'PNG'
    texture.save()
    return texture


def toon_material(name, texture, colour=None):
    """The texture in two tones of light, close to the game's toon pass."""
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    material.use_backface_culling = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    nodes.clear()
    out, emit, mix = nodes.new('ShaderNodeOutputMaterial'), nodes.new('ShaderNodeEmission'), nodes.new('ShaderNodeMixRGB')
    ramp, to_rgb, diffuse = nodes.new('ShaderNodeValToRGB'), nodes.new('ShaderNodeShaderToRGB'), nodes.new('ShaderNodeBsdfDiffuse')
    diffuse.inputs[0].default_value = (1, 1, 1, 1)
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[0].color = 0.16, (0.55, 0.58, 0.62, 1)
    ramp.color_ramp.elements[1].position, ramp.color_ramp.elements[1].color = 0.24, (1, 1, 1, 1)
    mix.blend_type, mix.inputs[0].default_value = 'MULTIPLY', 1
    if texture:
        picture = nodes.new('ShaderNodeTexImage')
        picture.image = texture
        links.new(picture.outputs[0], mix.inputs[1])
    else: mix.inputs[1].default_value = tuple(float(c) ** 2.2 for c in srgb(colour)) + (1,)
    links.new(diffuse.outputs[0], to_rgb.inputs[0])
    links.new(to_rgb.outputs[0], ramp.inputs[0])
    links.new(ramp.outputs[0], mix.inputs[2])
    links.new(mix.outputs[0], emit.inputs[0])
    links.new(emit.outputs[0], out.inputs[0])
    return material


def build(name, out_dir, material):
    global LEVEL
    report, first = None, None
    for level in (0, 1):
        LEVEL = level
        builder = Builder(name)
        PROPS[name](builder)
        LEVEL = 0
        mesh_name = f'SM_{name}' + ('_LOD1' if level else '')
        mesh = bpy.data.meshes.new(mesh_name)
        mesh.from_pydata(builder.vertices, [], builder.faces)
        layer = mesh.uv_layers.new(name='UVMap')
        layer.data.foreach_set('uv', [c for face in builder.uvs for uv in face for c in uv])
        if mesh.validate(): print('[prop] PROBLEM', mesh_name, 'had broken faces')
        mesh.materials.append(material)
        prop = bpy.data.objects.new(mesh_name, mesh)
        bpy.context.scene.collection.objects.link(prop)
        bpy.context.view_layer.objects.active = prop
        prop.select_set(True)
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(SMOOTH_ANGLE))
        mesh.calc_loop_triangles()
        bpy.ops.export_scene.fbx(filepath=os.path.join(out_dir, f'{mesh_name}.fbx'), use_selection=True, object_types={'MESH'},
                                 mesh_smooth_type='FACE', add_leaf_bones=False)
        prop.select_set(False)
        low = [min(v.co[i] for v in mesh.vertices) for i in range(3)]
        high = [max(v.co[i] for v in mesh.vertices) for i in range(3)]
        size = [round((h - l) * 100, 1) for l, h in zip(low, high)]
        if level:
            report['lods'].append(dict(triangles=len(mesh.loop_triangles), size_cm=size))
            prop.hide_render = True
        else:
            report = dict(name=name, texture='T_FarmProps', triangles=len(mesh.loop_triangles), size_cm=size, lowest_cm=round(low[2] * 100, 1), lods=[])
            first = prop
            if max(abs(v) for v in low[:2] + high[:2]) > 0.505 and not name.startswith('Bridge'): print('[prop] wider than its tile:', name, low, high)
    print('[prop]', name, report['size_cm'], report['triangles'], report['lods'][0]['triangles'])
    with open(os.path.join(out_dir, f'SM_{name}.json'), 'w') as f: json.dump(report, f, indent=1)
    return first


def render(props, out_dir):
    scene = bpy.context.scene
    engines = scene.render.bl_rna.properties['engine'].enum_items.keys()
    scene.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in engines else 'BLENDER_EEVEE_NEXT'
    scene.view_settings.view_transform = 'Standard'
    scene.world = bpy.data.worlds.new('World')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs[1].default_value = 0.10
    sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN'))
    sun.data.energy, sun.rotation_euler = 2.6, (0.75, -0.35, 0.5)
    scene.collection.objects.link(sun)
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    bpy.ops.mesh.primitive_plane_add(size=90)
    bpy.context.object.data.materials.append(toon_material('Grass', None, '7F9A3E'))

    def look(target, distance, yaw, pitch):
        away = Vector((math.sin(yaw) * math.cos(pitch), -math.cos(yaw) * math.cos(pitch), math.sin(pitch)))
        camera.location = Vector(target) + away * distance
        camera.rotation_euler = away.to_track_quat('Z', 'Y').to_euler()
    # sheets of twelve, close up
    shown = [p for p in props if p.name[3:] not in ('Lantern', 'Flame', 'FenceRail', 'GateRail', 'BridgePlank', 'BridgePlankOld', 'BridgePost', 'BridgeRail')]
    camera.data.lens = 60
    found = {p.name[3:]: p for p in props}
    for prop in props: prop.hide_render = True

    def place(name, x, y, z=0.0, yaw=0.0, scale=1.0):
        if name not in found: return
        thing = bpy.data.objects.new('Shown', found[name].data)
        thing.location, thing.rotation_euler.z, thing.scale.x = (x, y, z), yaw, scale
        scene.collection.objects.link(thing)
        things.append(thing)
    for sheet in range(0, len(shown), 12):
        things = []
        for i, prop in enumerate(shown[sheet:sheet + 12]):
            name = prop.name[3:]
            x, y = (i % 6 - 2.5) * 1.55, -(i // 6) * 2.3
            place(name, x, y)
            if name == 'LampPost': place('Lantern', x, y, 1.97)
            if name == 'Campfire': place('Flame', x, y, 0.12)
            if name in ('FencePost', 'GatePost'):
                for yaw in (0, math.pi): place(name.replace('Post', 'Rail'), x, y, 0, yaw)
        look((0, -0.9, 0.45), 15, 0.35, 0.55)
        scene.render.resolution_x, scene.render.resolution_y = 1700, 850
        scene.render.filepath = os.path.join(out_dir, f'Sheet{sheet // 12 + 1}.png')
        bpy.ops.render.render(write_still=True)
        for thing in things: bpy.data.objects.remove(thing)
    # a bridge
    things = []
    for i in range(16): place('BridgePlank', (i - 7.5) * 0.25, 0, 0.5)
    for x in (-1.5, 1.5):
        for y in (-0.95, 0.95): place('BridgePost', x, y, 0.5)
    for y in (-0.95, 0.95): place('BridgeRail', 0, y, 0.98, 0, 3.0)
    for i in range(4): place('BridgePlankOld', 3.0 + i * 0.25, 0, 0.5)
    look((0.8, 0, 0.6), 11, 0.5, 0.6)
    scene.render.filepath = os.path.join(out_dir, 'Bridge.png')
    bpy.ops.render.render(write_still=True)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    out_dir = arguments[0]
    names = [a for a in arguments[1:] if not a.startswith('--')] or list(PROPS)
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    material = toon_material('M_FarmProps', save_texture(os.path.join(out_dir, 'T_FarmProps.png')))
    props = [build(name, out_dir, material) for name in names]
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, 'FarmProps.blend'))
    if '--render' in arguments: render(props, out_dir)


main()
