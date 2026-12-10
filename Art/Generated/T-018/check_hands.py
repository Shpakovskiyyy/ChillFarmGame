"""Verify the twelve fitted hand surfaces and the preserved source assets."""

from collections import Counter, defaultdict
from hashlib import sha256
from pathlib import Path
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import CHARACTERS, ROOT, hand_socket, open_character, source_file
from hands import FITS, Wrist
from master import DIGITS, PALM_JOIN, cartesian, pose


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


def source_snapshot(name):
    arm, torso = open_character(source_file(name), name)
    parts = {obj.name: part_signature(obj) for obj in bpy.context.scene.objects
             if obj.type == "MESH" and obj != torso}
    return bone_signature(arm), parts, face_records(torso), edge_defects(torso.data)


def is_wrist_region(points, frame, allow_crossing):
    local = [frame.xyz(Vector(v)) for v in points]
    if allow_crossing and max(q.y for q in local) < -0.001:
        return False
    low = -7.0 if allow_crossing else -0.02
    return all(low < q.y < 27.0 and abs(q.x) < 14.0 and abs(q.z) < 13.0 for q in local)


def audit_torso(torso, originals, wrists):
    output = face_records(torso)
    old_removed = defaultdict(list)
    for face, old in originals.items():
        if face not in output:
            regions = [side for side, frame in wrists.items() if is_wrist_region(face, frame, True)]
            assert len(regions) == 1, f"Source torso face missing outside the wrist or hand: {face}"
            old_removed[regions[0]].extend(face)
            continue
        current = output[face]
        assert old[:2] == current[:2], "A preserved torso face changed material or smooth shading"
        for (old_uv, old_w, old_n), (uv, weights, normal) in zip(old[2], current[2]):
            assert np.allclose(old_uv, uv, atol=1e-5, rtol=0), "A preserved torso UV changed"
            assert weights == old_w, "A preserved torso vertex changed weights"
            assert np.linalg.norm(np.array(old_n) - normal) < 0.018, "A preserved torso normal changed"
    for face in output.keys() - originals.keys():
        material = output[face][0]
        if material.endswith(("_Skin_R", "_Skin_L")):
            frame = wrists[material[-1].lower()]
            assert is_wrist_region(face, frame, False), "Hand triangle extends onto the forearm"
        else:
            assert any(is_wrist_region(face, frame, True)
                       and sum(abs(frame.xyz(Vector(v)).y) < 0.0001 for v in face) >= 1
                       for frame in wrists.values()), "A face changed away from the wrist seam"
    return old_removed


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


def digit_sections(points, triangles, title):
    """Trace four finger sections together and each digit near its tip."""
    gap = float("inf")
    for level in (12.52, 12.82, 13.11):
        loops = section_loops(points, triangles, 1, level)
        assert len(loops) == 4, f"{title}: {len(loops)} loops at the four-finger section {level}"
        gap = min(gap, *(loop_gap(a, b) for i, a in enumerate(loops) for b in loops[i + 1:]))
    for name, (start, end, *_) in DIGITS.items():
        first = {"thumb": 0.68, "pinky": 0.53}.get(name, 0.40)
        fractions = np.linspace(first, 1.10, 6)
        start, end = np.array(start), np.array(end)
        centres = cartesian(pose(start + fractions[:, None] * (end - start)))
        axis = 0 if name == "thumb" else 1
        if name == "thumb":
            # Use a plane across the thumb axis, so the thenar pad and index
            # stay distinguishable where an X-only slice would miss them.
            direction = centres[-1] - centres[0]
            direction /= np.linalg.norm(direction)
            across = np.cross(direction, (0, 0, 1))
            across /= np.linalg.norm(across)
            basis = np.stack((direction, across, np.cross(direction, across)), axis=1)
            sections, centres = points @ basis, centres @ basis
        else:
            sections = points
        for centre, fraction in zip(centres, fractions):
            loops = section_loops(sections, triangles, axis, centre[axis])
            projected = np.delete(centre, axis)
            own = [i for i, loop in enumerate(loops) if inside_loop(projected, loop)]
            assert len(own) == 1, f"{title}: {name} has no loop at {fraction:.0%}"
            digit = loops.pop(own[0])
            assert np.ptp(digit, axis=0).max() < 5.2, (
                f"{title}: {name} section shares the palm or another digit at {fraction:.0%}")
            for other in loops:
                assert not inside_loop(other[0], digit), f"{title}: nested loop in {name}"
                gap = min(gap, loop_gap(digit, other))
    assert gap > 0.055, f"{title}: digit contours touch or nearly touch ({gap:.3f} cm)"
    return gap


