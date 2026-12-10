"""Audit the twelve hands, unchanged source parts, and Torso/animation FBXs."""

from collections import Counter, defaultdict
from hashlib import sha256
import json
from math import degrees
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import CHARACTERS, ROOT, UE_SOURCE, open_character, socket_manifest, source_file
from grip import apply_grip, grip_clearance, load_axe
from hands import FITS, Wrist
from master import DIGITS, MASTER, PALM_JOIN, bone_name, cartesian, joint_points
from skin import CHEEK_SRGB, source_image


def groups(obj, vertex):
    return tuple(sorted((obj.vertex_groups[g.group].name, round(g.weight, 6))
                        for g in vertex.groups if g.weight > 1e-7))


def matrix_rows(matrix):
    return tuple(map(tuple, matrix))


def bone_signature(arm):
    return (matrix_rows(arm.matrix_world), arm.data.pose_position, tuple(
        (b.name, b.parent.name if b.parent else None, tuple(b.head_local), tuple(b.tail_local),
         matrix_rows(b.matrix_local), b.use_deform, matrix_rows(arm.pose.bones[b.name].matrix_basis))
        for b in arm.data.bones))


def part_signature(obj):
    mesh = obj.data
    data = (
        matrix_rows(obj.matrix_world), obj.parent.name if obj.parent else None,
        tuple((m.name, m.type, m.object.name if m.type == "ARMATURE" and m.object else None)
              for m in obj.modifiers),
        tuple((tuple(v.co), groups(obj, v)) for v in mesh.vertices),
        tuple((tuple(p.vertices), p.material_index, p.use_smooth) for p in mesh.polygons),
        tuple((layer.name, tuple(tuple(item.uv) for item in layer.data)) for layer in mesh.uv_layers),
        tuple(tuple(n.vector) for n in mesh.corner_normals),
        tuple((m.name, tuple(m.diffuse_color), tuple(
            (n.image.name, sha256(n.image.packed_file.data).hexdigest() if n.image.packed_file else None)
            for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image))
              for m in mesh.materials if m and m.node_tree),
        tuple((key.name, key.value, tuple(tuple(v.co) for v in key.data))
              for key in mesh.shape_keys.key_blocks) if mesh.shape_keys else (),
    )
    return sha256(repr(data).encode()).hexdigest()


def vert_key(point):
    return tuple(round(v, 5) for v in point)


def face_records(obj):
    mesh = obj.data
    uv = mesh.uv_layers.active.data
    vertex_keys = [vert_key(v.co) for v in mesh.vertices]
    weights = [groups(obj, v) for v in mesh.vertices]
    records = {}
    for p in mesh.polygons:
        corners = [(vertex_keys[mesh.loops[i].vertex_index],
                    tuple(round(v, 5) for v in uv[i].uv),
                    weights[mesh.loops[i].vertex_index],
                    tuple(mesh.corner_normals[i].vector)) for i in p.loop_indices]
        start = min(range(len(corners)), key=lambda i: corners[i][0])
        corners = corners[start:] + corners[:start]
        key = tuple(c[0] for c in corners)
        records[key] = (mesh.materials[p.material_index].name, p.use_smooth, tuple(c[1:] for c in corners))
    return records


def edge_key(positions, a, b):
    return tuple(sorted((positions[a], positions[b])))


def edge_use(mesh):
    uses = defaultdict(list)
    for p in mesh.polygons:
        for a, b in zip(p.vertices, (*p.vertices[1:], p.vertices[0])):
            uses[tuple(sorted((a, b)))].append(p.material_index)
    return uses


def edge_defects(mesh):
    coordinates = [vert_key(v.co) for v in mesh.vertices]
    uses = edge_use(mesh)
    return Counter((edge_key(coordinates, a, b), len(uses[(a, b)]))
                   for a, b in (tuple(sorted(e.vertices)) for e in mesh.edges)
                   if len(uses[(a, b)]) != 2)


