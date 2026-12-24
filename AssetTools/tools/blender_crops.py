"""Models the crops from the painterly drawings (T-081): solid bent leaves, tubes and a small painted texture.

  blender -b --factory-startup --python-exit-code 1 -P tools/blender_crops.py -- <out_dir> [Name ...] [--render]

Works in metres, Z up, front at -Y, the foot at the origin. Writes SM_<Name>.blend, SM_<Name>.fbx, T_<Name>.png and
SM_<Name>.json; --render adds pictures (front, side, above, and a small field).
"""
import json, math, os, sys
import bpy
import numpy as np
from mathutils import Matrix, Vector

TEXTURE = 1024
CELL = TEXTURE // 2  # the texture holds 2 x 2 painted cells


def srgb(text):
    return np.array([int(text[i:i + 2], 16) for i in (0, 2, 4)], dtype=float) / 255


# --- painting: broad flat patches with wavering edges

def noise(size, cells, seed):
    """Smooth noise in -1..1."""
    grid = np.random.default_rng(seed).uniform(-1, 1, (cells + 1, cells + 1))
    t = np.linspace(0, cells, size, endpoint=False)
    i = t.astype(int)
    f = t - i
    f = f * f * (3 - 2 * f)
    a = grid[i][:, i] * (1 - f) + grid[i][:, i + 1] * f
    b = grid[i + 1][:, i] * (1 - f) + grid[i + 1][:, i + 1] * f
    return a * (1 - f[:, None]) + b * f[:, None]


def canvas():
    """u to the right, v up, both 0..1."""
    t = (np.arange(CELL) + 0.5) / CELL
    return np.meshgrid(t, t)


def fill(image, mask, colour):
    image[mask] = srgb(colour)


LOBES = [-2.05, -1.05, 0.0, 1.05, 2.05]  # angles from the tip


def paint_lobed_leaf(seed, tones, tip):
    dark, mid, light = tones
    u, v = canvas()
    x, y = u * 2 - 1, v * 2 - 1
    wobble = noise(CELL, 5, seed)
    r = np.hypot(x, y) + 0.10 * wobble
    angle = np.arctan2(x, y) + 0.13 * noise(CELL, 6, seed + 1)
    image = np.zeros((CELL, CELL, 3)) + srgb(mid)
    lit = x * math.cos(seed) + y * math.sin(seed) + 0.22 * wobble  # the side the light falls on
    fold = np.min([np.abs(angle - lobe) for lobe in LOBES], axis=0)
    fill(image, (r < 0.42 + 0.10 * np.cos(fold * 6)) & (lit < 0.25), dark)
    fill(image, (r > 0.50 - 0.16 * np.cos(fold * 6)) & (lit > 0.10), light)
    fill(image, (r > 0.66 - 0.08 * np.cos(fold * 6)) & (lit > 0.52), tip)
    return image


def paint_strip(seed, tones, tip, tip_from):
    """A long leaf: v runs from the base to the tip, u across it."""
    dark, mid, light = tones
    u, v = canvas()
    across = u + 0.05 * noise(CELL, 6, seed)
    along = v + 0.10 * noise(CELL, 4, seed + 1)
    image = np.zeros((CELL, CELL, 3)) + srgb(mid)
    fill(image, (across < 0.5) & (along < 0.75), dark)
    fill(image, (across > 0.55) & (along > 0.30), light)
    fill(image, along + 0.35 * np.abs(across - 0.5) > tip_from, tip)
    return image


def paint_ribs(seed, tones, ribs):
    """The skin of a pumpkin: u goes round it, v from the bottom to the top."""
    dark, mid, light = tones
    u, v = canvas()
    phase = (u * ribs + 0.10 * noise(CELL, 9, seed)) % 1
    height = v + 0.09 * noise(CELL, 11, seed + 1)
    image = np.zeros((CELL, CELL, 3)) + srgb(mid)
    fill(image, (phase < 0.17) | (phase > 0.86) | (height < 0.24), dark)
    fill(image, (phase > 0.30) & (phase < 0.68) & (height > 0.55) & (height < 0.88), light)
    return image


def paint_ruffled(seed, tones, rim):
    """A broad crinkled leaf: a pale rib, a dark heart, a light rim."""
    dark, mid, light = tones
    u, v = canvas()
    wobble = noise(CELL, 7, seed)
    edge = np.minimum(np.minimum(u, 1 - u), (1 - v) * 0.6) + 0.05 * wobble
    image = np.zeros((CELL, CELL, 3)) + srgb(mid)
    fill(image, (edge > 0.20) & (v + 0.12 * wobble < 0.72), dark)
    fill(image, (u + 0.08 * wobble > 0.62) & (edge > 0.09) & (v > 0.30), light)
    fill(image, edge < 0.075, rim)
    fill(image, np.abs(u - 0.5) < 0.045 * (1.1 - v), light)
    return image


def paint_bands(seed, colours, edges):
    """Colours one above another, for skins and shafts: edges are the heights where the next one starts."""
    u, v = canvas()
    height = v + 0.05 * noise(CELL, 9, seed)
    image = np.zeros((CELL, CELL, 3)) + srgb(colours[0])
    for colour, start in zip(colours[1:], edges): fill(image, height > start, colour)
    return image


def paint_skin(seed, tones):
    """A round fruit: dark below, light patches on the shoulders."""
    dark, mid, light = tones
    u, v = canvas()
    wobble = noise(CELL, 5, seed)
    image = np.zeros((CELL, CELL, 3)) + srgb(mid)
    fill(image, v + 0.16 * wobble < 0.34, dark)
    patches = noise(CELL, 5, seed + 1)
    fill(image, (v + 0.10 * wobble > 0.52) & (v < 0.90) & (patches > 0.10), light)
    return image


def paint_swatches(colours):
    """Four by four plain colours, for stems, flowers and other small parts."""
    image = np.zeros((CELL, CELL, 3))
    step = CELL // 4
    for index, colour in enumerate(colours):
        row, column = divmod(index, 4)
        image[row * step:(row + 1) * step, column * step:(column + 1) * step] = srgb(colour)
    return image