def hand_geometry(name, torso, frame, old_removed):
    mesh = torso.data
    side = frame.side
    title = f"{name} {side}"
    material = mesh.materials.find(f"M_{name}_Skin_{side.upper()}")
    assert material >= 0, f"{title}: fitted skin material missing"
    uses = edge_use(mesh)
    border = [(a, b) for (a, b), labels in uses.items() if material in labels and any(l != material for l in labels)]
    degree = Counter(v for e in border for v in e)
    assert border and set(degree.values()) == {2}, f"{title}: wrist weld is open or branched"
    connected = {border[0][0]}
    pending = list(connected)
    by_vertex = defaultdict(list)
    for a, b in border:
        by_vertex[a].append(b)
        by_vertex[b].append(a)
    while pending:
        for v in by_vertex[pending.pop()]:
            if v not in connected:
                connected.add(v)
                pending.append(v)
    assert len(connected) == len(degree), f"{title}: multiple wrist weld loops"
    verts = mesh.vertices
    ring = [border[0][0]]
    previous, current = ring[0], border[0][1]
    while current != ring[0]:
        ring.append(current)
        previous, current = current, next(v for v in by_vertex[current] if v != previous)
    frame.anchor([verts[v].co for v in ring])
    mesh.calc_loop_triangles()
    triangles = np.array([tuple(t.vertices) for t in mesh.loop_triangles if t.material_index == material])
    assert 1500 <= len(triangles) <= 3500, f"{title}: {len(triangles)} triangles outside budget"
    assert all(len(labels) == 2 for labels in uses.values() if material in labels), f"{title}: non-manifold hand edge"
    indices = sorted(set(triangles.flat))
    local = np.zeros((len(verts), 3))
    local[indices] = [tuple(frame.xyz(verts[i].co)) for i in indices]
    hand_group = torso.vertex_groups[frame.hand.name].index
    for i in indices:
        if local[i, 1] > PALM_JOIN + 0.001:
            assert any(g.group == hand_group and g.weight > 0.9999 for g in verts[i].groups), (
                f"{title}: a palm or digit vertex is not driven by the hand bone")
    positions = np.array([tuple(v.co) for v in verts])
    positions_by_face = positions[triangles]
    edge_vectors = positions_by_face - np.roll(positions_by_face, 1, axis=1)
    area = np.linalg.norm(np.cross(edge_vectors[:, 0], edge_vectors[:, 1]), axis=1)
    min_altitude = min(area / np.linalg.norm(edge_vectors, axis=2).max(1))
    assert min_altitude > 1e-4 and area.min() > 1e-7, f"{title}: zero-area hand triangle"
    tree = BVHTree.FromPolygons(positions.tolist(), triangles.tolist(), all_triangles=True)
    membership = [set(triangle) for triangle in triangles]
    intersections = [(a, b) for a, b in tree.overlap(tree)
                     if a < b and membership[a].isdisjoint(membership[b])]
    assert not intersections, f"{title}: {len(intersections)} self-intersecting triangle pairs"
    gap = digit_sections(local, triangles, title) * frame.fit.scale * min(frame.fit.width, frame.fit.depth)
    new_width = np.ptp(positions[indices] @ np.array(frame.across))
    old_points = np.array(old_removed)
    old_points = old_points[(old_points - np.array(frame.origin)) @ np.array(frame.along) >= -1e-5]
    old_width = np.ptp(old_points @ np.array(frame.across))
    assert new_width <= 1.10 * old_width + 0.0001, f"{title}: draft is wider than source ({new_width:.2f} > {old_width * 1.10:.2f})"
    length = max(local[indices, 1]) * frame.fit.scale
    old_length = max((old_points - np.array(frame.origin)) @ np.array(frame.along))
    assert 0.82 * old_length <= length <= old_length + 0.1, f"{title}: {length:.2f} cm vs {old_length:.2f} cm"
    socket = hand_socket(name, side)
    palm = frame.xyz(torso.matrix_world.inverted() @ Vector(socket["location"]))
    assert abs(palm.x) < 3.5 and 3.3 < palm.y < 11.0 and -0.6 < palm.z < 4.7, f"{title}: socket misses the palm"
    return f"{side.upper()} {len(triangles)} tri, {length:.1f} x {new_width:.1f} cm, gap >= {gap:.2f} cm, shortest altitude {min_altitude:.3f} cm"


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
    assert len(copy.data.vertices) == len(torso.data.vertices), f"{path.name}: FBX vertex count differs"
    assert len(copy.data.polygons) == len(torso.data.polygons), f"{path.name}: FBX face count differs"
    for a, b in zip(torso.data.vertices, copy.data.vertices):
        assert (torso.matrix_world @ a.co - copy.matrix_world @ b.co).length < 0.0002, (
            f"{path.name}: FBX vertex moved")
        assert groups(torso, a) == groups(copy, b), f"{path.name}: FBX skin weights differ"


