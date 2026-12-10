"""Fit a continuous five-digit hand surface to each preserved forearm."""

from copy import copy
from dataclasses import dataclass
from math import atan2, pi

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.geometry import barycentric_transform
from farmer_hand_master import MASTER, PALM_JOIN, DIGITS, add_finger_bones, altitude, bone_name, finger_weights, simplify_boundary, smoothstep
from farmer_palms import roll_angle
from farmer_skin import repaint_forearms, uniform_skin
import numpy as np


@dataclass(frozen=True)
class Fit:
    scale: float
    cut: float
    cut_range: tuple[float, float] = (-100., 100.)


FITS = {
    "YoungFarmer": Fit(.96, -.48),
    "GirlFarmer": Fit(.96, -.85),
    "BeardedFarmer": Fit(1.13, -.87),
    "Fisher": Fit(.98, -.72),
    "Beekeeper": Fit(.94, -1.62, (-1.76, -1.10)),
    "Carpenter": Fit(1.10, -1.02),
}


def template_mesh():
    """Open the master at its pre-cut palm edge."""
    with bpy.data.libraries.load(str(MASTER), link=False) as (source, target):
        assert "Hand A surface" in source.meshes
        target.meshes = ["Hand A surface"]
    mesh, = target.meshes
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bpy.data.meshes.remove(mesh)
    cap = [f for f in bm.faces if f.material_index == 1]
    assert cap, "Master palm cap is missing"
    bmesh.ops.delete(bm, geom=cap, context="FACES")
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
        # The scanned frame (palm forward, across toward the thumb), turned with the rolled forearm.
        front = Vector((0, -1, 0))
        front = (front - self.along * front.dot(self.along)).normalized()
        across = self.along.cross(front).normalized()
        if across.x * wrist.x < 0:
            across.negate()
        roll = Matrix.Rotation(roll_angle(arm, side), 3, self.along)
        self.front = roll @ front
        self.across = roll @ across
        self.origin = wrist + self.along * fit.cut
        self.centre = self.origin.copy()
        self.fit = fit
        self.side = side
        self.hand = hand
        self.matrix = torso.matrix_world.copy()
        self.world_front = self.matrix.to_3x3() @ self.front

    def anchor(self, ring):
        length = sum((v - ring[i - 1]).length for i, v in enumerate(ring))
        self.centre = sum(((v + ring[i - 1]) * ((v - ring[i - 1]).length / (2 * length))
                           for i, v in enumerate(ring)), Vector())

    def xyz(self, point):
        point = point - self.centre
        return Vector((point.dot(self.across), point.dot(self.along),
                       point.dot(self.front))) / self.fit.scale

    def point(self, x, y, z):
        return self.centre + self.fit.scale * (self.across * x + self.along * y + self.front * z)

    def world_point(self, x, y, z):
        return self.matrix @ self.point(x, y, z)

    def normal(self, gradient):
        return (self.across * gradient.x + self.along * gradient.y + self.front * gradient.z).normalized()


    @classmethod
    def from_weld(cls, arm, torso, side, fit):
        frame = cls(arm, torso, side, fit)
        mesh = torso.data
        label = 1 if side == "l" else 2
        tags = mesh.attributes["farmer_hand"].data
        edge_sides = {}
        for face in mesh.polygons:
            for a, b in face.edge_keys:
                edge_sides.setdefault(tuple(sorted((a, b))), []).append(tags[face.index].value)
        ring = {v for e, side_tags in edge_sides.items() if label in side_tags and 0 in side_tags for v in e}
        assert ring, f"{torso.name}: missing {side} wrist weld"
        coords = [mesh.vertices[v].co for v in ring]
        coords.sort(key=lambda co: atan2(frame.xyz(co).z, frame.xyz(co).x))
        frame.anchor(coords)
        frame.origin += frame.along * (frame.centre - frame.origin).dot(frame.along)
        return frame