def cell_uv(cell, u, v):
    inset = 4 / CELL
    u, v = min(max(u, inset), 1 - inset), min(max(v, inset), 1 - inset)
    return ((cell % 2 + u) / 2, (cell // 2 + v) / 2)


def swatch_uv(index):
    row, column = divmod(index, 4)
    return cell_uv(3, (column + 0.5) / 4, (row + 0.5) / 4)


# --- building: one list of faces, each corner with its own uv

SWAP_METRES = (18, 35)  # how far away the camera is when the first and the second distance version take over
LEVEL = 0  # 0 = full detail, 1 and 2 = the distance versions; every shape below builds itself simpler


def pick(count, keep, odd=False):
    """Which of count points to keep: evenly spread, always both ends."""
    keep = min(count, max(2, keep))
    if odd and keep % 2 == 0 and keep < count: keep += 1  # keeps the middle one
    return sorted({round(i * (count - 1) / (keep - 1)) for i in range(keep)})


def fuller(before, after):
    """A shape with fewer sides covers less: how much wider it must be to cover the same."""
    def area(sides): return sides * math.sin(2 * math.pi / sides)
    return math.sqrt(area(before) / area(after))


class Builder:
    def __init__(self):
        self.vertices, self.faces, self.uvs = [], [], []

    def add(self, vertices, faces, uvs):
        base = len(self.vertices)
        self.vertices += [tuple(v) for v in vertices]
        self.faces += [tuple(base + i for i in face) for face in faces]
        self.uvs += [list(uv) for uv in uvs]

    def sheet(self, points, uvs, thickness):
        """A grid of points [row][column] made solid: both sides and the rim. From afar the rim is left out."""
        if LEVEL:
            rows, columns = len(points), len(points[0])
            down = pick(rows, math.ceil(rows / 2) + 1 if LEVEL == 1 else 3 if rows <= 7 else 4)
            if columns <= 5: across = pick(columns, 3 if LEVEL == 1 or columns == 5 else 2)
            else: across = pick(columns, math.ceil(columns / (LEVEL + 1)), True)
            if columns <= 5:
                # without the rim, and with a straighter outline, a leaf would look thinner
                widest = max((row[-1] - row[0]).length for row in points)
                wider = (1.06 if LEVEL == 1 else 1.16) + 1.1 * thickness / widest
                points = [[(row[0] + row[-1]) / 2 + (q - (row[0] + row[-1]) / 2) * wider for q in row] for row in points]
            points = [[points[i][j] for j in across] for i in down]
            uvs = [[uvs[i][j] for j in across] for i in down]
        rows, columns = len(points), len(points[0])
        normals = [[None] * columns for _ in range(rows)]
        for i in range(rows):
            for j in range(columns):
                a = points[min(i + 1, rows - 1)][j] - points[max(i - 1, 0)][j]
                b = points[i][min(j + 1, columns - 1)] - points[i][max(j - 1, 0)]
                n = b.cross(a)
                normals[i][j] = n.normalized() if n.length > 1e-9 else None
        for i in range(rows):
            for j in range(columns):
                if normals[i][j] is None: normals[i][j] = next((n for n in normals[i - 1] if n), Vector((0, 0, 1)))
        half = thickness / 2
        top = [points[i][j] + normals[i][j] * half for i in range(rows) for j in range(columns)]
        bottom = [points[i][j] - normals[i][j] * half for i in range(rows) for j in range(columns)]
        count = rows * columns
        flat = [uvs[i][j] for i in range(rows) for j in range(columns)]
        faces, corners = [], []

        def face(ids):
            faces.append(ids)
            corners.append([flat[k % count] for k in ids])
        for i in range(rows - 1):
            for j in range(columns - 1):
                a, b, c, d = i * columns + j, i * columns + j + 1, (i + 1) * columns + j + 1, (i + 1) * columns + j
                face((a, b, c, d))
                face((d + count, c + count, b + count, a + count))
        rim = [] if LEVEL else ([(0, j) for j in range(columns)] + [(i, columns - 1) for i in range(1, rows)]
               + [(rows - 1, j) for j in range(columns - 2, -1, -1)] + [(i, 0) for i in range(rows - 2, 0, -1)])
        for (i, j), (k, l) in zip(rim, rim[1:] + rim[:1]):
            a, b = i * columns + j, k * columns + l
            face((b, a, a + count, b + count))
        self.add(top + bottom, faces, corners)

    def tube(self, path, radii, sides, swatch):
        points = [Vector(p) for p in path]
        if LEVEL:
            keep = pick(len(points), math.ceil(len(points) / (2 if LEVEL == 1 else 4)) + 1)
            reach = 1 if len(points) > len(keep) else 0
            thickest = max(radii)
            radii = [radii[i] if i in (0, len(points) - 1) else max(radii[max(0, i - reach):i + reach + 1]) for i in keep]
            if len(keep) == 2 and len(points) > 2: radii = [thickest * 0.85] * 2
            points = [points[i] for i in keep]
            fewer = max(3, sides // 2 + 1 if LEVEL == 1 else sides // 3)
            radii = [r * fuller(sides, fewer) for r in radii]
            if isinstance(swatch, (list, tuple)): swatch = [swatch[(s * sides // fewer) % len(swatch)] for s in range(fewer)]
            sides = fewer
        rings = []
        across = Vector((1, 0, 0))
        for i, point in enumerate(points):
            along = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
            across = across - along * across.dot(along)
            if across.length < 1e-3: across = along.orthogonal()
            across.normalize()
            other = along.cross(across)
            rings.append([point + (across * math.cos(2 * math.pi * s / sides) + other * math.sin(2 * math.pi * s / sides)) * radii[i]
                          for s in range(sides)])
        faces = [(i * sides + s, i * sides + (s + 1) % sides, (i + 1) * sides + (s + 1) % sides, (i + 1) * sides + s)
                 for i in range(len(rings) - 1) for s in range(sides)]
        faces += [] if LEVEL else [tuple(reversed(range(sides)))]
        faces += [tuple((len(rings) - 1) * sides + s for s in range(sides))]
        swatches = swatch if isinstance(swatch, (list, tuple)) else [swatch] * sides
        uvs = [[swatch_uv(swatches[(k % sides) % len(swatches)])] * len(face) for k, face in enumerate(faces)]
        self.add([v for ring in rings for v in ring], faces, uvs)


def lathe(builder, centre, profile, sides, cell, ribs=0, groove=0.0, repeat=2):
    """Turns (radius, height, v) round the centre; ribs cuts grooves into it."""
    if LEVEL:
        profile = [profile[i] for i in pick(len(profile), math.ceil(len(profile) * (0.6 if LEVEL == 1 else 0.4)) + 1)]
        # a groove needs two sides, or it is left out
        fewer = max(6, sides // 2 if LEVEL == 1 else sides // 4)
        fewer = max(repeat * 2, round(fewer / repeat) * repeat)
        wider, sides = fuller(sides, fewer), fewer
        if ribs and sides < ribs * 2: ribs, wider = 0, wider * (1 - 0.25 * groove)
        profile = [(r * wider, z, v) for r, z, v in profile]
    points, faces, uvs = [], [], []
    for r, z, _ in profile:
        for s in range(sides):
            a = 2 * math.pi * s / sides
            cut = 1 - groove * abs(math.cos(a * ribs / 2)) ** 5 if ribs else 1
            points.append(Vector(centre) + Vector((math.cos(a) * r * cut, math.sin(a) * r * cut, z)))
    for i in range(len(profile) - 1):
        for s in range(sides):
            n = (s + 1) % sides
            u, u1 = (1 - abs(1 - k / sides * repeat % 2) for k in (s, s + 1))
            faces.append((i * sides + s, i * sides + n, (i + 1) * sides + n, (i + 1) * sides + s))
            v0, v1 = profile[i][2], profile[i + 1][2]
            uvs.append([cell_uv(cell, u, v0), cell_uv(cell, u1, v0), cell_uv(cell, u1, v1), cell_uv(cell, u, v1)])
    builder.add(points, faces, uvs)


def fruit_profile(radius, height, rings, dip=0.0):
    out = []
    for i in range(rings + 1):
        lat = -math.pi / 2 + math.pi * i / rings
        flat = max(0.0, math.cos(lat)) ** 0.85
        sink = dip * math.exp(-(flat / 0.33) ** 2)
        out.append((max(radius * flat, 0.001), height / 2 * (1 + math.sin(lat)) + (-sink if lat > 0 else 0.4 * sink), i / rings))
    return out


SHAPES = {
    'oval': lambda t: max(0.05, math.sin(math.pi * t ** 0.8) ** 0.8),
    'broad': lambda t: math.sin(math.pi * (0.10 + 0.78 * t)) ** 0.7,
    'kale': lambda t: 0.16 + 0.10 * t if t < 0.2 else max(0.25, math.sin(math.pi * (0.10 + 0.82 * (t - 0.2) / 0.8)) ** 0.7),
}


def blade(builder, base, yaw, length, width, rise, fall, cell, shape='oval', steps=4, columns=3, cup=0.35, ruffle=0.0,
          waves=3.5, thickness=0.009, twist=0.0):
    """A leaf from its base outwards: leaves at the angle rise, ends at -fall; cup lifts its edges, ruffle waves them."""
    point, points, uvs = Vector(base), [], []
    out, side = Vector((math.cos(yaw), math.sin(yaw), 0)), Vector((-math.sin(yaw), math.cos(yaw), 0))
    for i in range(steps + 1):
        t = i / steps
        pitch = rise - (rise + fall) * t ** 1.2
        if i: point = point + (out * math.cos(pitch) + Vector((0, 0, math.sin(pitch)))) * (length / steps)
        up = Vector((0, 0, 1)) * math.cos(pitch) - out * math.sin(pitch)
        across, lift = side * math.cos(twist) + up * math.sin(twist), up * math.cos(twist) - side * math.sin(twist)
        half, row = width / 2 * SHAPES[shape](t), []
        for c in range(columns):
            s = c / (columns - 1) * 2 - 1
            wave = ruffle * s * s * math.sin(2 * math.pi * waves * t + yaw * 3 + (1.6 if s > 0 else 0))
            row.append(point + across * half * s + lift * (half * cup * s * s + wave))
        points.append(row)
        uvs.append([cell_uv(cell, c / (columns - 1), t) for c in range(columns)])
    builder.sheet(points, uvs, thickness)
    return point


def flower(builder, heart, facing, size, petal, inner, middle):
    """Five petals round a small cup; colours are swatches."""
    turn = Vector(facing).to_track_quat('Z', 'Y').to_matrix()
    for index in range(5):
        spin = turn @ Matrix.Rotation(2 * math.pi * index / 5, 3, 'Z')
        shape = [(0.0, 0.11, 0.0), (0.40, 0.33, 0.18), (0.77, 0.30, 0.20), (1.0, 0.05, 0.09)]
        grid = [[heart + spin @ Vector((x, side * w, z + (0.07 if side else 0))) * size for side in (-1, 0, 1)] for x, w, z in shape]
        builder.sheet(grid, [[swatch_uv(inner if i < 1 and not LEVEL else petal)] * 3 for i in range(4)], size * 0.08)
    builder.tube([heart, heart + turn @ Vector((0, 0, 0.30)) * size], [0.15 * size, 0.11 * size], 6, middle)


def polar(radius, angle, z=0.0):
    return Vector((math.cos(angle) * radius, math.sin(angle) * radius, z))


GOLDEN = 2.39996


def curve(points, steps):
    """A smooth line through the points (Catmull-Rom)."""
    p = [Vector(q) for q in points]
    p = [p[0] * 2 - p[1]] + p + [p[-1] * 2 - p[-2]]
    out = []
    for i in range(1, len(p) - 2):
        for s in range(steps):
            t = s / steps
            out.append(0.5 * (2 * p[i] + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t
                              + (3 * p[i] - p[i - 1] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    return out + [p[-2]]


def taper(count, first, last):
    return [first + (last - first) * i / (count - 1) for i in range(count)]


def lobed_leaf(builder, joint, yaw, pitch, roll, size, cell, droop=0.35, thickness=0.014):
    """A broad five-lobed leaf that hangs from its joint. yaw: where the tip points; pitch: how far it dips."""
    turn = Matrix.Rotation(yaw, 3, 'Z') @ Matrix.Rotation(-pitch, 3, 'X') @ Matrix.Rotation(roll, 3, 'Y')
    segments, rings = 34, (0.0, 0.36, 0.70, 1.0)
    points, uvs = [], []
    for ring in rings:
        row, row_uv = [], []
        for s in range(segments + 1):
            angle = -2.90 + 5.80 * s / segments
            nearest = min(LOBES, key=lambda lobe: abs(lobe - angle))
            off = abs(angle - nearest) / 0.52
            edge = (0.98 - 0.17 * min(off, 1.3) ** 2) * (1.0 - 0.07 * abs(nearest)) + 0.022 * math.cos(angle * 11)
            r = ring * edge
            x, y = math.sin(angle) * r, math.cos(angle) * r + 0.12 * ring
            # each lobe is folded a little along its middle; the whole leaf bends down to its rim
            z = 0.06 * ring * off - droop * r * r + 0.03 * ring * math.sin(angle * 3 + yaw * 5)
            row.append(Vector(joint) + turn @ Vector((x, y, z)) * size)
            row_uv.append(cell_uv(cell, 0.5 + math.sin(angle) * r / 2, 0.5 + math.cos(angle) * r / 2))
        points.append(row)
        uvs.append(row_uv)
    builder.sheet(points, uvs, thickness)


def strip_leaf(builder, base, yaw, length, width, rise, fall, cell, twist=0.0, bend=0.0):
    """A long arching leaf: leaves the stalk at the angle rise and ends at the angle -fall."""
    steps = 9
    point, points, uvs = Vector(base), [], []
    for i in range(steps + 1):
        t = i / steps
        pitch = rise - (rise + fall) * min(1, t * 1.25) ** 1.1
        heading = yaw + bend * t
        out = Vector((math.cos(heading), math.sin(heading), 0))
        if i: point = point + (out * math.cos(pitch) + Vector((0, 0, math.sin(pitch)))) * (length / steps)
        side = Vector((-math.sin(heading), math.cos(heading), 0))
        up = Vector((0, 0, 1)) * math.cos(pitch) - out * math.sin(pitch)
        turned = side * math.cos(twist * t) + up * math.sin(twist * t)
        lift = up * math.cos(twist * t) - side * math.sin(twist * t)
        half = width / 2 * max(0.05, (0.62 + 1.5 * t) if t < 0.25 else (1.0 - ((t - 0.25) / 0.75) ** 2.0))
        wave = 0.010 * math.sin(i * 2.1 + yaw * 3)
        points.append([point - turned * half + lift * (half * 0.45 + wave), point, point + turned * half + lift * (half * 0.45 - wave)])
        uvs.append([cell_uv(cell, u, t) for u in (0.0, 0.5, 1.0)])
    builder.sheet(points, uvs, 0.010)


# --- the crops

def make_pumpkin():
    b = Builder()
    greens = ('647A46', '7F8D4D', 'A2A757')
    cells = [paint_lobed_leaf(3, greens, 'BDAA5A'), paint_lobed_leaf(8, greens, 'B3A658'),
             paint_ribs(5, ('9A5230', 'BC6A3A', 'CF8449'), 5),
             paint_swatches(['727F43', '8C954D', '5F6E3D', 'D9A836', 'E6BE4F', 'B98432', '8A8F55', '6E6A3C'])]

    centre, height = Vector((0.10, -0.06, 0.0)), 0.37
    lathe(b, centre, fruit_profile(0.265, height, 9, 0.055), 40, 2, ribs=10, groove=0.085)

    # the stalk goes over into a vine that arches to the root behind the fruit
    root = Vector((-0.17, 0.10, 0.0))
    top = centre + Vector((0, 0, height - 0.07))
    b.tube(curve([top, top + Vector((0.0, 0.01, 0.09)), top + Vector((-0.10, 0.06, 0.15)), root + Vector((0.02, 0.0, 0.18)), root], 4),
           taper(17, 0.030, 0.016), 7, [0, 1, 0, 2, 0, 1, 2])

    # leaves: joint, where the tip points (0 = back, clockwise seen from below), dip, roll, size, cell
    leaves = [
        ((-0.08, 0.13, 0.72), 0.75, 0.25, 0.15, 0.27, 0),
        ((0.05, 0.10, 0.60), 3.85, 0.55, -0.10, 0.215, 1),
        ((-0.31, 0.04, 0.45), 1.75, 0.45, 0.10, 0.23, 1),
        ((0.33, 0.09, 0.42), -1.45, 0.85, 0.0, 0.22, 0),
        ((-0.19, -0.20, 0.27), 2.55, 0.65, 0.05, 0.20, 0),
        ((0.10, 0.31, 0.33), 0.10, 0.85, 0.0, 0.20, 1),
    ]
    for joint, yaw, pitch, roll, size, cell in leaves:
        end = Vector(joint)
        middle = (root + end) / 2 + Vector((0, 0, 0.10))
        b.tube(curve([root + Vector((0, 0, 0.03)), middle, end], 4), taper(9, 0.015, 0.010), 5, [0, 1, 2, 0, 1])
        lobed_leaf(b, end, yaw, pitch, roll, size, cell)

    # one flower: five petals round a small cup
    heart = Vector((-0.19, -0.17, 0.45))
    b.tube(curve([root + Vector((0, 0, 0.05)), Vector((-0.20, -0.02, 0.25)), heart], 3), taper(7, 0.010, 0.012), 5, 1)
    flower(b, heart, (-0.35, -0.75, 0.55), 0.088, 4, 3, 5)

    # one curl at the ground, thick enough to survive the camera
    b.tube(curve([root + Vector((-0.02, -0.02, 0.03)), (-0.30, -0.10, 0.04), (-0.38, -0.20, 0.05), (-0.44, -0.16, 0.08), (-0.41, -0.11, 0.10), (-0.38, -0.15, 0.09)], 3),
           taper(16, 0.012, 0.007), 5, 1)
    return b, cells


def make_corn():
    b = Builder()
    greens = ('6A7B43', '86924A', 'AAAD5E')
    cells = [paint_strip(4, greens, 'B9A45C', 1.10), paint_strip(9, ('717F45', '8D964C', 'AEAF60'), 'B9A45C', 1.00),
             paint_strip(2, ('A0A85C', 'BCBF70', 'D2CD88'), 'D9C987', 1.10),
             paint_swatches(['7C8945', '939B50', '66743F', 'D2B878', 'C1A264', 'E0C98E', '9A6B3C', 'B98A4C'])]
    height = 1.52

    def stalk(z):
        return Vector((0.014 * math.sin(z * 4.1), 0.012 * math.sin(z * 3.3 + 1), z))
    levels = [height * i / 12 for i in range(13)]
    b.tube([stalk(z) for z in levels], [0.038 - 0.022 * (z / height) + (0.003 if i % 2 else 0) for i, z in enumerate(levels)], 7, [0, 1, 0, 2, 0, 1, 2])

    # leaves on both sides as on real corn, each pair turned a little further round
    count = 10
    for i in range(count):
        t = i / (count - 1)
        z = 0.24 + 1.15 * t
        yaw = 0.10 + math.pi * i + 0.47 * i
        size = math.sin(math.pi * (0.24 + 0.60 * t))
        strip_leaf(b, stalk(z), yaw, 0.40 + 0.27 * size, 0.095 + 0.055 * size, 1.15 + 0.10 * math.sin(i * 1.7), 1.50 - 0.20 * t,
                   0 if i % 3 else 1, 0.35 * math.sin(i * 2.3), 0.25 * math.sin(i * 1.3 + 1))

    # two cobs in their husks, leaning out from the stalk
    for z, yaw, size in ((0.90, -0.75, 1.75), (0.56, -2.45, 1.65)):
        out = Vector((math.cos(yaw), math.sin(yaw), 0))
        axis = (out * 0.62 + Vector((0, 0, 1))).normalized()
        foot = stalk(z) + out * 0.022
        b.tube([foot + axis * 0.25 * size * s for s in (0, 0.18, 0.42, 0.68, 0.88, 1.0)],
               [r * size for r in (0.017, 0.034, 0.041, 0.034, 0.020, 0.010)], 8, [0, 1, 1, 0, 2, 1, 0, 1])
        frame = axis.to_track_quat('Z', 'Y').to_matrix()
        for husk in range(3):
            a = 2 * math.pi * husk / 3 + yaw
            grid, uvs = [], []
            for step, (along, gap, half) in enumerate(((0.0, 0.019, 0.022), (0.08, 0.042, 0.042), (0.17, 0.040, 0.034), (0.25, 0.021, 0.006))):
                row = []
                for side in (-1, 0, 1):
                    turn = a + side * half / 0.043
                    row.append(foot + frame @ Vector((math.cos(turn) * gap, math.sin(turn) * gap, along)) * size)
                grid.append(row)
                uvs.append([cell_uv(2, u, step / 3) for u in (0.0, 0.5, 1.0)])
            b.sheet(grid, uvs, 0.007)
        tip = foot + axis * 0.245 * size
        for silk in range(5):
            a = silk * 1.7
            b.tube([tip, tip + axis * 0.03 + out * 0.008 * math.cos(a), tip + axis * 0.045 + Vector((math.cos(a), math.sin(a), -0.3)) * 0.026],
                   [0.012, 0.010, 0.005], 4, 6 if silk % 2 else 7)

    # the tassel: one upright spike and a fountain of branches
    crown = stalk(height)
    b.tube([crown, crown + Vector((0, 0, 0.14)), crown + Vector((0.005, 0, 0.28))], [0.011, 0.012, 0.004], 5, [3, 4, 5, 3, 4])
    for i in range(8):
        a, low = i * 2.4, i / 8
        out = Vector((math.cos(a), math.sin(a), 0))
        start = crown + Vector((0, 0, 0.02 + 0.07 * low))
        reach = 0.16 - 0.03 * low
        b.tube([start, start + out * reach * 0.45 + Vector((0, 0, 0.09)), start + out * reach * 0.85 + Vector((0, 0, 0.135)), start + out * reach * 1.15 + Vector((0, 0, 0.13))],
               [0.007, 0.014, 0.013, 0.004], 4, [3, 4, 5, 3])
    return b, cells


def frond(b, base, yaw, length, lean, size, cell, stem, pairs=4, radius=0.006):
    """A feathery leaf: a bent stem with pairs of leaflets and one at the tip."""
    out = polar(1, yaw)
    path = curve([base, base + out * length * 0.20 * lean + Vector((0, 0, length * 0.48)),
                  base + out * length * 0.58 * lean + Vector((0, 0, length * (0.95 - 0.30 * lean)))], 5)
    b.tube(path, taper(len(path), radius, radius * 0.5), 4, stem)
    for pair in range(pairs):
        spot = path[min(len(path) - 1, int(len(path) * (0.24 + 0.70 * pair / pairs)))]
        reach = size * (0.80 + 0.12 * min(pair, 2) - 0.10 * max(0, pair - 2))
        for side in (-1, 1):
            blade(b, spot, yaw + side * 0.95, reach, reach * 0.50, 1.00, 0.55, cell, steps=4, thickness=radius * 1.2)
    blade(b, path[-1], yaw, size * 1.05, size * 0.60, 1.05 - 0.4 * lean, 0.75, cell, steps=4, thickness=radius * 1.2)


def make_carrot():
    b = Builder()
    greens = ('7C9346', '97AC55', 'B4C06C')
    cells = [paint_strip(3, greens, 'C6CB7E', 0.95), paint_strip(7, ('869B49', 'A3B45B', 'BCC672'), 'C6CB7E', 1.05),
             paint_bands(4, ('B9622B', 'CE7A38', 'DB9150'), (0.35, 0.68)), paint_swatches(['8FA552', 'A2B25F', '7C9346'])]
    lathe(b, (0, 0, 0), [(0.070, 0.0, 0.0), (0.069, 0.018, 0.25), (0.062, 0.036, 0.5), (0.047, 0.052, 0.72), (0.026, 0.061, 0.9), (0.001, 0.063, 1.0)], 16, 2)
    for i in range(11):
        lean = 0.35 + 0.65 * (i / 10) ** 0.7
        frond(b, polar(0.018, i * GOLDEN, 0.050), i * GOLDEN, 0.50 - 0.08 * lean + 0.02 * math.sin(i * 2.7), lean, 0.140, i % 2, [0, 1, 2, 0])
    return b, cells


def bush(b, tiers, leaf, wide, stem_swatches, foot=0.03):
    """Tiers of (count, height, reach, turn): a stem to every leaf, and the leaf hanging outwards from it. Returns the joints."""
    joints, n = [], 0
    for count, height, reach, turn in tiers:
        for i in range(count):
            yaw = turn + 2 * math.pi * i / count + 0.18 * math.sin(n * 2.9)
            size = leaf * (1.0 + 0.12 * math.sin(n * 1.9))
            joint = polar(reach, yaw, height + 0.02 * math.sin(n * 2.3))
            path = curve([polar(foot * 0.6, yaw), polar(reach * 0.35, yaw, height * 0.62), joint], 3)
            b.tube(path, taper(len(path), 0.014, 0.008), 5, stem_swatches)
            blade(b, joint, yaw, size, size * wide, 0.75, 1.15, n % 2, 'broad', steps=5, cup=0.28, thickness=0.011)
            joints.append(path)
            n += 1
    return joints


def make_potato():
    b = Builder()
    cells = [paint_strip(5, ('4C6A4C', '678152', '8B9B59'), 'A3A85F', 1.05), paint_strip(11, ('55714E', '748B55', '9CA75E'), 'ABAE62', 0.98),
             paint_strip(2, ('4C6A4C', '678152', '8B9B59'), 'A3A85F', 1.05), paint_swatches(['6F8450', '82935A', '5B734A', 'F0E9D8', 'DDAE3E', 'C98F2E'])]
    bush(b, ((3, 0.34, 0.05, 0.5), (5, 0.25, 0.10, 0.0), (7, 0.16, 0.14, 0.4), (6, 0.06, 0.13, 0.1)), 0.215, 0.80, [0, 1, 2, 0, 1])
    for x, y, z in ((-0.09, -0.11, 0.44), (0.06, -0.09, 0.47), (0.02, -0.19, 0.40), (0.13, -0.16, 0.39)):
        heart = Vector((x, y, z))
        b.tube([Vector((x * 0.3, y * 0.3, 0.25)), heart], [0.008, 0.006], 4, 1)
        flower(b, heart, (x * 3, y * 3 - 0.3, 0.55), 0.056, 3, 3, 4)
    return b, cells


def make_bean():
    b = Builder()
    cells = [paint_strip(6, ('647A44', '7C8D4C', '9BA55B'), 'B0AC62', 1.06), paint_strip(13, ('6C8147', '879550', 'A8AE60'), 'B0AC62', 0.98),
             paint_strip(2, ('647A44', '7C8D4C', '9BA55B'), 'B0AC62', 1.06), paint_swatches(['788A49', '8C9853', '647A44', 'C9BE5A', 'D9CF74', 'B3A94C'])]
    bush(b, ((3, 0.50, 0.06, 0.2), (5, 0.40, 0.13, 0.7), (6, 0.28, 0.18, 0.1), (5, 0.15, 0.14, 0.6)), 0.215, 0.86, [0, 1, 2, 0, 1])
    # the pods hang in threes
    for i in range(6):
        a = i * math.pi / 3 - 0.55
        for k in range(3):
            start = polar(0.245, a + 0.11 * (k - 1), 0.285 + 0.012 * (k % 2))
            b.tube([start * 0.82 + Vector((0, 0, 0.04)), start, start + polar(0.022, a, -0.07), start + polar(0.020, a, -0.14), start + polar(0.002, a, -0.20)],
                   [0.004, 0.011, 0.017, 0.015, 0.004], 6, [3, 4, 5, 3, 4, 3])
    return b, cells


def make_tomato():
    b = Builder()
    cells = [paint_strip(3, ('5F7644', '78894D', '98A25B'), 'ACA85F', 1.10), paint_strip(12, ('687E47', '839150', 'A2AA60'), 'ACA85F', 1.05),
             paint_skin(6, ('9C4230', 'BC5239', 'CE7453')), paint_swatches(['72843F', '87944E', '5F733E', '85603D', '6F4E31', '9A744B', 'C9B083', '6D8042'])]
    b.tube([(0.03, 0.03, 0), (0.03, 0.03, 0.65), (0.03, 0.03, 1.28)], [0.017, 0.016, 0.015], 6, [3, 4, 3, 5, 3, 4])
    stem = curve([(0, 0, 0), (-0.012, -0.012, 0.4), (0.012, 0.004, 0.8), (0, 0, 1.20)], 4)
    b.tube(stem, taper(len(stem), 0.019, 0.008), 6, [0, 1, 2, 0, 1, 2])
    for z in (0.45, 0.95): b.tube([(0.015, 0.015, z), (0.015, 0.015, z + 0.022)], [0.042, 0.042], 8, 6)
    for i in range(10):
        t, yaw = i / 9, i * GOLDEN + 0.3
        foot = Vector((0, 0, 0.20 + 1.0 * t))
        reach = 0.20 - 0.09 * t
        end = foot + polar(reach, yaw, 0.03)
        path = curve([foot, foot + polar(reach * 0.5, yaw, 0.055), end], 3)
        b.tube(path, taper(len(path), 0.010, 0.006), 4, [0, 1, 2, 0])
        size = 0.290 - 0.090 * t
        blade(b, end, yaw, size, size * 0.80, 0.45, 1.20, i % 2, 'broad', steps=5)
        for spot, scale in ((path[4], 0.80),):
            for side in (-1, 1): blade(b, spot, yaw + side * 1.15, size * scale, size * scale * 0.72, 0.45, 1.1, (i + 1) % 2)
    blade(b, stem[-1], 1.0, 0.18, 0.12, 0.9, 0.6, 0)
    blade(b, stem[-1], 3.6, 0.17, 0.11, 0.8, 0.6, 1)
    for z, yaw, count in ((0.40, -0.9, 2), (0.48, 2.2, 2), (0.70, -2.4, 2), (0.80, 0.6, 2), (0.96, -1.3, 2)):
        hang = polar(0.20, yaw, z)
        b.tube([(0, 0, z + 0.07), polar(0.10, yaw, z + 0.085), hang + Vector((0, 0, 0.03))], [0.008, 0.007, 0.006], 4, 7)
        for k in range(count):
            lathe(b, hang + polar(0.047, yaw + 1.57 + k * math.pi, -0.095 + 0.014 * k), fruit_profile(0.054, 0.098, 7, 0.006), 12, 2)
    return b, cells


def make_pea():
    b = Builder()
    cells = [paint_strip(4, ('6B7F55', '84946A', 'A3AC76'), 'B0B27C', 1.12), paint_strip(10, ('748758', '8F9D6C', 'ACB37B'), 'B0B27C', 1.02),
             paint_strip(2, ('6B7F55', '84946A', 'A3AC76'), 'B0B27C', 1.12), paint_swatches(['7F9058', '93A064', '6B7F4C', 'C39A62', 'D6B27C', 'AE8650', '9DAE4E', 'B4C062', '86993F', 'DCC596'])]
    top = Vector((0, 0, 0.98))
    for k in range(3):
        a = -math.pi / 2 + 2 * math.pi * k / 3 + 0.5
        foot = polar(0.27, a)
        b.tube([foot, top + (top - foot) * 0.13], [0.016, 0.013], 6, [3, 4, 3, 5, 3, 4])
    b.tube([(0, 0, 0.955), (0, 0, 0.985), (0, 0, 1.01)], [0.040, 0.043, 0.038], 8, 9)

    def cone(turn, z):
        return polar(0.03 + 0.225 * (1 - z / 0.98), turn, z)
    for k in range(3):
        a = 2 * math.pi * k / 3
        path = [cone(a + 1.9 * z * 3, z) for z in np.linspace(0.0, 0.90, 14)]
        b.tube(path, taper(14, 0.011, 0.006), 5, [0, 1, 2, 0, 1])
    for i in range(30):
        z = 0.10 + 0.82 * (i / 29)
        size = 0.200 - 0.070 * i / 29
        blade(b, cone(i * GOLDEN, z), i * GOLDEN, size, size * 0.88, 0.55, 1.15, i % 2, 'broad')
    for i in range(12):
        a, z = i * GOLDEN + 1.0, 0.26 + 0.56 * i / 11
        s = cone(a, z) + polar(0.085, a)
        b.tube([s + polar(-0.05, a, 0.03), s + Vector((0, 0, 0.012)), s + polar(0.016, a, -0.03), s + polar(0.018, a, -0.07), s + polar(0.004, a, -0.105)],
               [0.005, 0.013, 0.026, 0.023, 0.005], 6, [6, 7, 6, 8, 6, 7])
    for i in range(3):
        a, z = i * 2.1 + 0.5, 0.35 + 0.2 * i
        s = cone(a, z)
        b.tube(curve([s, s + polar(0.10, a, 0.05), s + polar(0.15, a + 0.15, 0.09), s + polar(0.13, a + 0.30, 0.115), s + polar(0.11, a + 0.12, 0.10)], 3), taper(13, 0.007, 0.005), 4, 1)
    return b, cells


def make_cabbage():
    b = Builder()
    cells = [paint_ruffled(3, ('4C6F63', '64867A', '86A088'), 'A5B28C'), paint_ruffled(9, ('57796A', '729180', '99AC8C'), 'B3B983'),
             paint_ruffled(5, ('8FA868', 'AEBF7B', 'CBD294'), 'D3D79E'), paint_swatches(['7D9670', '91A67E'])]
    lathe(b, (0, 0, 0.0), fruit_profile(0.185, 0.33, 10), 24, 2, repeat=4)
    for i in range(3):  # leaves wrapped round the head
        yaw = i * 2.094 + 0.9
        blade(b, polar(0.085, yaw, 0.01), yaw, 0.46, 0.34, 1.05, -2.75, 2, 'broad', 8, 5, cup=0.32, thickness=0.012)
    # the middle ring stands round the head, the outer one opens over the soil
    for count, rise, fall, length, width, start, foot, cell in ((6, 0.75, -1.45, 0.34, 0.31, 0.2, 0.11, 1), (7, 0.55, 0.25, 0.33, 0.30, 0.65, 0.09, 0)):
        for i in range(count):
            yaw = start + 2 * math.pi * i / count
            blade(b, polar(foot, yaw, 0.01), yaw, length, width, rise, fall, cell, 'broad', 9, 5, cup=0.30, ruffle=0.020, waves=1.6, thickness=0.013)
    return b, cells


def kale_plant(scale, leaves, stalk, tones, rim, heart, rim_heart, thick):
    b = Builder()
    cells = [paint_ruffled(4, tones, rim), paint_ruffled(12, tones, rim), paint_ruffled(7, heart, rim_heart), paint_swatches(['7F9255', '93A263', '6A7F4B'])]
    b.tube([(0, 0, 0), (0, 0, stalk * 0.6), (0, 0, stalk * 1.3)], [0.045 * scale, 0.036 * scale, 0.02 * scale], 9, [0, 1, 0, 2, 0, 1, 0, 2, 1])
    kale_leaves(b, scale, leaves, stalk, thick)
    return b, cells


def kale_leaves(b, scale, leaves, stalk, thick):
    for i in range(leaves):
        t = i / (leaves - 1)  # 0 = lowest and widest, 1 = the heart
        yaw = i * GOLDEN
        length = scale * (0.42 + 0.06 * math.sin(math.pi * t))
        blade(b, polar(0.02 * scale, yaw, stalk * (0.35 + 0.75 * t)), yaw, length, length * (0.50 - 0.10 * t), 0.95 + 0.50 * t, 0.95 - 2.10 * t,
              2 if t > 0.72 else i % 2, 'kale', 13, 5, cup=0.30, ruffle=0.038 * scale, waves=2.6, thickness=thick)


def make_kale():
    return kale_plant(1.0, 15, 0.13, ('3F6455', '527766', '78946F'), '9BAA72', ('4F7560', '6B8D70', '93A878'), 'ABB67C', 0.011)


def make_giant_kale():
    return kale_plant(3.7, 20, 0.42, ('456B5E', '5C8271', '86A083'), 'B2B878', ('86A88C', 'A3BE9C', 'BFD0AC'), 'CBD3A4', 0.035)


def make_leek():
    b = Builder()
    cells = [paint_strip(3, ('466658', '5B7A63', '83976B'), '99A56F', 1.05), paint_strip(8, ('4F705E', '68866B', '92A274'), '99A56F', 1.12),
             paint_bands(5, ('E8D9B5', 'F0E4C6', 'C4CC94', '8DA36B'), (0.30, 0.58, 0.80)), paint_swatches(['8DA36B'])]
    for k, (x, y, lean) in enumerate(((-0.075, 0.02, -0.9), (0.075, 0.03, 0.8), (0.0, -0.065, 0.1))):
        foot = Vector((x, y, 0))
        lathe(b, foot, [(0.036, 0.0, 0.0), (0.040, 0.04, 0.2), (0.038, 0.12, 0.5), (0.042, 0.20, 0.8), (0.036, 0.25, 1.0), (0.001, 0.26, 1.0)], 10, 2)
        for i in range(5):
            yaw = (0 if i % 2 else math.pi) + 0.45 * math.sin(i * 2 + k * 2.1) + k * 1.05
            strip_leaf(b, foot + polar(0.012, yaw, 0.17 + 0.012 * i), yaw, 0.46 + 0.025 * i, 0.135, 1.42 + 0.03 * i, 0.95 - 0.36 * i, (i + k) % 2, 0.2 * math.sin(i + k))
    return b, cells


def make_wheat():
    b = Builder()
    cells = [paint_strip(3, ('8E934B', 'AAA350', 'C6B25F'), 'D2B566', 0.95), paint_strip(8, ('A79A4B', 'BFA955', 'D3B867'), 'DABF76', 0.80),
             paint_strip(2, ('728C4C', '8AA156', 'A9B867'), 'B5BE6E', 1.05), paint_swatches(['B8993F', 'CBAA50', 'A78B3C', 'C08F35', 'D8AC4C', 'E6C56F', 'A9792C', '7E9450', '93A659', '6B8045'])]
    for i in range(16):
        yaw, r = i * GOLDEN, 0.20 * math.sqrt((i + 0.5) / 16)
        tall = 0.78 - 1.1 * r + 0.05 * math.sin(i * 2.3)
        foot, neck = polar(r * 0.75, yaw), polar(r * 1.55, yaw + 0.1, tall)
        b.tube(curve([foot, (foot + neck) / 2 + polar(-0.01, yaw), neck], 2), taper(5, 0.013, 0.008), 4, [0, 1, 2, 0])
        axis = (Vector((0, 0, 1)) + polar(0.35 + 0.2 * math.sin(i), yaw)).normalized()
        path, radii = [], []
        for ring in range(10):
            path.append(neck + axis * 0.20 * ring / 9 + polar(0.02, yaw) * (ring / 9) ** 2)
            radii.append((0.036 if ring % 2 else 0.025) * (1 - 0.45 * (ring / 9) ** 3) if 0 < ring < 9 else 0.005)
        b.tube(path, radii, 6, [3, 4, 5, 3, 6, 4])
        strip_leaf(b, polar(r * 0.95, yaw, 0.10 + 0.42 * (i % 5) / 4), yaw + 0.5, 0.40, 0.058, 1.30, 1.15, i % 2)
    return b, cells


def make_giant_carrot():
    b = Builder()
    cells = [paint_strip(3, ('62783F', '7F8F4B', 'A3A95A'), 'BDB25F', 0.95), paint_strip(7, ('6C8143', '8A984F', 'AFB160'), 'BDB25F', 1.05),
             paint_bands(4, ('B0602F', 'BE6E37', 'B0602F', 'C97C41', 'BE6E37', 'D28A4E'), (0.20, 0.38, 0.45, 0.66, 0.73)), paint_swatches(['7F8F4B', '98A257', '687C40'])]
    lathe(b, (0, 0, 0), [(1.25 * math.cos(a) + (0.012 if i % 2 else -0.012), 1.02 * math.sin(a), i / 12) for i, a in enumerate(np.linspace(0, 1.45, 13))] + [(0.001, 0.98, 1.0)], 40, 2)
    for i in range(12):
        lean = 0.30 + 0.70 * (i / 11) ** 0.8
        frond(b, polar(0.13, i * GOLDEN, 0.96), i * GOLDEN, 1.50 - 0.25 * lean, lean * 1.25, 0.56, i % 2, [0, 1, 2, 0, 1], pairs=4, radius=0.030)
    return b, cells


def make_giant_tomato():
    b = Builder()
    greens = ('62773F', '7C8B48', '9DA356')
    cells = [paint_lobed_leaf(3, greens, 'B0A658'), paint_strip(8, greens, 'B0A658', 1.1),
             paint_skin(6, ('8E392C', 'AB4635', 'BC5B45')), paint_swatches(['75863F', '8A9549', '61733A'])]
    lathe(b, (0, 0, -0.07), fruit_profile(1.36, 1.72, 16, 0.17), 64, 2, ribs=8, groove=0.075)
    for i in range(7):
        blade(b, polar(0.06, i * 0.8976, 1.60), i * 0.8976, 1.02, 0.36, 0.42, 0.75, 1, steps=8, thickness=0.035)
    stem = curve([(0, 0, 1.50), (0.0, 0, 1.92), (0.04, 0, 2.22), (0.20, 0, 2.42), (0.34, -0.01, 2.28), (0.26, -0.02, 2.12), (0.16, 0, 2.20)], 4)
    b.tube(stem, taper(len(stem), 0.095, 0.035), 8, [0, 1, 0, 2, 0, 1, 0, 2])
    for joint, yaw in (((0.58, 0.05, 2.12), -1.20), ((-0.56, -0.05, 2.12), 1.35)):
        b.tube(curve([(0.0, 0, 1.85), (joint[0] * 0.55, 0, joint[2] + 0.02), joint], 4), taper(9, 0.050, 0.032), 6, [0, 1, 2, 0, 1, 2])
        lobed_leaf(b, joint, yaw, 0.75, 0.0, 0.66, 0, thickness=0.035)
    return b, cells


def make_giant_pumpkin():
    b = Builder()
    greens = ('5F7643', '7B8B4B', 'A0A556')
    cells = [paint_lobed_leaf(3, greens, 'BDAA5A'), paint_lobed_leaf(8, greens, 'B3A658'),
             paint_ribs(5, ('9C552F', 'BC6B39', 'CB8249'), 7), paint_swatches(['727F43', '8C954D', '5F6E3D'])]
    lathe(b, (-0.08, 0, -0.08), fruit_profile(1.32, 1.52, 16, 0.20), 84, 2, ribs=14, groove=0.085)
    vine = curve([(-0.08, 0, 1.24), (-0.05, -0.02, 1.58), (0.25, -0.06, 1.78), (0.85, -0.12, 1.58), (1.28, -0.20, 1.08), (1.38, -0.30, 0.40), (1.30, -0.42, 0.05)], 4)
    b.tube(vine, taper(len(vine), 0.15, 0.045), 9, [0, 1, 0, 2, 0, 1, 0, 2, 1])
    for joint, start, yaw, pitch, size, cell in (((-0.10, 0.10, 2.22), 7, 0.5, 0.35, 0.80, 0), ((0.70, 0.12, 2.00), 11, -0.7, 0.50, 0.62, 1),
                                                 ((0.98, -0.42, 1.48), 14, -2.6, 0.85, 0.58, 0), ((1.22, -0.66, 0.74), 19, -2.8, 0.95, 0.52, 1), ((1.12, 0.40, 1.25), 16, -1.0, 0.90, 0.54, 1)):
        foot = vine[start]
        b.tube(curve([foot, (foot + Vector(joint)) / 2 + Vector((0, 0, 0.10)), joint], 3), taper(7, 0.050, 0.032), 6, [0, 1, 2, 0, 1, 2])
        lobed_leaf(b, joint, yaw, pitch, 0.0, size, cell, thickness=0.035)
    return b, cells


CROPS = {'Carrot': make_carrot, 'Potato': make_potato, 'Pea': make_pea, 'Cabbage': make_cabbage, 'Tomato': make_tomato, 'Corn': make_corn,
         'Bean': make_bean, 'Pumpkin': make_pumpkin, 'Kale': make_kale, 'Leek': make_leek, 'Wheat': make_wheat,
         'GiantCarrot': make_giant_carrot, 'GiantTomato': make_giant_tomato, 'GiantPumpkin': make_giant_pumpkin, 'GiantKale': make_giant_kale}


# --- output

# --- the younger stages: they use the ripe crop's texture

def make_seeds():
    """The first stage of every crop: a little mound with a few seeds in it."""
    b = Builder()
    soil = paint_skin(3, ('4B2F1D', '5C3B25', '6E4A30'))
    cells = [soil, soil, soil, paint_swatches(['D8BE8A', 'C4A66E', 'E4CF9F'])]
    lathe(b, (0, 0, 0), [(0.150, 0.0, 0.0), (0.135, 0.018, 0.2), (0.105, 0.036, 0.45), (0.060, 0.048, 0.7), (0.001, 0.052, 1.0)], 14, 0)
    for i in range(5):
        a, r = i * GOLDEN, 0.028 + 0.052 * (i % 3) / 2
        spot = polar(r, a, 0.052 - 0.10 * r)
        along = polar(0.016, a * 1.7)
        b.tube([spot - along, spot - along * 0.4, spot + along * 0.4, spot + along], [0.004, 0.011, 0.011, 0.004], 6, [i % 3])
    return b, cells


def sprout_pair(b, wide=0.75):
    """Two round seed leaves and the first real pair above them."""
    b.tube([(0, 0, 0), (0.004, 0, 0.05), (0, 0.004, 0.12)], [0.010, 0.009, 0.007], 5, [0, 1, 0, 0, 1])
    for side in (0, math.pi):
        blade(b, (0, 0, 0.060), side + 0.35, 0.090, 0.066, 0.45, 0.15, 1, 'broad', thickness=0.008)
        blade(b, (0, 0, 0.115), side + 1.85, 0.135, 0.135 * wide, 0.95, 0.45, 0, 'broad', steps=5, thickness=0.008)


def sprout_grass(b, count, length, width, cells_used):
    """A few blades out of one point."""
    for i in range(count):
        blade(b, polar(0.006, i * GOLDEN), i * GOLDEN + 0.4, length * (1.0 - 0.10 * i), width, 1.45 - 0.05 * i, -0.75 + 0.16 * i, cells_used[i % len(cells_used)], steps=6, thickness=0.007)


def sprout_rosette(b, shape, width):
    """Four small leaves standing round the heart."""
    for i in range(5):
        yaw = i * GOLDEN
        blade(b, polar(0.008, yaw, 0.012), yaw, 0.155 - 0.012 * i, width, 0.75 + 0.14 * i, 0.10 - 0.12 * i, i % 2, shape, 7, 5, cup=0.30, ruffle=0.006, waves=1.8, thickness=0.008)


def sprout_carrot(b):
    for i in range(4): frond(b, polar(0.006, i * GOLDEN), i * GOLDEN, 0.20 - 0.015 * i, 0.45 + 0.18 * i, 0.062, i % 2, [0, 1, 2, 0], pairs=2, radius=0.005)


def young_carrot(b):
    lathe(b, (0, 0, 0), [(0.036, 0.0, 0.0), (0.033, 0.012, 0.35), (0.020, 0.022, 0.7), (0.001, 0.025, 1.0)], 12, 2)
    for i in range(7):
        lean = 0.35 + 0.65 * (i / 6) ** 0.7
        frond(b, polar(0.012, i * GOLDEN, 0.015), i * GOLDEN, 0.34 - 0.05 * lean, lean, 0.105, i % 2, [0, 1, 2, 0], pairs=3)


def young_potato(b):
    bush(b, ((3, 0.20, 0.04, 0.5), (5, 0.12, 0.08, 0.0), (5, 0.045, 0.07, 0.6)), 0.150, 0.80, [0, 1, 2, 0, 1])


def young_bean(b):
    bush(b, ((3, 0.30, 0.04, 0.2), (4, 0.20, 0.09, 0.7), (4, 0.10, 0.08, 0.1)), 0.160, 0.86, [0, 1, 2, 0, 1])


def young_tomato(b):
    """Also what a picked plant goes back to, so the stake is already there."""
    b.tube([(0.03, 0.03, 0), (0.03, 0.03, 0.65), (0.03, 0.03, 1.28)], [0.017, 0.016, 0.015], 6, [3, 4, 3, 5, 3, 4])
    stem = curve([(0, 0, 0), (-0.010, -0.010, 0.25), (0.010, 0.004, 0.50), (0, 0, 0.72)], 4)
    b.tube(stem, taper(len(stem), 0.016, 0.007), 6, [0, 1, 2, 0, 1, 2])
    b.tube([(0.015, 0.015, 0.45), (0.015, 0.015, 0.472)], [0.040, 0.040], 8, 6)
    for i in range(7):
        t, yaw = i / 6, i * GOLDEN + 0.3
        foot = Vector((0, 0, 0.14 + 0.54 * t))
        end = foot + polar(0.15 - 0.07 * t, yaw, 0.03)
        b.tube([foot, (foot + end) / 2 + Vector((0, 0, 0.02)), end], [0.009, 0.008, 0.006], 4, [0, 1, 2, 0])
        size = 0.225 - 0.075 * t
        blade(b, end, yaw, size, size * 0.80, 0.50, 1.10, i % 2, 'broad', steps=5)
        for side in (-1, 1): blade(b, (foot + end) / 2 + Vector((0, 0, 0.02)), yaw + side * 1.15, size * 0.72, size * 0.52, 0.50, 1.0, (i + 1) % 2)
    blade(b, stem[-1], 1.0, 0.13, 0.09, 1.0, 0.4, 0)
    blade(b, stem[-1], 3.9, 0.12, 0.08, 0.9, 0.4, 1)


def young_pea(b):
    """The poles stand from the start of the climb, the vines are halfway up."""
    top = Vector((0, 0, 0.98))
    for k in range(3):
        foot = polar(0.27, -math.pi / 2 + 2 * math.pi * k / 3 + 0.5)
        b.tube([foot, top + (top - foot) * 0.13], [0.016, 0.013], 6, [3, 4, 3, 5, 3, 4])
    b.tube([(0, 0, 0.955), (0, 0, 0.985), (0, 0, 1.01)], [0.040, 0.043, 0.038], 8, 9)
    for k in range(3):
        path = [polar(0.03 + 0.225 * (1 - z / 0.98), 2 * math.pi * k / 3 + 5.7 * z, z) for z in np.linspace(0.0, 0.48 + 0.05 * k, 9)]
        b.tube(path, taper(9, 0.010, 0.005), 5, [0, 1, 2, 0, 1])
        for i in range(5):
            spot, size = path[1 + i * 7 // 4], 0.165 - 0.015 * i
            blade(b, spot, math.atan2(spot.y, spot.x) + 0.5 * math.sin(i * 2.6), size, size * 0.88, 0.60, 1.05, (i + k) % 2, 'broad')


def young_cabbage(b):
    """An open rosette: the head closes only when it is ripe."""
    for count, rise, fall, length, width, start, cell in ((3, 1.25, -1.35, 0.17, 0.15, 0.5, 2), (5, 0.95, -0.45, 0.24, 0.21, 0.2, 1), (6, 0.55, 0.20, 0.25, 0.22, 0.7, 0)):
        for i in range(count):
            yaw = start + 2 * math.pi * i / count
            blade(b, polar(0.030, yaw, 0.012), yaw, length, width, rise, fall, cell, 'broad', 8, 5, cup=0.30, ruffle=0.013, waves=1.6, thickness=0.011)


def young_kale(b):
    b.tube([(0, 0, 0), (0, 0, 0.05), (0, 0, 0.09)], [0.026, 0.021, 0.012], 7, [0, 1, 0, 2, 0, 1, 2])
    kale_leaves(b, 0.62, 9, 0.07, 0.010)


def young_leek(b):
    for k, (x, y) in enumerate(((-0.055, 0.015), (0.055, 0.022), (0.0, -0.048))):
        foot = Vector((x, y, 0))
        lathe(b, foot, [(0.020, 0.0, 0.3), (0.022, 0.05, 0.55), (0.021, 0.10, 0.85), (0.001, 0.11, 1.0)], 8, 2)
        for i in range(3):
            yaw = (0 if i % 2 else math.pi) + 0.5 * math.sin(i * 2 + k * 2.1) + k * 1.05
            strip_leaf(b, foot + polar(0.006, yaw, 0.07 + 0.01 * i), yaw, 0.29 + 0.02 * i, 0.075, 1.40 + 0.04 * i, 0.85 - 0.45 * i, (i + k) % 2)


def young_wheat(b):
    """Still green: tall blades and no ears."""
    for i in range(14):
        yaw, r = i * GOLDEN, 0.19 * math.sqrt((i + 0.5) / 14)
        b.tube([polar(r * 0.75, yaw), polar(r * 1.05, yaw, 0.30 - 0.4 * r)], [0.011, 0.006], 4, [7, 8, 9, 7])
        for k in range(2): strip_leaf(b, polar(r * (0.80 + 0.15 * k), yaw, 0.05 + 0.13 * k), yaw + 0.6 - 1.1 * k, 0.44 - 0.05 * k, 0.050, 1.48, -0.55 + 0.25 * (i % 4), 2)


def young_corn(b):
    height = 0.66
    b.tube([(0.010 * math.sin(z * 5), 0.008 * math.sin(z * 4 + 1), z) for z in np.linspace(0, height, 7)], taper(7, 0.030, 0.014), 7, [0, 1, 0, 2, 0, 1, 2])
    for i in range(7):
        t = i / 6
        strip_leaf(b, (0, 0, 0.10 + (height - 0.12) * t), 0.10 + 3.61 * i, 0.36 + 0.13 * math.sin(math.pi * (0.25 + 0.55 * t)), 0.105, 1.20 + 0.14 * t, 1.25 - 0.55 * t, i % 2, 0.3 * math.sin(i * 2.3))


def young_pumpkin(b):
    """Leaves and the first flower, no fruit yet."""
    root = Vector((0, 0, 0))
    for joint, yaw, pitch, size, cell in (((-0.05, 0.10, 0.40), 0.6, 0.30, 0.185, 0), ((0.17, 0.02, 0.30), -1.4, 0.55, 0.165, 1), ((-0.19, 0.0, 0.28), 1.7, 0.55, 0.165, 1),
                                          ((0.06, -0.15, 0.22), 3.5, 0.60, 0.155, 0), ((0.10, 0.20, 0.20), -0.4, 0.70, 0.145, 1)):
        end = Vector(joint)
        b.tube(curve([root, end / 2 + Vector((0, 0, 0.06)), end], 3), taper(7, 0.013, 0.009), 5, [0, 1, 2, 0, 1])
        lobed_leaf(b, end, yaw, pitch, 0.0, size, cell)
    heart = Vector((-0.10, -0.14, 0.27))
    b.tube(curve([root, Vector((-0.06, -0.05, 0.14)), heart], 3), taper(7, 0.009, 0.010), 5, 1)
    flower(b, heart, (-0.35, -0.75, 0.55), 0.070, 4, 3, 5)
    b.tube(curve([root, (0.16, -0.10, 0.03), (0.25, -0.20, 0.04), (0.30, -0.17, 0.07), (0.27, -0.13, 0.08)], 3), taper(13, 0.010, 0.006), 5, 1)


YOUNG = {'Carrot': young_carrot, 'Potato': young_potato, 'Pea': young_pea, 'Cabbage': young_cabbage, 'Tomato': young_tomato, 'Corn': young_corn,
         'Bean': young_bean, 'Pumpkin': young_pumpkin, 'Kale': young_kale, 'Leek': young_leek, 'Wheat': young_wheat}
SPROUTS = {'Carrot': sprout_carrot, 'Potato': sprout_pair, 'Pea': sprout_pair, 'Cabbage': lambda b: sprout_rosette(b, 'broad', 0.110), 'Tomato': lambda b: sprout_pair(b, 0.60),
           'Corn': lambda b: sprout_grass(b, 4, 0.30, 0.060, (0, 1)), 'Bean': lambda b: sprout_pair(b, 0.95), 'Pumpkin': lambda b: sprout_pair(b, 1.10),
           'Kale': lambda b: sprout_rosette(b, 'kale', 0.080), 'Leek': lambda b: sprout_grass(b, 4, 0.26, 0.036, (0, 1)), 'Wheat': lambda b: sprout_grass(b, 7, 0.24, 0.030, (2,))}
RIPE = list(CROPS)
CROPS['Seeds'] = make_seeds
made = {}  # crop -> its cells and material, shared by its stages


def make(name):
    """A crop by name: Carrot (ripe), Carrot_Young, Carrot_Sprout, or Seeds for all of them."""
    base, _, stage = name.partition('_')
    builder, cells = (None, made[base][0]) if base in made and stage else CROPS[base]()
    if stage:
        builder = Builder()
        (YOUNG if stage == 'Young' else SPROUTS)[base](builder)
    return base, builder, cells


def without_paint(paint):
    """The distance versions share the full crop's texture, so nothing is painted for them."""
    return lambda *args, **kwargs: None if LEVEL else paint(*args, **kwargs)


for _name in [n for n in globals() if n.startswith('paint_')]: globals()[_name] = without_paint(globals()[_name])


def save_texture(cells, path):
    image = np.ones((TEXTURE, TEXTURE, 4), dtype=np.float32)
    for index, cell in enumerate(cells):
        row, column = index // 2 * CELL, index % 2 * CELL
        image[row:row + CELL, column:column + CELL, :3] = cell
    texture = bpy.data.images.new(os.path.basename(path)[:-4], TEXTURE, TEXTURE)
    texture.pixels.foreach_set(image.ravel())
    texture.filepath_raw, texture.file_format = path, 'PNG'
    texture.save()
    return texture


def toon_material(name, texture):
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
    links.new(diffuse.outputs[0], to_rgb.inputs[0])
    links.new(to_rgb.outputs[0], ramp.inputs[0])
    links.new(ramp.outputs[0], mix.inputs[2])
    links.new(mix.outputs[0], emit.inputs[0])
    links.new(emit.outputs[0], out.inputs[0])
    return material, mix


def build(name, out_dir):
    """The crop and its distance versions, each in its own FBX, with one json for all of them."""
    global LEVEL
    made_here, report = [], None
    for level in (0, 1, 2):
        LEVEL = level
        base, builder, cells = make(name)
        LEVEL = 0
        if base not in made: made[base] = (cells, toon_material(f'M_{base}', save_texture(cells, os.path.join(out_dir, f'T_{base}.png')))[0])
        crop = build_mesh(f'SM_{name}' + (f'_LOD{level}' if level else ''), builder, made[base][1], bool(level), out_dir)
        mesh = crop.data
        size = [max(v.co[i] for v in mesh.vertices) - min(v.co[i] for v in mesh.vertices) for i in range(3)]
        if level: report['lods'].append(dict(triangles=len(mesh.loop_triangles), size_cm=[round(s * 100, 1) for s in size]))
        else:
            report = dict(name=name, texture=f'T_{base}', triangles=len(mesh.loop_triangles), size_cm=[round(s * 100, 1) for s in size],
                          lowest_cm=round(min(v.co.z for v in mesh.vertices) * 100, 1), lods=[])
        made_here.append(crop)
    print('[crop]', name, report['size_cm'], [report['triangles']] + [lod['triangles'] for lod in report['lods']], [lod['size_cm'] for lod in report['lods']])
    with open(os.path.join(out_dir, f'SM_{name}.json'), 'w') as f: json.dump(report, f, indent=1)
    return made_here


def build_mesh(mesh_name, builder, material, simple, out_dir):
    mesh = bpy.data.meshes.new(mesh_name)
    mesh.from_pydata(builder.vertices, [], builder.faces)
    layer = mesh.uv_layers.new(name='UVMap')
    layer.data.foreach_set('uv', [c for face in builder.uvs for uv in face for c in uv])
    mesh.validate()
    mesh.materials.append(material)
    crop = bpy.data.objects.new(mesh_name, mesh)
    bpy.context.scene.collection.objects.link(crop)
    bpy.context.view_layer.objects.active = crop
    crop.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.remove_doubles(threshold=0.0004)
    # leaves without a rim are open: Blender would guess their sides, and they are built the right way round
    if not simple: bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(50 if not simple else 70))
    mesh.calc_loop_triangles()
    bpy.ops.export_scene.fbx(filepath=os.path.join(out_dir, f'{mesh_name}.fbx'), use_selection=True, object_types={'MESH'},
                             mesh_smooth_type='FACE', path_mode='COPY', embed_textures=True, add_leaf_bones=False)
    crop.select_set(False)
    return crop


def look(camera, target, distance, yaw, pitch):
    away = Vector((math.sin(yaw) * math.cos(pitch), -math.cos(yaw) * math.cos(pitch), math.sin(pitch)))
    camera.location = Vector(target) + away * distance
    camera.rotation_euler = away.to_track_quat('Z', 'Y').to_euler()


def flat(name, colour):
    material, mix = toon_material(name, None)
    mix.inputs[1].default_value = tuple(float(c) ** 2.2 for c in srgb(colour)) + (1,)
    return material


def studio():
    scene = bpy.context.scene
    engines = scene.render.bl_rna.properties['engine'].enum_items.keys()
    scene.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in engines else 'BLENDER_EEVEE_NEXT'
    scene.view_settings.view_transform = 'Standard'
    scene.world = bpy.data.worlds.new('World')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value = (0.93, 0.90, 0.83, 1)
    scene.world.node_tree.nodes['Background'].inputs[1].default_value = 0.10
    background = scene.world.node_tree
    sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN'))
    sun.data.energy, sun.rotation_euler = 2.6, (0.75, -0.35, 0.5)
    scene.collection.objects.link(sun)
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.lens = 85
    return scene, camera


def render_lods(built, out_dir):
    """Every crop and its distance versions from the farming camera: the row close up, and each at the distances where it is swapped."""
    scene, camera = studio()
    scene.render.film_transparent = True
    everything = [crop for versions in built.values() for crop in versions]
    camera.data.sensor_width, camera.data.angle = 36, math.radians(55)
    for crop in everything: crop.hide_render = True
    pitch = math.radians(45)
    for name, versions in built.items():
        for index, crop in enumerate(versions):
            crop.hide_render = False
            tall, wide = versions[0].dimensions.z, max(versions[0].dimensions)
            shots = [('near', wide * 1.9, 300)]
            # at a distance: only the middle of a 1920 wide picture, so a pixel here is a pixel in the game
            for distance in SWAP_METRES: shots.append((f'{distance}m', distance, 1920))
            for label, distance, full in shots:
                look(camera, (0, 0, tall * 0.45), distance, 0.4, pitch)
                scene.render.resolution_x = scene.render.resolution_y = full
                scene.render.use_border = scene.render.use_crop_to_border = full == 1920
                half = min(0.5, wide * 0.75 / (2 * distance * math.tan(math.radians(27.5))))
                scene.render.border_min_x = scene.render.border_min_y = 0.5 - half
                scene.render.border_max_x = scene.render.border_max_y = 0.5 + half
                scene.render.filepath = os.path.join(out_dir, 'lods', f'{name}_{index}_{label}.png')
                bpy.ops.render.render(write_still=True)
            crop.hide_render = True


def render(crops, out_dir, stages):
    scene, camera = studio()

    def shoot(name, width=600, height=600):
        scene.render.resolution_x, scene.render.resolution_y = width, height
        scene.render.filepath = os.path.join(out_dir, name)
        bpy.ops.render.render(write_still=True)

    scene.render.film_transparent = True
    everything, crops = crops, [c for c in crops if '_' not in c.name[3:] and c.name != 'SM_Seeds']
    for crop in everything: crop.hide_render = True
    found = {c.name[3:]: c for c in everything}

    def place(source, x, y, turn=0.6):
        plant = bpy.data.objects.new('Plant', source.data)
        plant.location = (x, y, 0.03)
        plant.rotation_euler.z = float(rng.uniform(-turn, turn))
        scene.collection.objects.link(plant)
        return plant

    def bed(x, y, width, depth):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, 0.01))
        bpy.context.object.scale = (width, depth, 0.05)
        bpy.context.object.data.materials.append(soil)
    rng = np.random.default_rng(1)

    if stages:
        # each crop's four stages side by side, all at one scale
        camera.data.type = 'ORTHO'
        rows = [n for n in RIPE if not n.startswith('Giant')]
        for name in rows:
            row = [place(found[n], (k - 1.5) * 1.0, 0, 0) for k, n in enumerate(('Seeds', name + '_Sprout', name + '_Young', name))]
            tall = found[name].dimensions.z
            camera.data.ortho_scale = 4.2
            look(camera, (0, 0, 0.95), 12, 0.0, 0.10)
            shoot(f'{name}_stages.png', 800, 420)
            for plant in row: bpy.data.objects.remove(plant)
        camera.data.type = 'PERSP'
        # and a field with a column for each crop, seeds in front
        scene.render.film_transparent = False
        bpy.ops.mesh.primitive_plane_add(size=90)
        grass = bpy.context.object
        grass.data.materials.append(flat('Grass', '7F9A3E'))
        soil = flat('Soil', '6B4428')
        bed(0, 0, len(rows) * 1.15 + 0.3, 4.6)
        ground = bpy.context.object
        plants = [place(found[n], (c - (len(rows) - 1) / 2) * 1.15, (k - 1.5) * 1.1) for c, name in enumerate(rows)
                  for k, n in enumerate(('Seeds', name + '_Sprout', name + '_Young', name))]
        camera.data.lens = 50
        look(camera, (0, 0.2, 0.3), 18.5, 0.0, 0.87)
        shoot('Stages.png', 1800, 900)
        for thing in plants + [grass, ground]: bpy.data.objects.remove(thing)
        return

    for crop in crops:
        for other in crops: other.hide_render = other is not crop
        tall, wide = crop.dimensions.z, max(crop.dimensions)
        for view, yaw, pitch in (('front', 0, 0.03), ('left', -math.pi / 2, 0.03), ('above', 0.4, 0.85)):
            look(camera, (0, 0, tall * 0.5), wide * 2.95, yaw, pitch)
            shoot(f'{crop.name[3:]}_{view}.png')

    # a field as the farming camera sees it, one row for each crop, the giants beside it and a post as tall as the farmer
    for crop in crops: crop.hide_render = True
    bpy.ops.mesh.primitive_plane_add(size=90)
    bpy.context.object.data.materials.append(flat('Grass', '7F9A3E'))
    soil = flat('Soil', '6B4428')
    small = [c for c in crops if not c.name.startswith('SM_Giant')]
    giant = [c for c in crops if c.name.startswith('SM_Giant')]
    # low crops in front, tall ones behind
    small.sort(key=lambda c: c.dimensions.z)
    half = (len(small) + 1) // 2
    for index, crop in enumerate(small):
        for k in range(4):
            place(crop, (index % half) * 1.6 - (half - 1) * 0.8 + (k % 2) - 0.5, (index // half) * 3.0 - 3.2 + k // 2)
    bed(0, -2.7, half * 1.6 + 0.8, 2.2)
    bed(0, 0.3, half * 1.6 + 0.8, 2.2)
    bpy.ops.mesh.primitive_cylinder_add(radius=0.2, depth=1.8, location=(-half * 0.8 - 1.3, -1.2, 0.9))
    bpy.context.object.data.materials.append(flat('Farmer', 'C0602C'))
    for index, crop in enumerate(giant):
        x = index * 3.6 - (len(giant) - 1) * 1.8
        bed(x, 4.2, 3.1, 3.1)
        place(crop, x, 4.2)
    camera.data.lens = 50
    look(camera, (0, 0.6, 0.3), 20, 0.0, 0.87)
    shoot('Field.png', 1800, 1300)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    out_dir = arguments[0]
    names = [a for a in arguments[1:] if not a.startswith('--')]
    if not names: names = list(CROPS) + [f'{n}_{stage}' for n in YOUNG for stage in ('Sprout', 'Young')]
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    built = {name: build(name, out_dir) for name in names}
    crops = [versions[0] for versions in built.values()]
    for versions in built.values():
        for lod in versions[1:]: lod.hide_render = True
    if '--lods' not in arguments: bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, 'Crops.blend'))
    if '--lods' in arguments: render_lods(built, out_dir)
    elif '--render' in arguments or '--stages' in arguments: render(crops, out_dir, '--stages' in arguments)


main()
