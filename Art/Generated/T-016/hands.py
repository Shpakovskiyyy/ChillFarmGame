"""Fit a continuous five-digit hand surface to each preserved forearm."""

from dataclasses import dataclass
from math import atan2, cos, pi, sin

import bmesh
import bpy
from mathutils import Vector
from mathutils.geometry import barycentric_transform
import numpy as np


@dataclass(frozen=True)
class Fit:
    scale: float
    width: float = 1.0
    depth: float = 1.0
    cut: float = -0.75
    turn: float = 0.045
    palm_shift: float = 0.4
    palm_tint: float = 0.0


FITS = {
    "YoungFarmer": Fit(1.00, 0.94),
    "GirlFarmer": Fit(1.01, 1.00, 1.05, -0.9),
    "BeardedFarmer": Fit(1.17, 1.07, 1.22, -0.7, 0.075, 0.9),
    "Fisher": Fit(1.03, 1.02, 1.02, -0.55, 0.125, 0.9),
    "Beekeeper": Fit(1.06, 1.00, 1.04, -1.7, 0.085, 0.85, 0.92),
    "Carpenter": Fit(1.17, 1.01, 0.99, -0.85, 0.095, 0.65),
}

# Cross-palm, wrist-to-tips, palmar depth. Each row is a centreline control
# point and its radius. The varying aspect ratio gives soft, flattened pads.
DIGITS = {
    "index": ((3.62, 6.9, 0.0, 1.62), (4.29, 10.1, -0.1, 1.49),
              (4.60, 14.2, 0.15, 1.37), (4.88, 16.7, 0.83, 1.18)),
    "middle": ((0.95, 7.4, -0.15, 1.66), (1.03, 10.55, -0.25, 1.51),
               (1.28, 15.0, 0.00, 1.43), (1.43, 17.65, 0.85, 1.24)),
    "ring": ((-1.61, 7.1, -0.24, 1.58), (-1.99, 10.15, -0.32, 1.38),
             (-2.03, 14.45, 0.03, 1.32), (-2.14, 16.50, 0.82, 1.13)),
    "pinky": ((-3.95, 6.65, -0.39, 1.38), (-4.72, 9.65, -0.32, 1.16),
               (-5.03, 12.63, 0.15, 1.08), (-5.19, 14.35, 0.75, 0.98)),
    "thumb": ((2.70, 3.75, 0.54, 2.0), (4.57, 4.77, 1.26, 1.91),
              (6.59, 5.85, 1.84, 1.63), (8.18, 7.10, 2.37, 1.29)),
}

PALM_JOIN = 3.75