def section_loops(points, triangles, axis, level):
    """Intersect the actual mesh with one plane and trace its closed contours."""
    coord = points[:, axis] - level
    heights = coord[triangles]
    crossing = triangles[(heights.min(axis=1) < 0) & (heights.max(axis=1) > 0)]
    adjacent = defaultdict(list)
    intersections = {}
    for face in crossing:
        segment = []
        for a, b in zip(face, np.roll(face, -1)):
            if coord[a] * coord[b] < 0:
                edge = tuple(sorted((a, b)))
                if edge not in intersections:
                    u = coord[a] / (coord[a] - coord[b])
                    point = points[a] + (points[b] - points[a]) * u
                    intersections[edge] = np.delete(point, axis)
                segment.append(edge)
        assert len(segment) == 2, f"Degenerate cross section at {level:.3f}"
        a, b = segment
        adjacent[a].append(b)
        adjacent[b].append(a)
    assert adjacent and all(len(row) == 2 for row in adjacent.values()), "Section is open or branched"
    loops = []
    unseen = set(adjacent)
    while unseen:
        root = unseen.pop()
        ring = [root]
        previous, current = root, adjacent[root][0]
        while current != root:
            unseen.remove(current)
            ring.append(current)
            previous, current = current, next(v for v in adjacent[current] if v != previous)
        loops.append(np.array([intersections[e] for e in ring]))
    return loops


def inside_loop(point, loop):
    a = loop - point
    b = np.roll(a, -1, axis=0)
    crosses = (a[:, 1] > 0) != (b[:, 1] > 0)
    a, b = a[crosses], b[crosses]
    return bool(np.count_nonzero(a[:, 0] - a[:, 1] * (b[:, 0] - a[:, 0]) / (b[:, 1] - a[:, 1]) > 0) % 2)


def loop_gap(first, second):
    """Minimum segment distance, including proper contour intersections."""
    a, b = first[:, None, :], np.roll(first, -1, axis=0)[:, None, :]
    c, d = second[None, :, :], np.roll(second, -1, axis=0)[None, :, :]

    def cross(x, y):
        return x[..., 0] * y[..., 1] - x[..., 1] * y[..., 0]

    if np.any((cross(b - a, c - a) * cross(b - a, d - a) < 0)
              & (cross(d - c, a - c) * cross(d - c, b - c) < 0)):
        return 0.0

    def distance(point, start, end):
        axis = end - start
        off = point - start
        t = np.clip(np.sum(off * axis, axis=-1) / np.maximum(np.sum(axis * axis, axis=-1), 1e-16), 0, 1)
        return np.linalg.norm(off - t[..., None] * axis, axis=-1).min()

    return min(distance(a, c, d), distance(c, a, b))


def check_fbx(path, arm, torso):
    previous = set(bpy.context.scene.objects)
    result = bpy.ops.import_scene.fbx(filepath=str(path), use_anim=False, use_image_search=False)
    assert result == {"FINISHED"}, f"{path.name}: FBX import failed"
    imported = set(bpy.context.scene.objects) - previous
    assert len(imported) == 2, f"{path.name}: expected one skinned torso and one armature"
    copy, = [obj for obj in imported if obj.type == "MESH"]
    rig, = [obj for obj in imported if obj.type == "ARMATURE"]
    assert copy.find_armature() == rig, f"{path.name}: FBX skin is not bound"
    assert set(rig.data.bones.keys()) == set(arm.data.bones.keys()), f"{path.name}: FBX bones differ"
    for bone in rig.data.bones:
        original = arm.data.bones[bone.name]
        assert (bone.parent.name if bone.parent else None) == (original.parent.name if original.parent else None)
        assert (rig.matrix_world @ bone.head_local - arm.matrix_world @ original.head_local).length < 0.0002, (
            f"{path.name}: FBX rest joint moved: {bone.name}")
        actual = (rig.matrix_world @ bone.matrix_local).to_quaternion()
        expected = (arm.matrix_world @ original.matrix_local).to_quaternion()
        angle = degrees(actual.rotation_difference(expected).angle)
        assert min(angle, 360 - angle) < .5, f"{path.name}: FBX rest rotation changed on {bone.name}"
    assert len(copy.data.vertices) == len(torso.data.vertices), f"{path.name}: FBX vertex count differs"
    assert len(copy.data.polygons) == len(torso.data.polygons), f"{path.name}: FBX face count differs"
    for a, b in zip(torso.data.vertices, copy.data.vertices):
        assert (torso.matrix_world @ a.co - copy.matrix_world @ b.co).length < 0.0002, (
            f"{path.name}: FBX vertex moved")
        assert groups(torso, a) == groups(copy, b), f"{path.name}: FBX skin weights differ"