def relax_wrist_boundary(edges, frame):
    """Nudge a cut vertex in its own plane if a retained face is a sliver."""
    ring = {v for edge in edges for v in edge.verts}
    faces = {f for v in ring for f in v.link_faces if len(f.verts) == 3}
    for face in sorted(faces, key=lambda f: tuple(f.calc_center_median())):
        if altitude([v.co for v in face.verts]) >= .054:
            continue
        candidates = sorted(face.verts, key=lambda v: (v not in ring, tuple(v.co)))
        for vertex in candidates:
            offset = (vertex.co - frame.origin).dot(frame.along)
            if vertex not in ring and offset < -.12:
                continue
            incident = [f for f in vertex.link_faces if len(f.verts) == 3]
            original = vertex.co.copy()
            normals = [f.normal.copy() for f in incident]
            best = (min(altitude([v.co for v in f.verts]) for f in incident), original)
            if vertex in ring:
                across, upward = frame.across, frame.front
            else:
                normal = vertex.normal.normalized()
                upward = (frame.along - normal * frame.along.dot(normal)).normalized()
                across = upward.cross(normal).normalized()
            for theta in np.arange(12) * pi / 6:
                direction = across * np.cos(theta) + upward * np.sin(theta)
                if vertex not in ring and direction.dot(frame.along) > .05:
                    continue
                for distance in (.018, .035, .055, .074):
                    vertex.co = original + direction * distance
                    new = min(altitude([v.co for v in f.verts]) for f in incident)
                    if new <= best[0]:
                        continue
                    for f in incident:
                        f.normal_update()
                    if all(f.normal.dot(n) > .80 for f, n in zip(incident, normals)):
                        best = (new, vertex.co.copy())
            vertex.co = best[1]
            for f in incident:
                f.normal_update()
            if best[0] >= .054:
                break


def select_cut_plane(bm, wrist):
    """Choose a nearby slicing plane that avoids leaving thin source fragments."""
    local = {v: wrist.xyz(v.co) * wrist.fit.scale for v in bm.verts}
    nearby = [f for f in bm.faces if len(f.verts) == 3
              and min(local[v].y for v in f.verts) < .75
              and max(local[v].y for v in f.verts) > -.75
              and all(abs(local[v].x) < 11 and abs(local[v].z) < 10 for v in f.verts)]

    def quality(shift):
        altitudes = []
        for face in nearby:
            old = list(face.verts)
            distances = [local[v].y - shift for v in old]
            if min(distances) >= 0 or max(distances) <= 0:
                continue
            clipped = []
            for j, a in enumerate(old):
                p, q = distances[j], distances[j - 1]
                if (p < 0) != (q < 0):
                    clipped.append(old[j - 1].co.lerp(a.co, q / (q - p)))
                if p < 0:
                    clipped.append(a.co)
            if len(clipped) == 3:
                altitudes.append(altitude(clipped))
            else:
                a, b, c, d = clipped
                altitudes.append(max(min(altitude((a, b, c)), altitude((a, c, d))),
                                     min(altitude((a, b, d)), altitude((b, c, d)))))
        limits = np.array(altitudes)
        return int(np.count_nonzero(limits < .066)), abs(shift), -float(np.minimum(limits, .066).min(initial=.066))

    shifts = np.r_[0., np.arange(1, 35) * .028, np.arange(1, 35) * -.028]
    low, high = wrist.fit.cut_range
    shifts = [s for s in shifts if low <= wrist.fit.cut + s <= high]
    best = None
    for shift in sorted(shifts, key=lambda offset: (abs(offset) > .55, quality(offset))):
        trial = bm.copy()
        probe = copy(wrist)
        probe.origin = wrist.origin + wrist.along * float(shift)
        try:
            ring, edges, removed = cut_wrist(trial, probe, set())
            remove_hand(trial, edges, removed)
            boundary = simplify_boundary(trial, ring, .16)
            trial.normal_update()
            relax_wrist_boundary(boundary, probe)
            source_triangles = {f for edge in boundary for v in edge.verts for f in v.link_faces}
            worst = min(altitude([v.co for v in f.verts]) for f in source_triangles if len(f.verts) == 3)
        except (AssertionError, ValueError):
            continue
        finally:
            trial.free()
        if best is None or worst > best[0]:
            best = (worst, shift)
        if worst >= .053:
            break
    assert best is not None, f"{wrist.side}: no valid wrist cut was found"
    if best[0] < .05:
        print(f"{wrist.side}: source wrist minimum altitude remains {best[0]:.4f} cm", flush=True)
    shift = float(best[1])
    wrist.origin += wrist.along * shift
    if abs(shift) > .0001:
        print(f"{wrist.side} wrist quality cut adjustment {shift:+.3f} cm", flush=True)