def smoothstep(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def smooth_union(left, right, radius):
    h = np.clip(radius - np.abs(left - right), 0.0, None) / radius
    return np.minimum(left, right) - radius * h * h * 0.25


def ellipsoid(points, centre, radii):
    offsets = points - centre
    a = np.linalg.norm(offsets / radii, axis=-1)
    b = np.linalg.norm(offsets / np.square(radii), axis=-1)
    return a * (a - 1.0) / np.maximum(b, 1e-8)


def digit_field(points, controls, aspect):
    """Interpolate the taper and centreline, then sweep round cross sections."""
    controls = np.array(controls, dtype=np.float32)
    points = points.copy()
    points[..., 2] /= aspect
    controls[:, 2] /= aspect
    samples = [controls[0]]
    for i, (start, end) in enumerate(zip(controls, controls[1:])):
        before = controls[max(0, i - 1)]
        after = controls[min(len(controls) - 1, i + 2)]
        for t in (0.25, 0.5, 0.75, 1.0):
            samples.append(start + 0.5 * t * ((end - before) + t * (
                2 * before - 5 * start + 4 * end - after
                + t * (-before + 3 * start - 3 * end + after))))
    field = np.full(points.shape[:-1], np.inf, dtype=np.float32)
    for start, end in zip(samples, samples[1:]):
        offset = points - start[:3]
        segment = end[:3] - start[:3]
        t = np.clip(np.sum(offset * segment, axis=-1) / np.dot(segment, segment), 0.0, 1.0)
        distance = np.linalg.norm(offset - t[..., None] * segment, axis=-1)
        np.minimum(field, distance - (start[3] + t * (end[3] - start[3])), out=field)
    return field


def hand_field(points):
    x, y, _ = np.moveaxis(points, -1, 0)
    palm = ellipsoid(points, (-0.20, 4.82, -0.19), (5.42, 5.54, 3.17))
    pad = ellipsoid(points, (2.12, 4.92, 0.86), (3.02, 3.44, 2.61))
    palm = smooth_union(palm, pad, 0.9)
    for name in ("index", "middle", "ring", "pinky"):
        digit = digit_field(points, DIGITS[name], 0.91)
        blend = 0.04 + 1.51 * (1.0 - smoothstep((y - 7.35) / 3.10))
        palm = smooth_union(palm, digit, blend)
    thumb = digit_field(points, DIGITS["thumb"], 0.94)
    blend = 0.035 + 0.94 * (1.0 - smoothstep((x - 4.25) / 2.80))
    return smooth_union(palm, thumb, blend)


def field_gradient(points):
    return np.array([(hand_field(points + axis) - hand_field(points - axis)) / 0.05
                     for axis in np.identity(3) * 0.025]).T


def surface_nets(field, start, step):
    """One vertex per crossed grid cell, averaged from its edge intersections."""
    shape = np.array(field.shape) - 1
    corners = np.array([(x, y, z) for x in range(2) for y in range(2) for z in range(2)])
    slices = tuple(tuple(slice(i, i + n) for i, n in zip(corner, shape)) for corner in corners)
    signs = np.stack([field[region] < 0 for region in slices])
    cells = np.argwhere(signs.any(axis=0) & ~signs.all(axis=0))
    values = np.stack([field[tuple((cells + c).T)] for c in corners], axis=1)
    total = np.zeros_like(cells, dtype=float)
    count = np.zeros(len(cells))
    for i, a in enumerate(corners):
        for axis in np.flatnonzero(a == 0):
            b = a.copy()
            b[axis] = 1
            j = i + (4 >> axis)
            mask = (values[:, i] < 0) != (values[:, j] < 0)
            t = values[mask, i] / (values[mask, i] - values[mask, j])
            total[mask] += a + t[:, None] * (b - a)
            count[mask] += 1
    vertices = (cells + total / count[:, None]) * step + start
    ids = np.full(shape, -1, dtype=int)
    ids[tuple(cells.T)] = np.arange(len(cells))
    faces = []
    for axis in range(3):
        a = (axis + 1) % 3
        b = (axis + 2) % 3
        head = [slice(1, -1)] * 3
        tail = head.copy()
        head[axis] = slice(None, -1)
        tail[axis] = slice(1, None)
        inside = field[tuple(head)] < 0
        edges = np.argwhere(inside != (field[tuple(tail)] < 0))
        flips = inside[tuple(edges.T)]
        edges[:, [a, b]] += 1
        cycle = []
        for du, dv in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
            cells_for_corner = edges.copy()
            cells_for_corner[:, a] += du
            cells_for_corner[:, b] += dv
            cycle.append(ids[tuple(cells_for_corner.T)])
        quads = np.stack(cycle, axis=1)
        assert (quads >= 0).all(), "Surface crosses the sampling bounds"
        quads[~flips] = quads[~flips, ::-1]
        faces.extend(quads.tolist())
    return vertices.tolist(), faces


def template_mesh():
    step = 0.19
    start = np.array((-7.45, -1.55, -4.55))
    shape = tuple(np.ceil((np.array((10.2, 19.55, 4.6)) - start) / step).astype(int))
    grid = np.moveaxis(np.indices(shape, dtype=np.float32), 0, -1) * step + start.astype(np.float32)
    vertices, faces = surface_nets(hand_field(grid), start, step)
    mesh = bpy.data.meshes.new("Hand surface")
    mesh.from_pydata(vertices, [], faces)
    obj = bpy.data.objects.new("Hand surface", mesh)
    bpy.context.collection.objects.link(obj)
    try:
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        reduce = obj.modifiers.new("Reduce hand triangles", "DECIMATE")
        # The cap below the weld plane is discarded after decimation.
        reduce.ratio = min(1.0, 2225 / (2 * len(faces)))
        reduce.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=reduce.name)
        bm = bmesh.new()
        evaluated = obj.data
        bm.from_mesh(evaluated)
    finally:
        bpy.data.objects.remove(obj, do_unlink=True)
    if evaluated != mesh and not evaluated.users:
        bpy.data.meshes.remove(evaluated)
    if not mesh.users:
        bpy.data.meshes.remove(mesh)
    bmesh.ops.bisect_plane(
        bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
        dist=1e-5, plane_co=(0, PALM_JOIN, 0), plane_no=(0, 1, 0), clear_inner=True,
    )
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) != 3])
    ring = ordered_loop([e for e in bm.edges if e.is_boundary])
    assert all(abs(v.co.y - PALM_JOIN) < 0.001 for v in ring)
    return bm, ring