def source_snapshot(name):
    arm, torso = open_character(source_file(name), name)
    parts = {obj.name: part_signature(obj) for obj in bpy.context.scene.objects
             if obj.type == "MESH" and obj != torso}
    modifiers = [(m.name, m.type, m.use_deform_preserve_volume if m.type == "ARMATURE" else None)
                 for m in torso.modifiers]
    atlases = {m.name: tuple(sha256(n.image.packed_file.data).hexdigest()
                            for n in m.node_tree.nodes
                            if n.type == "TEX_IMAGE" and n.image and n.image.packed_file)
               for m in torso.data.materials if m and m.node_tree}
    return bone_signature(arm), parts, face_records(torso), edge_defects(torso.data), modifiers, atlases


def verify_bones(arm, source, contract, previous):
    matrix, pose_position, bones = bone_signature(arm)
    assert matrix == source[0] and pose_position == source[1], "Armature object/rest mode changed"
    old = {entry[0]: entry for entry in source[2]}
    expected = {bone_name(digit, section, side) for digit in DIGITS for section in (1, 2, 3) for side in "rl"}
    assert len(old) == 23 and set(old) == contract and len(bones) == 53
    found = {row[0]: row for row in bones}
    assert found.keys() == old.keys() | expected, "Expected 23 body and 30 added finger bones"
    for name in old:
        row, baseline = found[name], old[name]
        assert row[:2] == baseline[:2] and row[5] == baseline[5], f"{name}: hierarchy or deform flag changed"
        for a, b in zip(row[2:5] + row[6:], baseline[2:5] + baseline[6:]):
            assert np.allclose(a, b, atol=1e-5, rtol=0), f"{name}: source rest pose changed"
    rotations = {}
    for name in expected:
        digit, index, side = name.split("_")
        number = int(index)
        b = arm.data.bones[name]
        parent = f"hand_{side}" if number == 1 else bone_name(digit, number - 1, side)
        assert b.parent.name == parent and b.use_deform
        pose = arm.pose.bones[name]
        basis = np.array(pose.matrix_basis)
        assert np.allclose(basis, np.eye(4), atol=1e-6), f"{name}: draft opened with posed fingers"
        rotations[name] = b.matrix_local.to_quaternion()
        if previous:
            angle = degrees(rotations[name].rotation_difference(previous[name]).angle)
            assert min(angle, 360 - angle) <= .5, f"{name}: rest roll differs by {angle:.3f} degrees"
    for key in rotations:
        if not key.endswith("_l"):
            continue
        left = np.asarray(rotations[key].to_matrix())
        right = np.asarray(rotations[key[:-1] + "r"].to_matrix())
        reflect = np.diag((-1, 1, 1))
        assert np.allclose(left, reflect @ right @ reflect, atol=8e-5, rtol=0), f"{key}: inconsistent mirroring"
    return rotations


def region(points, frame, low, high, width=14, depth=13):
    values = [frame.xyz(Vector(v)) * frame.fit.scale for v in points]
    return all(low < q.y < high and abs(q.x) < width and abs(q.z) < depth for q in values)