def check_one(name, root):
    target = root / "out" / name
    blend = target / f"{name}.blend"
    fbx = target / f"SK_{name}_Torso.fbx"
    assert blend.is_file() and fbx.is_file(), f"{name}: missing Blender or FBX file"
    with fbx.open("rb") as stream:
        assert stream.read(20) == b"Kaydara FBX Binary  ", f"{name}: invalid FBX header"
    sockets = target / "sockets.json"
    assert sockets.read_bytes() == source_file(name).with_name("sockets.json").read_bytes(), (
        f"{name}: socket manifest changed")
    bones, parts, old_faces, old_bad_edges = source_snapshot(name)
    arm, torso = open_character(blend, name)
    assert bone_signature(arm) == bones, f"{name}: skeleton or rest pose changed"
    actual_parts = {obj.name: part_signature(obj) for obj in bpy.context.scene.objects
                    if obj.type == "MESH" and obj != torso}
    assert actual_parts == parts, f"{name}: a non-Torso mesh changed"
    for obj in bpy.context.scene.objects:
        if obj.type == "MESH" and obj.find_armature() == arm:
            max_error = max(abs(sum(g.weight for g in v.groups) - 1.0) for v in obj.data.vertices)
            assert max_error < 0.00015, f"{obj.name}: unweighted or non-normalized vertex ({max_error:.6f})"
    new_bad_edges = edge_defects(torso.data) - old_bad_edges
    assert not new_bad_edges, f"{name}: {sum(new_bad_edges.values())} new open/non-manifold edges"
    frames = {side: Wrist(arm, torso, side, FITS[name]) for side in "rl"}
    old_removed = audit_torso(torso, old_faces, frames)
    hands = [hand_geometry(name, torso, frame, old_removed[side]) for side, frame in frames.items()]
    check_fbx(fbx, arm, torso)
    print(f"{name}: " + " | ".join(hands), flush=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = Path(args[0]).resolve() if args else ROOT
    names = args[1:] or CHARACTERS
    for character in names:
        check_one(character, root)
    print(f"PASS: {len(names)} Blender/FBX pairs, {2 * len(names)} hands, unchanged rigs and non-Torso meshes.")