def ordered_loop(edges):
    neighbours = {}
    for edge in edges:
        a, b = edge.verts
        neighbours.setdefault(a, []).append(b)
        neighbours.setdefault(b, []).append(a)
    assert neighbours and all(len(row) == 2 for row in neighbours.values()), "Wrist is not a simple loop"
    first = next(iter(neighbours))
    ring = [first]
    previous, current = first, neighbours[first][0]
    while current != first:
        ring.append(current)
        previous, current = current, next(v for v in neighbours[current] if v != previous)
    assert len(ring) == len(neighbours), "More than one wrist loop"
    return ring


class Wrist:
    def __init__(self, arm, torso, side, fit):
        matrix = torso.matrix_world.inverted() @ arm.matrix_world
        hand = arm.data.bones[f"hand_{side}"]
        elbow = matrix @ arm.data.bones[f"lowerarm_{side}"].head_local
        wrist = matrix @ hand.head_local
        self.along = (wrist - elbow).normalized()
        front = Vector((0, -1, 0))
        self.front = (front - self.along * front.dot(self.along)).normalized()
        self.across = self.along.cross(self.front).normalized()
        if self.across.x * wrist.x < 0:
            self.across.negate()
        self.origin = wrist + self.along * fit.cut
        self.centre = self.origin.copy()
        self.fit = fit
        self.side = side
        self.hand = hand
        self.depth_extra = 0.0

    def anchor(self, ring):
        length = sum((v - ring[i - 1]).length for i, v in enumerate(ring))
        self.centre = sum(((v + ring[i - 1]) * ((v - ring[i - 1]).length / (2 * length))
                           for i, v in enumerate(ring)), Vector())
        z = [(v - self.centre).dot(self.front) for v in ring]
        half_depth = (max(z) - min(z)) / (2 * self.fit.scale)
        # Taper full wrists over the palm rather than pinching them down to
        # the template depth over only the first few centimetres.
        self.depth_extra = float(np.clip((half_depth / 3.18 - self.fit.depth) * 0.69, -0.12, 0.48))

    def depth_at(self, y):
        ramp = smoothstep(y / PALM_JOIN) * (1.0 - smoothstep((y - PALM_JOIN) / 4.65))
        return self.fit.depth + self.depth_extra * ramp

    def xyz(self, point):
        point = point - self.centre
        x = point.dot(self.across)
        y = point.dot(self.along)
        z = point.dot(self.front)
        shift = float(smoothstep(y / (PALM_JOIN * self.fit.scale)))
        return Vector(((x - shift * y * self.fit.turn) / (self.fit.scale * self.fit.width),
                       y / self.fit.scale,
                       (z - shift * self.fit.palm_shift) / (self.fit.scale * self.depth_at(y / self.fit.scale))))

    def point(self, x, y, z):
        fit = self.fit
        shift = float(smoothstep(y / PALM_JOIN))
        return (self.centre + self.along * (y * fit.scale)
                + self.across * (fit.scale * (x * fit.width + shift * y * fit.turn))
                + self.front * (z * fit.scale * self.depth_at(y) + shift * fit.palm_shift))

    def normal(self, y, z, gradient):
        n_x, n_y, n_z = gradient
        n_x /= self.fit.width
        n_z /= self.depth_at(y)
        depth_slope = (self.depth_at(y + 0.001) - self.depth_at(y - 0.001)) / 0.002
        return (self.across * n_x + self.front * n_z
                + self.along * (n_y - self.fit.turn * n_x - z * depth_slope * n_z)).normalized()