def audit_torso(torso, originals, frames, name):
    mesh = torso.data
    output = face_records(torso)
    old_removed = defaultdict(list)
    for face, old in originals.items():
        if face not in output:
            candidates = [s for s, frame in frames.items() if region(face, frame, -5.0, 29)]
            assert len(candidates) == 1, f"Source torso face missing outside the wrist or hand: {face}"
            old_removed[candidates[0]].extend(face)
            continue
        current = output[face]
        assert old[1] == current[1], "Preserved torso face changed smooth setting"
        if old[0] != current[0]:
            assert current[0] in (f"M_{name}_Skin", old[0] + "_Forearm")
            assert any(region(face, f, -22.1, 1.05, 11.1, 10.1) for f in frames.values()), (
                "Material changed outside the allowed cuff-to-wrist area")
        for (old_uv, old_w, old_n), (uv, weights, normal) in zip(old[2], current[2]):
            assert np.allclose(old_uv, uv, atol=1e-5, rtol=0), "Preserved torso UV changed"
            assert weights == old_w, "Preserved torso vertex changed weights"
            assert np.linalg.norm(np.array(old_n) - normal) < .024, "Preserved torso normal changed"
    labels = mesh.attributes["t019_hand"].data
    for polygon in mesh.polygons:
        side = labels[polygon.index].value
        if not side:
            continue
        frame = frames["l" if side == 1 else "r"]
        points = [mesh.vertices[v].co for v in polygon.vertices]
        assert region(points, frame, -.09, 29), "Hand triangle extends up the forearm"
    for face in output.keys() - originals.keys():
        if output[face][0] == f"M_{name}_Skin" and any(region(face, f, -.09, 29) for f in frames.values()):
            continue
        assert any(region(face, frame, -5, .12)
                   and any(abs(frame.xyz(Vector(v)).y * frame.fit.scale) < .15 for v in face)
                   for frame in frames.values()), "Torso geometry changed away from the seam"
    return old_removed


def digit_profile(points, triangles, joints):
    widths = []
    sections = []
    for first, last in ((0, 1), (1, 2), (2, 3)):
        centre = (joints[first] + joints[last]) / 2
        direction = joints[last] - joints[first]
        direction /= np.linalg.norm(direction)
        cross = np.cross(direction, (0, 0, 1))
        cross /= np.linalg.norm(cross)
        basis = np.stack((direction, cross, np.cross(direction, cross)), axis=1)
        loops = section_loops((points - centre) @ basis, triangles, 0, 1e-6)
        picked = [loop for loop in loops if inside_loop(np.zeros(2), loop)]
        assert len(picked) == 1, "Digit centre is missing a closed surface"
        loop = picked[0]
        if first:
            widths.extend(np.ptp(loop, axis=0))
        sections.append((len(loops), np.ptp(loop, axis=0)))
    return np.asarray(widths), sections


def source_profile():
    bpy.ops.wm.open_mainfile(filepath=str(MASTER))
    reference = bpy.context.scene.objects["Source A"].data
    raw = np.array([tuple(v.co) for v in reference.vertices])
    source_faces = np.array([tuple(p.vertices) for p in reference.polygons])
    profiles = {}
    for digit, (joints, *_unused) in DIGITS.items():
        joints = cartesian(np.array(joints))
        widths, _ = digit_profile(raw, source_faces, joints)
        length = np.linalg.norm(np.diff(joints, axis=0), axis=1).sum()
        profiles[digit] = (length, widths)
    master = bpy.context.scene.objects["Hand A"].data
    assert 2000 <= len(master.polygons) <= 4000
    assert not edge_defects(master), "Master hand is not closed"
    return profiles