def cut_wrist(bm, wrist, affected):
    """Split only the ring of polygons intersecting this forearm."""
    bm.verts.index_update()
    bm.edges.index_update()
    bm.faces.index_update()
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
    strip_edges = {e for f in faces for e in f.edges}
    geom = [item for section in (cut_vertices, strip_edges, faces)
            for item in sorted(section, key=lambda item: item.index)]
    cut = bmesh.ops.bisect_plane(
        bm, geom=geom, dist=1e-6, plane_co=wrist.origin, plane_no=wrist.along,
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
    bmesh.ops.delete(bm, geom=sorted(remove, key=lambda f: tuple(f.calc_center_median())), context="FACES")
    assert all(e.is_boundary for e in edge_set)
    quads = {f for e in edge_set for f in e.link_faces if len(f.verts) > 3}
    bmesh.ops.triangulate(bm, faces=sorted(quads, key=lambda f: tuple(f.calc_center_median())))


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


def add_hand(bm, template, template_ring, torso, wrist, origin_layer, references, affected,
             material, hand_layer):
    select_cut_plane(bm, wrist)
    wrist_ring, edges, removed = cut_wrist(bm, wrist, affected)
    old_length = max((v.co - wrist.origin).dot(wrist.along) for f in removed for v in f.verts)
    remove_hand(bm, edges, removed)
    boundary = simplify_boundary(bm, wrist_ring, .16)
    bm.normal_update()
    relax_wrist_boundary(boundary, wrist)
    wrist_ring = ordered_loop(boundary)
    wrist.anchor([v.co for v in wrist_ring])
    wrist_ring, angles = ring_angles(wrist_ring, wrist)
    uv = bm.loops.layers.uv.active
    deform = bm.verts.layers.deform.active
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
        radial = Vector((x, 0, z)).normalized()
        normal = palm_normals[v]
        slope = np.clip(-normal.y / max(0.35, normal.dot(radial)), -0.34, 0.40)
        far_tangent.append(wrist.along + (wrist.across * radial.x + wrist.front * radial.z) * slope)
    # Resample the collar onto even rings, retaining the exact source contour
    # at the weld. Tiny scan edges therefore do not propagate along the palm.
    collar_angles = angles[0] + np.arange(36) * (2 * pi / 36)
    near_sections = periodic([tuple(v.co) for v in wrist_ring], angles, collar_angles)
    far_sections = periodic([tuple(v.co) for v in palm_ring], far_angles, collar_angles)
    near_tangent = periodic([tuple(v) for v in tangent], angles, collar_angles)
    far_tangent = periodic([tuple(v) for v in far_tangent], far_angles, collar_angles)
    collar_weights = periodic(weights, angles, collar_angles)

    near_normals = periodic([tuple(source_ring_normals[v]) for v in wrist_ring], angles, collar_angles)
    far_normals = periodic([tuple(wrist.normal(palm_normals[v])) for v in palm_ring], far_angles, collar_angles)
    collar_normals = {}
    faces = []
    previous = wrist_ring
    previous_angles = angles
    span = PALM_JOIN * wrist.fit.scale
    for t in (0.12, 0.30, 0.51, 0.72, 0.87):
        current = []
        for i, (start, end) in enumerate(zip(near_sections, far_sections)):
            # Cubic Hermite with the longitudinal tangents in centimetres.
            point = (Vector(start) * (2 * t**3 - 3 * t**2 + 1)
                     + Vector(end) * (-2 * t**3 + 3 * t**2)
                     + Vector(near_tangent[i]) * (span * (t**3 - 2 * t**2 + t))
                     + Vector(far_tangent[i]) * (span * (t**3 - t**2)))
            new = bm.verts.new(point)
            w = interpolate(collar_weights[i], pure, float(smoothstep(t)))
            largest = np.argsort(w)[-4:]
            total = w[largest].sum()
            for index in largest:
                if w[index] > 1e-7:
                    new[deform][groups[index]] = float(w[index] / total)
            reference = Vector(interpolate(near_normals[i], far_normals[i], float(smoothstep(t))))
            collar_normals[new] = reference.normalized()
            current.append(new)
        faces.extend(zipper(bm, previous, previous_angles, current, collar_angles))
        previous = current
        previous_angles = collar_angles
    faces.extend(zipper(bm, previous, previous_angles, palm_ring, far_angles))
    names = {(digit, index): torso.vertex_groups[bone_name(digit, index, wrist.side)].index
             for digit in DIGITS for index in range(1, 4)}
    names[None] = hand_group
    ids = {v: i for i, v in enumerate(copies)}
    adjacency = [[ids[v] for v in edge.verts] for edge in template.edges]
    assignments = finger_weights(np.array([tuple(v.co) for v in copies]), adjacency)
    for (v, new), weights_by_bone in zip(copies.items(), assignments):
        for key, weight in weights_by_bone.items():
            new[deform][names[key]] = weight
    faces.extend(bm.faces.new(tuple(copies[v] for v in f.verts)) for f in template.faces)
    # Preserve face winding on either side of the mirrored design. The
    # retained body's boundary orients the connected new faces.
    bm.normal_update()
    orient_new_faces(wrist_ring, set(faces))
    for face in faces:
        face.smooth = True
        face.material_index = material
        face[origin_layer] = 0
        face[hand_layer] = 1 if wrist.side == "l" else 2
        for loop in face.loops:
            loop[uv].uv = (.5, .5)
    new_length = max(wrist.xyz(v.co).y for v in copies.values()) * wrist.fit.scale
    print(f"{torso.name} {wrist.side}: {len(faces)} triangles, wrist {len(wrist_ring)} edges, "
          f"{new_length:.2f} cm vs {old_length:.2f} cm", flush=True)
    design_normals = {new: wrist.normal(v[source_normal]) for v, new in copies.items()}
    return source_ring_normals, design_normals, collar_normals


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
    origin_layer = bm.faces.layers.int.new("farmer_original_face")
    hand_layer = bm.faces.layers.int.new("farmer_hand")
    paint_layer = bm.faces.layers.int.new("farmer_repaint")
    for face in bm.faces:
        face[origin_layer] = face.index + 1
    template, template_ring = template_mesh()
    affected = set()
    custom_wrist_normals = {}
    design_normals = {}
    collar_normals = {}
    material = uniform_skin(torso, name)
    frames = {side: Wrist(armature, torso, side, FITS[name]) for side in "rl"}
    for side, wrist in frames.items():
        assert not wrist.hand.children, f"{name} already contains finger chains"
        for digit in DIGITS:
            for index in range(1, 4):
                torso.vertex_groups.new(name=bone_name(digit, index, side))
        edge_normals, hand_normals, collar_reference = add_hand(bm, template, template_ring, torso, wrist, origin_layer,
                                              references, affected, material, hand_layer)
        custom_wrist_normals.update(edge_normals)
        design_normals.update(hand_normals)
        collar_normals.update(collar_reference)
    repaint_forearms(bm, torso, name, frames, hand_layer, material, paint_layer)
    add_finger_bones(armature, frames)
    template.free()
    bm.normal_update()
    # The collar changes depth quickly. Interpolated endpoint normals soften
    # the lighting band while preserving the original and generated surfaces.
    design_normals.update({v: v.normal.lerp(n, .66).normalized() for v, n in collar_normals.items()})
    normals = []
    unchanged_corners = []
    unchanged_edges = [(i, not edge.smooth) for i, edge in enumerate(bm.edges)
                       if all(v not in affected for v in edge.verts)
                       and all(f[origin_layer] for f in edge.link_faces)]
    # A small matched band makes the transition from captured forearm normals
    # to the new smooth surface continuous.
    wrist_normals = dict(custom_wrist_normals)
    for v, normal in custom_wrist_normals.items():
        wrist_normals[v] = normal.lerp(v.normal, .38).normalized()
        for edge in v.link_edges:
            other = edge.other_vert(v)
            if other in collar_normals and other not in wrist_normals:
                wrist_normals[other] = design_normals[other].lerp(normal, .3).normalized()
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
                    normals.append(wrist_normals.get(loop.vert) or normal_on(loop.vert.co, reference))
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
    return frames