def cut_wrist(bm, wrist):
    """Split only the ring of polygons intersecting this forearm."""
    distance = {v: (v.co - wrist.origin).dot(wrist.along) for v in bm.verts}
    crossed = {edge for edge in bm.edges if distance[edge.verts[0]] * distance[edge.verts[1]] < 0}
    near = min(crossed, key=lambda e: ((e.verts[0].co + e.verts[1].co) * 0.5 - wrist.origin).length_squared)
    pending = list(near.link_faces)
    faces = set(pending)
    while pending:
        face = pending.pop()
        for edge in face.edges:
            if edge in crossed:
                for other in edge.link_faces:
                    if other not in faces:
                        faces.add(other)
                        pending.append(other)
    geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges})
    cut = bmesh.ops.bisect_plane(
        bm, geom=geom + list(faces), dist=1e-6, plane_co=wrist.origin, plane_no=wrist.along,
    )["geom_cut"]
    edge_set = {e for e in cut if isinstance(e, bmesh.types.BMEdge)}
    ring = ordered_loop(edge_set)
    wrist.anchor([v.co for v in ring])
    remove = {f for e in edge_set for f in e.link_faces
              if (f.calc_center_median() - wrist.origin).dot(wrist.along) > 0}
    pending = list(remove)
    while pending:
        for edge in pending.pop().edges:
            if edge not in edge_set:
                for other in edge.link_faces:
                    if other not in remove:
                        pending.append(other)
                        remove.add(other)
    assert remove and all((v.co - wrist.origin).length < 31 for face in remove for v in face.verts)
    assert all(sum(f in remove for f in e.link_faces) == 1 for e in edge_set)
    bmesh.ops.delete(bm, geom=list(remove), context="FACES")
    assert all(e.is_boundary for e in edge_set)
    bmesh.ops.triangulate(bm, faces=list({f for e in edge_set for f in e.link_faces if len(f.verts) > 3}))
    return ring


def ring_angles(ring, wrist):
    # A monotonic arc-length map retains the exact cut contour, including short
    # edges around scan triangles, while pairing it with the smoother palm.
    angles = [atan2(wrist.xyz(v.co).z, wrist.xyz(v.co).x) for v in ring]
    delta = (angles[1] - angles[0] + pi) % (2 * pi) - pi
    if delta < 0:
        ring = list(reversed(ring))
        angles.reverse()
    first = min(range(len(ring)), key=lambda i: (angles[i] + 2 * pi) % (2 * pi))
    ring = ring[first:] + ring[:first]
    angles = np.unwrap([atan2(wrist.xyz(v.co).z, wrist.xyz(v.co).x) for v in ring])
    lengths = np.array([(v.co - ring[i - 1].co).length for i, v in enumerate(ring)])
    travelled = np.r_[0, np.cumsum(lengths[1:])] * (2 * pi / lengths.sum())
    # The cut is star-shaped for these wrists. Blend a little arc length into
    # the angles to regularize tiny or locally reversed radial steps.
    angles = 0.86 * angles + 0.14 * (travelled + angles[0])
    angles = np.maximum.accumulate(angles - np.arange(len(ring)) * 1e-6) + np.arange(len(ring)) * 1e-6
    return ring, angles


def periodic(values, angles, query):
    samples = np.asarray(values)
    return np.stack([np.interp(query, angles, channel, period=2 * pi) for channel in samples.T], axis=-1)