def verify_digits(name, side, local, triangles, profile):
    title = f"{name} {side}"
    gap = float("inf")
    for level in (12.65, 12.85, 13.05):
        loops = section_loops(local, triangles, 1, level)
        assert len(loops) == 4, f"{title}: {len(loops)} loops at four-finger section {level}"
        gap = min(gap, *(loop_gap(a, b) for i, a in enumerate(loops) for b in loops[i + 1:]))
    assert gap > .04, f"{title}: finger gaps are too narrow ({gap:.3f} cm)"
    error = 0.
    for digit in DIGITS:
        joints = joint_points(digit)
        measure, sections = digit_profile(local, triangles, joints)
        for _count, extent in sections[1:]:
            assert extent.max() < 4.5, f"{title}: {digit} surface shares another digit"
        length = np.linalg.norm(np.diff(joints, axis=0), axis=1).sum()
        old_length, old_measure = profile[digit]
        errors = np.abs(np.r_[length / old_length, (measure / length) / (old_measure / old_length)] - 1)
        error = max(error, float(errors.max()))
    return gap, error


def hand_geometry(name, torso, frame, old_removed, source):
    mesh = torso.data
    side = frame.side
    title = f"{name} {side}"
    label = 1 if side == "l" else 2
    tags = mesh.attributes["t019_hand"].data
    sides = {p.index for p in mesh.polygons if tags[p.index].value == label}
    uses = defaultdict(list)
    for polygon in mesh.polygons:
        for a, b in zip(polygon.vertices, (*polygon.vertices[1:], polygon.vertices[0])):
            uses[tuple(sorted((a, b)))].append(polygon.index in sides)
    border = [(a, b) for (a, b), labels in uses.items() if any(labels) and not all(labels)]
    degree = Counter(v for e in border for v in e)
    assert border and set(degree.values()) == {2}, f"{title}: weld is open or branched"
    by_vertex = defaultdict(list)
    for a, b in border:
        by_vertex[a].append(b)
        by_vertex[b].append(a)
    ring = [border[0][0]]
    previous, current = ring[0], border[0][1]
    while current != ring[0]:
        ring.append(current)
        previous, current = current, next(v for v in by_vertex[current] if v != previous)
    assert len(ring) == len(degree), f"{title}: multiple weld loops"
    frame.anchor([mesh.vertices[v].co for v in ring])
    mesh.calc_loop_triangles()
    triangles = np.array([tuple(t.vertices) for t in mesh.loop_triangles if t.polygon_index in sides])
    assert 2000 <= len(triangles) <= 4000, f"{title}: {len(triangles)} triangles outside budget"
    assert all(len(labels) == 2 for labels in uses.values() if any(labels)), f"{title}: non-manifold hand edge"
    indices = sorted(set(triangles.flat))
    local = np.zeros((len(mesh.vertices), 3))
    local[indices] = [tuple(frame.xyz(mesh.vertices[i].co)) for i in indices]
    fingers = {bone_name(digit, part, side): digit for digit in DIGITS for part in range(1, 4)}
    for index in indices:
        weights = groups(torso, mesh.vertices[index])
        assert len(weights) <= 4 and abs(sum(w for _, w in weights) - 1) < .00015, (
            f"{title}: invalid weights on vertex {index}: {weights}")
        assigned = {fingers[g] for g, w in weights if g in fingers}
        assert len(assigned) <= 1, f"{title}: a vertex is pulled by neighbouring digits"
        for group, _ in weights:
            assert group in fingers or not group.startswith(tuple(DIGITS)), f"{title}: opposite finger weight"
    positions = np.array([tuple(v.co) for v in mesh.vertices])
    wrist_vertices = set(ring)
    splice = [tuple(t.vertices) for t in mesh.loop_triangles if tags[t.polygon_index].value == 0
              and any(v in wrist_vertices for v in t.vertices)]
    pos = positions[np.vstack((triangles, splice))]
    edge = pos - np.roll(pos, 1, axis=1)
    min_altitude = float((np.linalg.norm(np.cross(edge[:, 0], edge[:, 1]), axis=1)
                          / np.linalg.norm(edge, axis=2).max(1)).min())
    assert min_altitude >= .05, f"{title}: hand or wrist triangle altitude {min_altitude:.5f} cm"
    tree = BVHTree.FromPolygons(positions.tolist(), triangles.tolist(), all_triangles=True)
    membership = [set(triangle) for triangle in triangles]
    overlaps = [(i, j) for i, j in tree.overlap(tree)
                if i < j and membership[i].isdisjoint(membership[j])]
    assert not overlaps, f"{title}: {len(overlaps)} self-intersecting rest triangle pairs"
    # Every knuckle lies inside the skin. Use two rays to avoid paths near a
    # grazing intersection and sample the centre of each phalanx as well.
    for digit in DIGITS:
        for segment in range(1, 4):
            bone = frame.hand.id_data.bones[bone_name(digit, segment, side)]
            for q in (.0, .5):
                p = bone.head_local.lerp(bone.tail_local, q)
                hit, normal, _, _ = tree.ray_cast(p, frame.front, 6)
                assert hit is not None and normal.dot(frame.front) > .05, f"{title}: {bone.name} lies outside the skin"
    gap, proportion = verify_digits(name, side, local, triangles, source)
    assert proportion <= .05, f"{title}: sampled source proportion error {proportion:.1%}"
    old_points = np.array(old_removed)
    old_length = max((old_points - np.array(frame.origin)) @ np.array(frame.along))
    length = max(local[indices, 1]) * frame.fit.scale
    assert .79 * old_length <= length <= 1.12 * old_length, f"{title}: {length:.2f} vs {old_length:.2f} cm"
    return f"{side.upper()} {len(triangles)} tri, gap {gap * frame.fit.scale:.2f}, altitude {min_altitude:.3f} cm, ratio {proportion:.1%}"


