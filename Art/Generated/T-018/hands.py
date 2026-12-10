"""Fit a continuous five-digit hand surface to each preserved forearm."""

from dataclasses import dataclass
from math import atan2, pi

import bmesh
import bpy
from mathutils import Vector
from mathutils.geometry import barycentric_transform
from master import MASTER, PALM_JOIN, smoothstep
import numpy as np


@dataclass(frozen=True)
class Fit:
    scale: float
    width: float = 1.0
    depth: float = 1.0
    cut: float = -0.75
    turn: float = 0.045
    palm_shift: float = 0.4


FITS = {
    "YoungFarmer": Fit(0.97, 0.92, cut=-0.486),
    "GirlFarmer": Fit(1.03, 1.00, 1.05, -0.9),
    "BeardedFarmer": Fit(1.17, 1.07, 1.22, -0.92, 0.075, 0.9),
    "Fisher": Fit(1.03, 1.02, 1.02, -0.734, 0.125, 0.9),
    "Beekeeper": Fit(1.03, 1.00, 1.04, -1.90, 0.085, 0.85),
    "Carpenter": Fit(1.17, 1.01, 0.99, -1.022, 0.095, 0.65),
}

def template_mesh():
    """Open the reduced palm at the fit plane, discarding the generated stub."""
    with bpy.data.libraries.load(str(MASTER), link=False) as (source, target):
        assert len(source.meshes) == 1, "Master should contain one hand mesh"
        target.meshes = source.meshes
    mesh, = target.meshes
    bm = bmesh.new()
    bm.from_mesh(mesh)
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


def cut_wrist(bm, wrist, affected):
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
    cut_vertices = {v for f in faces for v in f.verts}
    affected.update(cut_vertices)
    geom = list(cut_vertices) + list({e for f in faces for e in f.edges})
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
    affected.update(ring)
    return ring, edge_set, remove


def remove_hand(bm, edge_set, remove):
    bmesh.ops.delete(bm, geom=list(remove), context="FACES")
    assert all(e.is_boundary for e in edge_set)
    bmesh.ops.triangulate(bm, faces=list({f for e in edge_set for f in e.link_faces if len(f.verts) > 3}))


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


def palm_colour(torso, wrist, faces, uv, cache):
    samples = []
    for face in faces:
        x, y, z = wrist.xyz(face.calc_center_median())
        if abs(x) > 3.2 or not (5.6 < y < 10.1) or abs(z) < 1.7:
            continue
        if abs(face.normal.dot(wrist.front)) < 0.60:
            continue
        point = sum((loop[uv].uv for loop in face.loops), Vector((0, 0))) / len(face.loops)
        image = source_image(torso.data.materials[face.material_index], cache)
        samples.append(sample_texture(image, point))
    return np.median(samples, axis=0) if samples else None


def skin_material(torso, wrist, ring, angles, uv_layer, cache, original_palm):
    colors = []
    for v in ring:
        samples = [sample_texture(source_image(torso.data.materials[loop.face.material_index], cache),
                                  loop[uv_layer].uv) for loop in v.link_loops]
        colors.append(np.median(samples, axis=0))
    width, height = 256, 64
    u = (np.arange(width) + 0.5) * (2 * pi / width)
    profile = periodic(colors, angles, u)
    wrist_base = np.median(profile, axis=0)
    base = wrist_base
    if original_palm is not None:
        base = interpolate(wrist_base, np.clip(original_palm, wrist_base - 0.075, wrist_base + 0.075), 0.78)
    # Keep the circumferential lighting of the source atlas where the two
    # surfaces meet and gradually reduce it across the palm and digits.
    low, high = np.quantile(profile, (0.015, 0.985), axis=0)
    profile = np.clip(profile, low, high)
    p = (np.arange(height) + 0.5) / height
    soft_profile = sum(np.roll(profile, offset, axis=0) for offset in range(-10, 11)) / 21
    palm_profile = base + (soft_profile - wrist_base) * 0.18
    start_fade = smoothstep(p / 0.27)
    wrist_profile = interpolate(profile[None, :, :], soft_profile[None, :, :], start_fade[:, None, None])
    fade = smoothstep(p / 0.84)
    rgb = interpolate(wrist_profile, palm_profile[None, :, :], fade[:, None, None])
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
    packed = mesh.attributes.get("custom_normal")
    return [(tuple(mesh.vertices[i].co.copy() for i in p.vertices),
             tuple(mesh.corner_normals[i].vector.copy() for i in p.loop_indices),
             tuple(tuple(packed.data[i].value) for i in p.loop_indices) if packed else None)
            for p in mesh.polygons]


def normal_on(point, reference):
    vertices, normals, _ = reference
    for vertex, normal in zip(vertices, normals):
        if (vertex - point).length_squared < 1e-12:
            return normal.copy()
    if len(vertices) == 3:
        return barycentric_transform(point, *vertices, *normals).normalized()
    return (sum(normals, Vector()) / len(normals)).normalized()