def interpolate(a, b, t):
    return a * (1 - t) + b * t


def source_image(material, cache):
    if material not in cache:
        node = next(n for n in material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image)
        image = node.image
        width, height = image.size
        pixels = np.empty(width * height * 4, dtype=np.float32)
        image.pixels.foreach_get(pixels)
        cache[material] = pixels.reshape(height, width, 4)
    return cache[material]


def sample_texture(pixels, uv):
    height, width = pixels.shape[:2]
    x, y = np.array(uv) * (width, height) - 0.5
    i, j = int(np.floor(x)), int(np.floor(y))
    return interpolate(interpolate(pixels[j % height, i % width, :3], pixels[j % height, (i + 1) % width, :3], x - i),
                       interpolate(pixels[(j + 1) % height, i % width, :3], pixels[(j + 1) % height, (i + 1) % width, :3], x - i), y - j)


def clean_palm_color(bm, torso, wrist, uv_layer, cache):
    colors = []
    for face in bm.faces:
        relative = face.calc_center_median() - wrist.origin
        if not (4.8 < relative.dot(wrist.along) < 9.0
                and abs(relative.dot(wrist.across)) < 3.25
                and abs(relative.dot(wrist.front)) < 12.0):
            continue
        material = torso.data.materials[face.material_index]
        uv = sum((loop[uv_layer].uv for loop in face.loops), Vector((0, 0))) / len(face.loops)
        colors.append(sample_texture(source_image(material, cache), uv))
    assert colors, "No skin samples found away from the cuff shadow"
    return np.median(colors, axis=0)


def skin_material(torso, wrist, ring, angles, uv_layer, cache, palm_color):
    colors = []
    for v in ring:
        samples = [sample_texture(source_image(torso.data.materials[loop.face.material_index], cache),
                                  loop[uv_layer].uv) for loop in v.link_loops]
        colors.append(np.median(samples, axis=0))
    width, height = 256, 64
    u = (np.arange(width) + 0.5) * (2 * pi / width)
    profile = periodic(colors, angles, u)
    base = np.median(profile, axis=0)
    # Keep the circumferential lighting of the source atlas where the two
    # surfaces meet and gradually reduce it across the palm and digits.
    low, high = np.quantile(profile, (0.015, 0.985), axis=0)
    profile = np.clip(profile, low, high)
    p = (np.arange(height) + 0.5) / height
    palm_base = interpolate(base, palm_color, wrist.fit.palm_tint) if palm_color is not None else base
    if wrist.fit.palm_tint:
        # A nearby cuff casts orange scan shadows into the first skin ring.
        # Keep that colour at the join and soften its angular texture over
        # the narrow strip leading into the clean palm.
        blurred = sum(np.roll(profile, offset, axis=0) for offset in range(-10, 11)) / 21
        profile_ramp = interpolate(profile[None, :, :], blurred[None, :, :],
                                   smoothstep(p / 0.26)[:, None, None])
    else:
        profile_ramp = profile[None, :, :]
    palm_profile = palm_base + (profile - base) * 0.20
    fade = smoothstep(p / 0.84)
    rgb = interpolate(profile_ramp, palm_profile[None, :, :], fade[:, None, None])
    rgb *= (1.0 + 0.027 * smoothstep((p - 0.45) / 0.55))[:, None, None]
    pixels = np.ones((height, width, 4), dtype=np.float32)
    pixels[..., :3] = np.clip(rgb, 0.0, 1.0)
    name = f"M_{torso.name.removeprefix('SK_').removesuffix('_Torso')}_Skin_{wrist.side.upper()}"
    image = bpy.data.images.new(name + "_BaseColor.png", width, height, alpha=False)
    image.colorspace_settings.name = "sRGB"
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    image.pack()
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    material.diffuse_color = (*base, 1.0)
    nodes = material.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = 0.68
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.location = (-320, 220)
    nodes.active = tex
    material.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    torso.data.materials.append(material)
    return len(torso.data.materials) - 1