def verify_sockets(name, root):
    old = socket_manifest(name, source=True)
    actual = json.loads((root / "out" / name / "sockets.json").read_text())
    assert {k: v for k, v in old.items() if k != "sockets"} == {k: v for k, v in actual.items() if k != "sockets"}
    for a, b in zip(old["sockets"], actual["sockets"], strict=True):
        if a["name"] in ("hand_l_tool", "hand_r_tool"):
            assert {k: v for k, v in a.items() if k != "location"} == {k: v for k, v in b.items() if k != "location"}
            assert (Vector(b["location"]) - Vector(a["location"])).length < 10, "Grip socket moved outside the palm"
        else:
            assert a == b, f"{a['name']}: unrelated socket changed"
    return actual


def check_one(name, root, profile, contract, previous):
    target = root / "out" / name
    blend = target / f"{name}.blend"
    fbx = target / f"SK_{name}_Torso.fbx"
    assert blend.is_file() and fbx.is_file(), f"{name}: missing Blender or FBX file"
    manifest = verify_sockets(name, root)
    bones, parts, old_faces, old_bad_edges, modifiers, atlases = source_snapshot(name)
    arm, torso = open_character(blend, name)
    rotations = verify_bones(arm, bones, contract, previous)
    actual_parts = {obj.name: part_signature(obj) for obj in bpy.context.scene.objects
                    if obj.type == "MESH" and obj != torso}
    assert actual_parts == parts, f"{name}: a non-Torso mesh changed"
    assert modifiers == [(m.name, m.type, m.use_deform_preserve_volume if m.type == "ARMATURE" else None)
                         for m in torso.modifiers], f"{name}: Torso skinning settings changed"
    for mat in torso.data.materials:
        if mat.name in atlases:
            hashes = tuple(sha256(n.image.packed_file.data).hexdigest()
                           for n in mat.node_tree.nodes
                           if n.type == "TEX_IMAGE" and n.image and n.image.packed_file)
            assert hashes == atlases[mat.name], f"{name}: original atlas was overwritten"
    skin = source_image(torso.data.materials[f"M_{name}_Skin"], {})
    assert np.max(np.abs(skin[:, :, :3] * 255 - CHEEK_SRGB[name])) < 1.01, f"{name}: skin palette mismatch"
    for obj in bpy.context.scene.objects:
        if obj.type == "MESH" and obj.find_armature() == arm:
            max_error = max(abs(sum(g.weight for g in v.groups) - 1.0) for v in obj.data.vertices)
            assert max_error < .00015, f"{obj.name}: non-normalized vertex ({max_error:.6f})"
    new_bad_edges = edge_defects(torso.data) - old_bad_edges
    assert not new_bad_edges, f"{name}: {sum(new_bad_edges.values())} new open/non-manifold edges"
    frames = {side: Wrist.from_weld(arm, torso, side, FITS[name]) for side in "rl"}
    old_removed = audit_torso(torso, old_faces, frames, name)
    hands = [hand_geometry(name, torso, frame, old_removed[side], profile)
             for side, frame in frames.items()]
    check_fbx(fbx, arm, torso)
    action = bpy.data.actions.get("A_Farmer_Grip")
    assert action and action.use_fake_user and tuple(action.frame_range) == (1., 1.)
    arm.animation_data_create().action = action
    bpy.context.scene.frame_set(1)
    axe, transform = load_axe()
    clearance = grip_clearance(torso, manifest, axe, transform)
    assert all(gap > -.035 and pairs == 0 and contacts > 0 and self_pairs == 0
               and max(digits.values()) < .25
               for gap, pairs, contacts, self_pairs, digits in clearance.values()), (
        f"{name}: non-contact or handle intersection {clearance}")
    stuck = max(v for stats in clearance.values() for v in stats[4].values())
    print(f"{name}: " + " | ".join(hands) +
          f" | grip min {min(x[0] for x in clearance.values()):.2f} cm, largest digit gap {stuck:.2f} cm",
          flush=True)
    return rotations