def add_hand(bm, template, template_ring, torso, wrist, origin_layer, references, cache, affected):
    wrist_ring, edges, removed = cut_wrist(bm, wrist, affected)
    uv = bm.loops.layers.uv.active
    original_palm = palm_colour(torso, wrist, removed, uv, cache)
    remove_hand(bm, edges, removed)
    wrist_ring, angles = ring_angles(wrist_ring, wrist)
    deform = bm.verts.layers.deform.active
    material = skin_material(torso, wrist, wrist_ring, angles, uv, cache, original_palm)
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
    # Slope-limited Hermite collar. The connecting surface starts in the
    # forearm's tangent plane and meets the posed palm smoothly.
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
    source_normal = template.verts.layers.float_vector["source_normal"]
    palm_normals = {copies[v]: v[source_normal] for v in template_ring}
    for v in palm_ring:
        x, y, z = wrist.xyz(v.co)
        depth = wrist.depth_at(y)
        radial = Vector((x * wrist.fit.width, 0, z * depth)).normalized()
        gradient = palm_normals[v]
        normal = Vector((gradient.x / wrist.fit.width, gradient.y, gradient.z / depth)).normalized()
        slope = np.clip(-normal.y / max(0.35, normal.dot(radial)), -0.34, 0.40)
        far_tangent.append(wrist.along + (wrist.across * radial.x + wrist.front * radial.z) * slope
                           + wrist.across * wrist.fit.turn)
    # Resample the collar onto even rings, retaining the exact source contour
    # at the weld. Tiny scan edges therefore do not propagate along the palm.
    collar_angles = angles[0] + np.arange(48) * (2 * pi / 48)
    near_sections = periodic([tuple(v.co) for v in wrist_ring], angles, collar_angles)
    far_sections = periodic([tuple(v.co) for v in palm_ring], far_angles, collar_angles)
    near_tangent = periodic([tuple(v) for v in tangent], angles, collar_angles)
    far_tangent = periodic([tuple(v) for v in far_tangent], far_angles, collar_angles)
    collar_weights = periodic(weights, angles, collar_angles)

    vertex_angle = dict(zip(wrist_ring, angles))
    vertex_angle.update(zip(palm_ring, far_angles))
    faces = []
    previous = wrist_ring
    previous_angles = angles
    span = PALM_JOIN * wrist.fit.scale
    for t in (0.17, 0.39, 0.65, 0.85):
        current = []
        for i, (start, end) in enumerate(zip(near_sections, far_sections)):
            # Cubic Hermite with the longitudinal tangents in centimetres.
            point = (Vector(start) * (2 * t**3 - 3 * t**2 + 1)
                     + Vector(end) * (-2 * t**3 + 3 * t**2)
                     + Vector(near_tangent[i]) * (span * (t**3 - 2 * t**2 + t))
                     + Vector(far_tangent[i]) * (span * (t**3 - t**2)))
            new = bm.verts.new(point)
            w = interpolate(collar_weights[i], pure, float(smoothstep(t)))
            for group, value in zip(groups, w):
                if value > 0:
                    new[deform][group] = value
            vertex_angle[new] = collar_angles[i]
            current.append(new)
        faces.extend(zipper(bm, previous, previous_angles, current, collar_angles))
        previous = current
        previous_angles = collar_angles
    faces.extend(zipper(bm, previous, previous_angles, palm_ring, far_angles))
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
    design_normals = {new: wrist.normal(v.co.y, v.co.z, v[source_normal]) for v, new in copies.items()}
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
    origin_layer = bm.faces.layers.int.new("t018_original_face")
    for face in bm.faces:
        face[origin_layer] = face.index + 1
    template, template_ring = template_mesh()
    affected = set()
    custom_wrist_normals = {}
    design_normals = {}
    cache = {}
    for side in "rl":
        wrist = Wrist(armature, torso, side, FITS[name])
        assert not wrist.hand.children, f"{name} has a finger rig that requires chain fitting"
        edge_normals, hand_normals = add_hand(bm, template, template_ring, torso, wrist, origin_layer,
                                              references, cache, affected)
        custom_wrist_normals.update(edge_normals)
        design_normals.update(hand_normals)
    template.free()
    bm.normal_update()
    normals = []
    unchanged_corners = []
    unchanged_edges = [(i, not edge.smooth) for i, edge in enumerate(bm.edges)
                       if all(v not in affected for v in edge.verts)
                       and all(f[origin_layer] for f in edge.link_faces)]
    # A small matched band makes the transition from captured forearm normals
    # to the new smooth surface continuous.
    wrist_normals = dict(custom_wrist_normals)
    for v, normal in custom_wrist_normals.items():
        for edge in v.link_edges:
            other = edge.other_vert(v)
            if other not in custom_wrist_normals and any(f[origin_layer] == 0 for f in other.link_faces):
                wrist_normals[other] = other.normal.lerp(normal, 0.36).normalized()
    for face in bm.faces:
        origin = face[origin_layer]
        for loop in face.loops:
            if origin:
                reference = references[origin - 1]
                if reference[2] is not None and loop.vert not in affected:
                    corner = next(i for i, co in enumerate(reference[0]) if co == loop.vert.co)
                    unchanged_corners.append((len(normals), reference[2][corner]))
                    normals.append(Vector())
                else:
                    normals.append(normal_on(loop.vert.co, reference))
            elif loop.vert in wrist_normals:
                normals.append(wrist_normals[loop.vert])
            elif loop.vert in design_normals:
                normals.append(design_normals[loop.vert])
            else:
                normals.append(Vector())
    bm.faces.layers.int.remove(origin_layer)
    bm.to_mesh(mesh)
    bm.free()
    mesh.normals_split_custom_set(normals)
    # Copy the exact source encoding where the normal fan is intact. This
    # preserves sharp edges and automatic normals even on irregular scan faces.
    packed = mesh.attributes["custom_normal"].data
    for i, value in unchanged_corners:
        packed[i].value = value
    for i, sharp in unchanged_edges:
        if mesh.edges[i].use_edge_sharp != sharp:
            mesh.edges[i].use_edge_sharp = sharp
    mesh.update()