def zipper(bm, first, first_angles, second, second_angles):
    """Triangulate a strip between ordered loops with unequal vertex counts."""
    second_start = min(range(len(second)), key=lambda j: abs(
        (second_angles[j] - first_angles[0] + pi) % (2 * pi) - pi))
    second = second[second_start:] + second[:second_start]
    second_angles = np.unwrap(np.r_[second_angles[second_start:], second_angles[:second_start]])
    second_angles += round((first_angles[0] - second_angles[0]) / (2 * pi)) * 2 * pi
    a = np.r_[first_angles, first_angles[0] + 2 * pi]
    b = np.r_[second_angles, second_angles[0] + 2 * pi]
    i, j = 0, 0
    made = []
    while i < len(first) or j < len(second):
        v = first[i % len(first)]
        w = second[j % len(second)]
        if j == len(second) or (i < len(first) and a[i + 1] <= b[j + 1]):
            made.append(bm.faces.new((v, first[(i + 1) % len(first)], w)))
            i += 1
        else:
            made.append(bm.faces.new((v, second[(j + 1) % len(second)], w)))
            j += 1
    return made


def original_normals(mesh):
    return [(tuple(mesh.vertices[i].co.copy() for i in p.vertices),
             tuple(mesh.corner_normals[i].vector.copy() for i in p.loop_indices)) for p in mesh.polygons]


def normal_on(point, reference):
    vertices, normals = reference
    for vertex, normal in zip(vertices, normals):
        if (vertex - point).length_squared < 1e-12:
            return normal.copy()
    if len(vertices) == 3:
        return barycentric_transform(point, *vertices, *normals).normalized()
    return (sum(normals, Vector()) / len(normals)).normalized()


def collar_points(start, end, near_slope, far_slope, angles, t):
    contour = (start * (2 * t**3 - 3 * t**2 + 1) + end * (-2 * t**3 + 3 * t**2)
               + near_slope * (t**3 - 2 * t**2 + t) + far_slope * (t**3 - t**2))
    nearby = (periodic(contour, angles, angles - 0.21) + periodic(contour, angles, angles + 0.21)) / 2
    return interpolate(contour, nearby, 0.45 * sin(pi * t))


def collar_surface_normals(contour, longitudinal, angles, centre):
    sweep = periodic(contour, angles, angles + 0.10) - periodic(contour, angles, angles - 0.10)
    normals = np.cross(sweep, longitudinal)
    signs = np.sum(normals * (contour - np.asarray(centre)), axis=1)
    normals[signs < 0] *= -1
    return normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-8)