def check_animation(root):
    arm, _torso = open_character(root / "out" / "YoungFarmer" / "YoungFarmer.blend", "YoungFarmer")
    apply_grip(arm, json.loads(arm["t019_grip"]))
    target = root / "out" / "A_Farmer_Grip.fbx"
    assert target.is_file()
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.fbx(filepath=str(target), use_anim=True)
    imported, = set(bpy.context.scene.objects) - before
    assert imported.type == "ARMATURE" and set(imported.data.bones.keys()) == set(arm.data.bones.keys())
    action = imported.animation_data.action if imported.animation_data else None
    assert action is not None and abs(action.frame_range[1] - action.frame_range[0]) < .001, (
        "Grip FBX did not round-trip as a single-frame action")
    bpy.context.scene.frame_set(round(action.frame_range[0]))
    for digit in DIGITS:
        for side in "rl":
            for section in (1, 2, 3):
                name = bone_name(digit, section, side)
                a, b = [rig.matrix_world @ rig.pose.bones[name].head for rig in (arm, imported)]
                assert (a - b).length < .025, f"Grip FBX moved {name}: {(a - b).length:.3f} cm"
    print("A_Farmer_Grip.fbx: one frame and both finger-chain poses preserved", flush=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = Path(args[0]).resolve() if args else ROOT
    names = args[1:] or CHARACTERS
    profiles = source_profile()
    bpy.ops.wm.open_mainfile(filepath=str(UE_SOURCE / "Farmer.blend"))
    arm, = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    contract = set(arm.data.bones.keys())
    common = None
    for character in names:
        common = check_one(character, root, profiles, contract, common)
    if "YoungFarmer" in names:
        check_animation(root)
    print(f"PASS: {len(names)} Blender/FBX pairs, {2 * len(names)} hands, unchanged body bones and parts.")
