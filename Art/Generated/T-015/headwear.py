"""Fitted socket-space accessories for the three handoff characters."""

import math

import bmesh
import bpy
from mathutils import Matrix, Vector

import make_straw_hat

TAU = math.tau
STEPS = 64


def paint(name, rgb):
    def linear(channel):
        v = channel / 255
        return v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4
    return make_straw_hat.material(name, tuple(linear(channel) for channel in rgb))


def smooth(t):
    t = min(1., max(0., t))
    return t * t * (3 - 2 * t)


class Geometry:
    def __init__(self):
        self.vertices = []
        self.faces = []
        self.slots = []

    def face(self, vertices, material):
        self.faces.append(vertices)
        self.slots.append(material)

    def skin(self, rows, material, *, closed=False, capped=False):
        """Join closed cross-sections, optionally wrapping the sweep or capping its ends."""
        start = len(self.vertices)
        self.vertices.extend(p for row in rows for p in row)
        count = len(rows[0])
        for i in range(len(rows) if closed else len(rows) - 1):
            a = start + i * count
            b = start + ((i + 1) % len(rows)) * count
            for j in range(count):
                k = (j + 1) % count
                self.face((a + j, a + k, b + k, b + j), material)
        if capped:
            self.face(tuple(range(start + count - 1, start - 1, -1)), material)
            end = start + (len(rows) - 1) * count
            self.face(tuple(range(end, end + count)), material)

    def tube(self, path, thickness, material, *, sides=8, closed=False, guide=(0, 0, 1)):
        rows = []
        for i, point in enumerate(path):
            previous = path[(i - 1) % len(path)] if closed or i else point
            following = path[(i + 1) % len(path)] if closed or i + 1 < len(path) else point
            tangent = (Vector(following) - Vector(previous)).normalized()
            a = tangent.cross(Vector(guide)).normalized()
            b = tangent.cross(a)
            radius, depth = thickness[i]
            rows.append([Vector(point) + a * (radius * math.cos(angle)) + b * (depth * math.sin(angle))
                         for angle in (TAU * j / sides for j in range(sides))])
        self.skin(rows, material, closed=closed, capped=not closed)

    def object(self, name, materials):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.vertices, [], self.faces)
        for material in materials:
            mesh.materials.append(material)
        for poly, slot in zip(mesh.polygons, self.slots):
            poly.material_index = slot
            poly.use_smooth = True
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        return obj


def angles(count=STEPS):
    return [TAU * i / count for i in range(count)]


def radial(a, rx, ry, z):
    return (rx * math.cos(a), ry * math.sin(a), z)


def folded_knot(mesh, back, z, width, length, material):
    points = [(0, back, z + width * t) for t in (0.50, .40, 0, -.40, -.50)]
    sizes = [(width * v, width * v * .72) for v in (.18, .38, .44, .38, .18)]
    mesh.tube(points, sizes, material, sides=10, guide=(0, 1, 0))
    for sign in (-1, 1):
        centres = [(sign * width * x, back + length * y, z - length * dz)
                   for x, y, dz in ((.10, -.01, .04), (.48, .07, .27), (.76, .13, .57),
                                    (.92, .17, .85), (.95, .15, 1.0))]
        profile = [(width * v, width * v * .38) for v in (.22, .42, .48, .29, .025)]
        mesh.tube(centres, profile, material, sides=10, guide=(0, 1, 0))