def add_hand(bm, template, template_ring, torso, wrist, origin_layer, references, cache):
    uv = bm.loops.layers.uv.active
    palm_color = clean_palm_color(bm, torso, wrist, uv, cache) if wrist.fit.palm_tint else None
    wrist_ring = cut_wrist(bm, wrist)
    wrist_ring, angles = ring_angles(wrist_ring, wrist)
    deform = bm.verts.layers.deform.active
    material = skin_material(torso, wrist, wrist_ring, angles, uv, cache, palm_color)
    hand_group = torso.vertex_groups[wrist.hand.name].index
    wrist_weights = [{g: w for g, w in v[deform].items() if w > 0} for v in wrist_ring]
    groups = sorted({g for weights in wrist_weights for g in weights} | {hand_group})
    weights = np.array([[entry.get(g, 0.0) for g in groups] for entry in wrist_weights])
    weights /= weights.sum(axis=1, keepdims=True)
    pure = np.array([g == hand_group for g in groups], dtype=float)
    source_ring_normals = {v: sum((normal_on(v.co, references[f[origin_layer] - 1])
                                   for f in v.link_faces), Vector()).normalized() for v in wrist_ring}

    copies = {v: bm.verts.new(wrist.point(*v.co)) for v in template.verts}
    palm_ring, far_angles = ring_angles([copies[v] for v in template_ring], wrist)
    sections = np.array([tuple(v.co) for v in wrist_ring])
    far_sections = periodic([tuple(v.co) for v in palm_ring], far_angles, angles)
    # Slope-limited Hermite collar. The connecting surface starts in the
    # forearm's tangent plane and meets the procedural palm smoothly.
    tangent = []
    for v in wrist_ring:
        upstream = [e.other_vert(v).co - v.co for e in v.link_edges
                    if (e.other_vert(v).co - v.co).dot(wrist.along) < -0.015]
        radial = v.co - wrist.centre
        radial.normalize()
        normal = source_ring_normals[v]
        radial_slope = np.clip(-normal.dot(wrist.along) / max(0.35, normal.dot(radial)), -0.38, 0.34)
        if not upstream:
            radial_slope = 0.0
        tangent.append(wrist.along + radial * radial_slope)
    far_tangent = []
    palm_local = np.array([tuple(wrist.xyz(v.co)) for v in palm_ring])
    palm_gradients = field_gradient(palm_local)
    palm_normals = []
    for (x, y, z), gradient in zip(palm_local, palm_gradients):
        depth = wrist.depth_at(y)
        radial = Vector((x * wrist.fit.width, 0, z * depth)).normalized()
        normal = Vector((gradient[0] / wrist.fit.width, gradient[1], gradient[2] / depth)).normalized()
        slope = np.clip(-normal.y / max(0.35, normal.dot(radial)), -0.34, 0.40)
        far_tangent.append(wrist.along + (wrist.across * radial.x + wrist.front * radial.z) * slope
                           + wrist.across * wrist.fit.turn)
        palm_normals.append(tuple(wrist.normal(y, z, gradient)))
    far_tangent = periodic([tuple(v) for v in far_tangent], far_angles, angles)

    vertex_angle = dict(zip(wrist_ring, angles))
    vertex_angle.update(zip(palm_ring, far_angles))
    faces = []
    previous = wrist_ring
    span = PALM_JOIN * wrist.fit.scale
    source_normals = np.array([tuple(source_ring_normals[v]) for v in wrist_ring])
    palm_normals = periodic(palm_normals, far_angles, angles)
    near_slope = np.array([tuple(v) for v in tangent]) * span
    far_slope = far_tangent * span
    design_normals = {}
    for t in (0.17, 0.39, 0.65, 0.85):
        current = []
        points = collar_points(sections, far_sections, near_slope, far_slope, angles, t)
        before = collar_points(sections, far_sections, near_slope, far_slope, angles, t - 0.012)
        after = collar_points(sections, far_sections, near_slope, far_slope, angles, t + 0.012)
        normals = collar_surface_normals(points, after - before, angles, wrist.centre)
        normals = interpolate(source_normals, normals, float(smoothstep(t / 0.36)))
        normals = interpolate(normals, palm_normals, float(smoothstep((t - 0.52) / 0.44)))
        for i, (point, normal) in enumerate(zip(points, normals)):
            new = bm.verts.new(point)
            w = interpolate(weights[i], pure, float(smoothstep(t)))
            for group, value in zip(groups, w):
                if value > 0:
                    new[deform][group] = value
            vertex_angle[new] = angles[i]
            design_normals[new] = Vector(normal).normalized()
            current.append(new)
        faces.extend(zipper(bm, previous, angles, current, angles))
        previous = current
    faces.extend(zipper(bm, previous, angles, palm_ring, far_angles))
    for v, new in copies.items():
        new[deform][hand_group] = 1.0
        x, y, z = v.co
        if new not in vertex_angle:
            vertex_angle[new] = atan2(z, x)
    faces.extend(bm.faces.new(tuple(copies[v] for v in f.verts)) for f in template.faces)
    # Preserve face winding on either side of the mirrored design. The
    # retained body's boundary orients the connected new faces.
    bm.normal_update()
    orient_new_faces(wrist_ring, set(faces))
    for face in faces:
        face.smooth = True
        face.material_index = material
        face[origin_layer] = 0
        u = np.unwrap([vertex_angle[v] for v in face.verts]) / (2 * pi)
        u -= np.floor(np.mean(u))
        # The image repeats horizontally. Distal mesh sections use the
        # quieter end of the ramp so no lines gather at the fingertip poles.
        for loop, angle in zip(face.loops, u):
            y = wrist.xyz(loop.vert.co).y
            loop[uv].uv = (angle, 0.5 / 64 + min(max(y / 10.1, 0.0), 1.0) * (63 / 64))
    print(f"{torso.name} {wrist.side}: {len(faces)} triangles, wrist {len(wrist_ring)} edges")
    for v, gradient in zip(copies, field_gradient(np.array([tuple(v.co) for v in copies]))):
        design_normals[copies[v]] = wrist.normal(v.co.y, v.co.z, gradient)
    return source_ring_normals, design_normals


def orient_new_faces(ring, new_faces):
    edge = next(e for e in ring[0].link_edges if e.other_vert(ring[0]) == ring[1])
    original = next(f for f in edge.link_faces if f not in new_faces)
    current = next(f for f in edge.link_faces if f in new_faces)
    pending = [(original, current, edge)]
    seen = {current}
    while pending:
        previous, current, edge = pending.pop()
        old_loop = next(loop for loop in previous.loops if loop.edge == edge)
        new_loop = next(loop for loop in current.loops if loop.edge == edge)
        if new_loop.vert == old_loop.vert:
            current.normal_flip()
        for border in current.edges:
            for other in border.link_faces:
                if other in new_faces and other not in seen:
                    pending.append((current, other, border))
                    seen.add(other)
    assert seen == new_faces, "New hand surface is disconnected"


def replace_hands(armature, torso, name):
    """Replace both hands in place, keeping the receiving armature and torso object."""
    mesh = torso.data
    references = original_normals(mesh)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    origin_layer = bm.faces.layers.int.new("t016_original_face")
    for face in bm.faces:
        face[origin_layer] = face.index + 1
    template, template_ring = template_mesh()
    custom_wrist_normals = {}
    design_normals = {}
    cache = {}
    for side in "rl":
        wrist = Wrist(armature, torso, side, FITS[name])
        assert not wrist.hand.children, f"{name} has a finger rig that requires chain fitting"
        edge_normals, hand_normals = add_hand(bm, template, template_ring, torso, wrist, origin_layer,
                                              references, cache)
        custom_wrist_normals.update(edge_normals)
        design_normals.update(hand_normals)
    template.free()
    bm.normal_update()
    normals = []
    for face in bm.faces:
        origin = face[origin_layer]
        for loop in face.loops:
            if origin:
                normals.append(normal_on(loop.vert.co, references[origin - 1]))
            elif loop.vert in custom_wrist_normals:
                normals.append(custom_wrist_normals[loop.vert])
            elif loop.vert in design_normals:
                normals.append(design_normals[loop.vert])
            else:
                normals.append(Vector())
    # Blender may reinterpret zero-valued custom normals when setting a whole
    # mesh. Leave the receiving mesh's encoded normals and split edges intact
    # beyond the immediate topology changes at the two cuts.
    edited = set(design_normals) | set(custom_wrist_normals)
    edited.update(v for root in custom_wrist_normals for face in root.link_faces for v in face.verts)
    edited.update(v for face in bm.faces if face[origin_layer] == 0 for v in face.verts)
    bm.verts.index_update()
    edited_indices = {v.index for v in edited}
    bm.faces.layers.int.remove(origin_layer)
    bm.to_mesh(mesh)
    bm.free()
    custom = mesh.attributes.get("custom_normal")
    preserved = [(loop.index, tuple(custom.data[loop.index].value)) for loop in mesh.loops
                 if loop.vertex_index not in edited_indices] if custom else []
    sharp = [(edge.index, edge.use_edge_sharp) for edge in mesh.edges
             if not all(v in edited_indices for v in edge.vertices)]
    mesh.normals_split_custom_set(normals)
    custom = mesh.attributes["custom_normal"]
    for index, value in preserved:
        custom.data[index].value = value
    for index, flag in sharp:
        mesh.edges[index].use_edge_sharp = flag
    mesh.update()