def fit_headband(head, frame):
    mesh = Geometry()
    outline = [Vector((math.cos(a), math.sin(a), 0)) for a in angles()]
    inverse = frame.inverted()
    steps = (-1., -.92, -.73, -.39, 0., .39, .73, .92, 1.)

    def stripe(a):
        across = math.sin(a)
        return (1.39 - .83 * across + .16 * math.cos(2 * a), 5.22 - .52 * across)

    def smooth_ring(row, passes):
        for _ in range(passes):
            row = [(row[i - 1] + 2 * r + row[(i + 1) % STEPS]) * .25
                   for i, r in enumerate(row)]
        return row

    contact = []
    for t in steps:
        radius = []
        for a, direction in zip(angles(), outline):
            centre, half = stripe(a)
            start = frame @ (65 * direction + Vector((0, 0, centre + half * t)))
            hit, point, _, _ = head.ray_cast(start, -(frame.to_3x3() @ direction))
            radius.append((inverse @ point).dot(direction) if hit else 13.)
        contact.append(smooth_ring(radius, 8))

    # Shape the cloth against the forehead and bridge the deepest grooves in
    # the hair. The upper and lower edges both curl back into the head.
    offsets = (.07, .27, .61, .72, .68, .82, .80, .54, .25)
    rows = []
    for k, t in enumerate(steps):
        ring = []
        for i, (a, direction) in enumerate(zip(angles(), outline)):
            centre, half = stripe(a)
            r = contact[k][i]
            average = sum(contact[j][i] for j in range(max(0, k - 2), min(len(steps), k + 3)))
            average /= min(len(steps), k + 3) - max(0, k - 2)
            r = .59 * r + .41 * average - .55 * smooth(-math.sin(a))
            ring.append(Vector((direction.x * r, direction.y * r, centre + half * t)))
        rows.append(ring)
    outer = [[p + d * (offset + .29 * smooth((t - .65) / .35) * smooth(d.y))
              for p, d in zip(row, outline)] for row, offset, t in zip(rows, offsets, steps)]
    inside = [[p - d * 1.15 for p, d in zip(row, outline)] for row in reversed(rows[::2])]
    mesh.skin(outer + inside, 0, closed=True)
    station = outer[4][STEPS // 4]
    folded_knot(mesh, station.y + .72, .12, 6.5, 12.3, 0)

    def press(p):
        a = math.atan2(p.y, p.x) % TAU
        centre, half = stripe(a)
        t = (p.z - centre) / half
        reach = 1 - smooth((t - 1.025) / .175) if t > 0 else 1 - smooth((-t - .995) / .16)
        if reach <= 0.:
            return p
        t = min(1., max(-1., t))
        i = int(a / TAU * STEPS)
        blend = a / TAU * STEPS - i
        k = next((k for k in range(len(steps) - 1) if t <= steps[k + 1]), len(steps) - 2)
        u = smooth((t - steps[k]) / (steps[k + 1] - steps[k]))
        radius = (rows[k][i].lerp(rows[k][(i + 1) % STEPS], blend).xy.length * (1 - u)
                  + rows[k + 1][i].lerp(rows[k + 1][(i + 1) % STEPS], blend).xy.length * u)
        r = p.xy.length
        clearance = .54 + .23 * smooth((t - .64) / .36)
        if r > radius - clearance:
            push = (r - radius + clearance) * reach
            return Vector((p.x * (1 - push / r), p.y * (1 - push / r), p.z))
        return p

    hat = mesh.object("SM_Carpenter_Hat", [paint("M_Headband_Cloth", (221, 175, 113))])
    return hat, press


def fit_scarf(scale):
    mesh = Geometry()
    rx, ry, height = .333 * scale, .357 * scale, .349 * scale
    outline = angles(64)

    def edge(a):
        return .45 - 1.65 * math.sin(a) + .43 * math.cos(2 * a)

    def folds(t, a):
        # The folds gather from the crown and side panels towards the rear tie.
        back = (a - math.pi / 2 + math.pi) % TAU - math.pi
        pinch = smooth((t - .11) / .51)
        taper = 1 - .40 * smooth((t - .87) / .13)
        ridge = 0.
        for start, amplitude in ((.43, 2.4), (.91, 1.95), (1.52, 1.40)):
            path = start * (1.65 - 1.42 * smooth((t - .23) / .77))
            gap = (abs(back) - path) / (.21 + .085 * (1 - t))
            ridge += amplitude * (1 - 1.75 * gap * gap) * math.exp(-gap * gap)
        return pinch * taper * ridge + .37 * t * t * math.cos(3 * a + .46)

    def profile(t, a, inset=0):
        s = math.sin(math.pi / 2 * t) ** .86
        c = max(0., math.cos(math.pi / 2 * t)) ** .93
        fold = folds(t, a)
        return radial(a, (rx + fold - inset) * s, (ry + fold - inset) * s,
                      (height - inset) * c + edge(a) * s * s)

    samples = [i / 19 for i in range(1, 20)]
    outer = [[profile(t, a) for a in outline] for t in samples]
    inner = [[profile(t, a, 1.2) for a in outline] for t in reversed(samples[::2])]
    mesh.skin(outer + inner, 0, capped=True)

    def band_width(a):
        return 2.7 + 1.32 * (1 - math.sin(a))

    # A turned edge, with the upper return nestled into the crown and the lower
    # edge rolled inward. Vary the fold height gently as it approaches the tie.
    rows = []
    for level, offset in ((-.42, -.85), (-.39, .00), (-.32, .91), (-.12, 1.38),
                          (.24, 1.27), (.64, .79), (.87, .09), (.81, -.76)):
        ring = []
        for a in outline:
            rim = Vector(radial(a, rx, ry, edge(a)))
            rim.x += math.cos(a) * offset
            rim.y += math.sin(a) * offset
            rim.z += band_width(a) * level + .14 * math.sin(3 * a)
            ring.append(rim)
        rows.append(ring)
    mesh.skin(rows, 1, closed=True)
    back, z = ry + .58, edge(math.pi / 2) - .40
    # Three overlapped rolls read as a gathered, round cloth knot.
    for x, lift, width in ((-2.95, -.27, 3.85), (2.95, -.33, 3.85), (0., .16, 4.20)):
        centres = [(x + .29 * t, back + 1.8 - .90 * abs(t), z + lift + 6.2 * t)
                   for t in (-1., -.85, -.48, 0., .48, .85, 1.)]
        sizes = [(width * v, width * v * .83) for v in (.23, .62, .94, 1., .94, .62, .23)]
        mesh.tube(centres, sizes, 1, sides=12, guide=(0, 1, 0))
    for sign, length in ((-1, 21.0), (1, 19.4)):
        centres = [(sign * 1.22 * x, back + 1.35 * y + .6, z - length * t)
                   for t, x, y in ((.10, 1.0, .45), (.24, 2.54, 1.44), (.40, 4.30, 2.11),
                                   (.58, 5.79, 2.38), (.75, 6.72, 2.08), (.90, 7.30, 1.36),
                                   (1., 7.68, .68))]
        sizes = [(1.48 * w, 1.22 * d) for w, d in ((1.10, .58), (2.57, .86), (3.69, 1.09), (3.82, .93),
                                    (2.80, .73), (1.36, .40), (.10, .10))]
        mesh.tube(centres, sizes, 0, sides=12, guide=(0, 1, 0))

    def press(p):
        a = math.atan2(p.y / ry, p.x / rx)
        lip = edge(a) - .40 * band_width(a)
        if p.z < lip - .55:
            return p
        r = math.hypot(p.x / (rx - 2.4), p.y / (ry - 2.4))
        h = max(0., p.z - lip) / (height - lip - 1.5)
        extent = (r ** 2.08 + h ** 2.08) ** (1 / 2.08)
        if extent > 1:
            t = smooth((p.z - lip + .55) / .67)
            shrink = 1 - t * (1 - 1 / extent)
            return Vector((p.x * shrink, p.y * shrink, lip + (p.z - lip) * shrink))
        return p

    hat = mesh.object("SM_Fisher_Hat", [paint("M_Scarf_Cloth", (116, 144, 151)),
                                       paint("M_Scarf_Binding", (107, 136, 146))])
    return hat, press


def fit_straw(radius):
    crown_radius, height = .63, .63
    crown = make_straw_hat.dome(crown_radius, height)
    brim = make_straw_hat.brim(crown_radius, .96, 0, -.085)
    roll = make_straw_hat.roll(.96, -.115, .034, steps=8)
    underside = make_straw_hat.brim(.59, .96, -.047, -.149)[::-1]
    lining = [(r, z - .047) for r, z in make_straw_hat.dome(.59, .57)[::-1]]
    profile = make_straw_hat.Profile(crown + brim[1:] + roll + underside[1:] + lining[1:])
    bm = bmesh.new()
    make_straw_hat.shell(bm, profile, radius, segments=40)
    crown_profile = make_straw_hat.Profile(crown)
    raised = [tuple(point + .012 * crown_profile.at(distance)[1])
              for point, distance in zip(crown_profile.points, crown_profile.length)]
    make_straw_hat.tiles(bm, make_straw_hat.Profile(raised), radius,
                        row_height=.125, tile_length=.207, nv=1)
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    weave = bpy.data.meshes.new("Straw crown and brim")
    bm.to_mesh(weave)
    bm.free()
    mesh = Geometry()
    mesh.vertices = [v.co.copy() for v in weave.vertices]
    for poly in weave.polygons:
        mesh.face(tuple(poly.vertices), poly.material_index)
    bpy.data.meshes.remove(weave)
    roll_radius = .776 * radius
    path = [radial(a, roll_radius, roll_radius, .078 * radius + .26 * math.cos(6 * a))
            for a in angles(48)]
    mesh.tube(path, [(radius * .072, radius * .092)] * len(path), 4, closed=True, sides=9)
    for a in (-.43, math.pi + .43):
        strap = [radial(a, (.766 + .079 * math.cos(t)) * radius,
                        (.766 + .079 * math.cos(t)) * radius, (.064 + .115 * math.sin(t)) * radius)
                 for t in (-1.6, -1.1, -.6, 0, .6, 1.1, 1.6)]
        mesh.tube(strap, [(radius * .018, radius * .034)] * len(strap), 5, sides=8,
                  guide=(-math.sin(a), math.cos(a), 0))

    def press(p):
        r = math.hypot(p.x, p.y)
        inner = radius * .566
        if -.26 * radius < p.z < -.02 * radius and inner < r < .98 * radius:
            t = smooth((r - inner) / (.10 * radius))
            ceiling = radius * (-.057 - .10 * ((r / radius - .60) / .40) ** 2)
            if p.z > ceiling:
                return Vector((p.x, p.y, p.z + t * (ceiling - p.z)))
        if p.z < -.02 * radius:
            return p
        h = max(0, p.z) / (radius * .562)
        extent = ((r / inner) ** 2.35 + h ** 2.35) ** (1 / 2.35)
        if extent > 1:
            return Vector((p.x / extent, p.y / extent, p.z / extent if p.z > 0 else p.z))
        return p

    colours = [(213, 158, 85), (248, 194, 109), (238, 181, 94), (252, 205, 124),
               (246, 225, 194), (198, 142, 78)]
    materials = [paint(f"M_Beekeeper_{name}", rgb) for name, rgb in
                 zip(("WeaveShade", "WeaveGold", "WeaveOchre", "WeaveHoney", "Veil", "Strap"), colours)]
    return mesh.object("SM_Beekeeper_Hat", materials), press


def glasses(head, frame):
    mesh = Geometry()
    eye_vertices = {i for face in head.data.polygons
                    if head.data.materials[face.material_index].name.endswith("_Eye") for i in face.vertices}
    centres = []
    for sign in (-1, 1):
        points = [head.data.vertices[i].co for i in eye_vertices if head.data.vertices[i].co.x * sign > 0]
        centres.append(sum(points, Vector()) / len(points))
    depth = min(p.y for p in centres) - 1.40
    mid = sum(p.x for p in centres) / 2
    z = sum(p.z for p in centres) / 2 - .25
    half_width = abs(centres[1].x - centres[0].x) / 2
    lens = min(half_width - .72, 4.35)
    for sign in (-1, 1):
        x = mid + sign * half_width
        path = [(x + lens * math.cos(a), depth + .11 * sign * lens * math.cos(a), z + lens * math.sin(a))
                for a in angles(20)]
        mesh.tube(path, [(.27, .33)] * 20, 0, sides=6, closed=True, guide=(0, 1, 0))
        edge = x + sign * lens
        temple = [(edge, depth + .11 * lens, z), (edge + sign * .85, depth + 1, z + .04),
                  (edge + sign * 2.3, depth + 6.0, z),
                  (edge + sign * 3.1, depth + 12.5, z - .45)]
        mesh.tube(temple, [(.24, .29)] * len(temple), 0, sides=6)
    gap = half_width - lens
    bridge = [(mid + gap * t, depth - .1, z + .25 + .96 * (1 - t * t)) for t in (-1, -.5, 0, .5, 1)]
    mesh.tube(bridge, [(.26, .29)] * len(bridge), 0, sides=6, guide=(0, 1, 0))
    obj = mesh.object("SM_Beekeeper_Glasses", [paint("M_Beekeeper_Brass", (143, 100, 58))])
    obj.data.transform(frame.inverted())
    return obj


def build(name, head, scale, seat, pitch, radius, arm):
    high = [v.co for v in head.data.vertices if v.co.z > seat + .10 * scale]
    x = (min(v.x for v in high) + max(v.x for v in high)) / 2
    y = (min(v.y for v in high) + max(v.y for v in high)) / 2
    frame = Matrix.Translation((x, y, seat)) @ Matrix.Rotation(math.radians(-pitch), 4, "X")
    if name == "Carpenter":
        hat, press = fit_headband(head, frame)
    elif name == "Fisher":
        hat, press = fit_scarf(scale)
    else:
        hat, press = fit_straw(radius)
    head.shape_key_add(name="Basis")
    key = head.shape_key_add(name="UnderHat")
    inverse = frame.inverted()
    pressed = 0
    for v in head.data.vertices:
        point = inverse @ v.co
        new = press(point)
        if (new - point).length_squared > 1e-8:
            key.data[v.index].co = frame @ new
            pressed += 1
    print(f"HAT {name}: {pressed} vertices pressed")
    accessories = [hat] + ([glasses(head, frame)] if name == "Beekeeper" else [])
    for obj in accessories:
        obj.parent = arm
        obj.parent_type = "BONE"
        obj.parent_bone = "head"
        bpy.context.view_layer.update()
        obj.matrix_world = frame
    return accessories, frame
