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
from hands import DIGITS, FITS, Wrist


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
    low = -7.0 if allow_crossing else -0.02
    return all(low < q.y < 27.0 and abs(q.x) < 14.0 and abs(q.z) < 13.0 for q in local)


def audit_torso(torso, originals, wrists):
    output = face_records(torso)
    old_removed = defaultdict(list)
    for face, old in originals.items():
        if face not in output:
            regions = [side for side, frame in wrists.items()
                       if is_wrist_region(face, frame, True)
                       and max(frame.xyz(Vector(v)).y for v in face) >= -0.0001]
            assert len(regions) == 1, f"Source torso face missing outside the wrist or hand: {face}"
            old_removed[regions[0]].extend(face)
            continue
        current = output[face]
        assert old[:2] == current[:2], "A preserved torso face changed material or smooth shading"
        for point, (old_uv, old_w, old_n), (uv, weights, normal) in zip(face, old[2], current[2]):
            assert np.allclose(old_uv, uv, atol=1e-5, rtol=0), "A preserved torso UV changed"
            assert weights == old_w, "A preserved torso vertex changed weights"
            delta = np.linalg.norm(np.array(old_n) - normal)
            assert delta < 0.018, (f"A preserved torso normal changed at {point} by {delta:.5f}: "
                                   f"{old_n} → {normal}")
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
    gap = float("inf")
    for name, controls in DIGITS.items():
        controls = np.array(controls)
        axis = 0 if name == "thumb" else 1
        start = controls[1 if name == "thumb" else 0, axis]
        tip = controls[-1, axis] + controls[-1, 3]
        for fraction in (0.405, 0.501, 0.595, 0.703, 0.809, 0.905, 0.961):
            level = start + (tip - start) * fraction
            loops = section_loops(points, triangles, axis, level)
            centre = np.array([np.interp(level, controls[:, axis], controls[:, i])
                               for i in range(3) if i != axis])
            own = [i for i, loop in enumerate(loops) if inside_loop(centre, loop)]
            assert len(own) == 1, f"{title}: {name} has no distinct loop at {fraction:.0%}"
            digit = loops.pop(own[0])
            for other in loops:
                assert not inside_loop(other[0], digit), f"{title}: nested loop in {name}"
                gap = min(gap, loop_gap(digit, other))
            if axis == 1:
                for other_name, others in DIGITS.items():
                    if other_name in (name, "thumb"):
                        continue
                    others = np.array(others)
                    if level < others[-1, 1] + others[-1, 3] * 0.9:
                        neighbor = np.array([np.interp(level, others[:, 1], others[:, i]) for i in (0, 2)])
                        assert not inside_loop(neighbor, digit), (
                            f"{title}: {name} and {other_name} share a section at {fraction:.0%}")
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
    assert 800 <= len(triangles) <= 3000, f"{title}: {len(triangles)} triangles outside budget"
    assert all(len(labels) == 2 for labels in uses.values() if material in labels), f"{title}: non-manifold hand edge"
    indices = sorted(set(triangles.flat))
    local = np.zeros((len(verts), 3))
    local[indices] = [tuple(frame.xyz(verts[i].co)) for i in indices]
    positions = np.array([tuple(verts[i].co) for i in range(len(verts))])
    area = np.linalg.norm(np.cross(positions[triangles[:, 1]] - positions[triangles[:, 0]],
                                   positions[triangles[:, 2]] - positions[triangles[:, 0]]), axis=1)
    assert area.min() > 1e-7, f"{title}: zero-area hand triangle"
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
    assert new_width <= old_width + 0.04, f"{title}: draft is wider than source ({new_width:.2f} > {old_width:.2f})"
    length = max(local[indices, 1]) * frame.fit.scale
    old_length = max((old_points - np.array(frame.origin)) @ np.array(frame.along))
    assert 0.82 * old_length <= length <= old_length + 0.1, f"{title}: {length:.2f} cm vs {old_length:.2f} cm"
    socket = hand_socket(name, side)
    palm = frame.xyz(torso.matrix_world.inverted() @ Vector(socket["location"]))
    assert abs(palm.x) < 3.5 and 3.3 < palm.y < 11.0 and -0.6 < palm.z < 4.7, f"{title}: socket misses the palm"
    return f"{side.upper()} {len(triangles)} tri, {length:.1f}×{new_width:.1f} cm, gap ≥{gap:.2f} cm"


def check_fbx(path, name, arm):
    from io_scene_fbx import parse_fbx

    root, _ = parse_fbx.parse(str(path))
    objects = next(element for element in root.elems if element.id == b"Objects")
    models = [element for element in objects.elems if element.id == b"Model"]
    mesh_names = [m.props[1].split(b"\0")[0].decode() for m in models if m.props[-1] == b"Mesh"]
    bone_names = {m.props[1].split(b"\0")[0].decode() for m in models if m.props[-1] == b"LimbNode"}
    assert mesh_names == [f"SK_{name}_Torso"], f"{name}: FBX mesh selection is wrong"
    assert bone_names == set(arm.data.bones.keys()), f"{name}: FBX skeleton differs from the blend"
    for side in "LR":
        image = f"M_{name}_Skin_{side}_BaseColor.png".encode()
        videos = [e for e in objects.elems if e.id == b"Video" and image in e.props[1]]
        assert any(c.id == b"Content" and c.props and c.props[0]
                   for e in videos for c in e.elems), f"{name}: skin {side} is missing from the FBX"


def check_one(name, root):
    target = root / "out" / name
    blend = target / f"{name}.blend"
    fbx = target / f"SK_{name}_Torso.fbx"
    assert blend.is_file() and fbx.is_file(), f"{name}: missing Blender or FBX file"
    bones, parts, old_faces, old_bad_edges = source_snapshot(name)
    arm, torso = open_character(blend, name)
    assert bone_signature(arm) == bones, f"{name}: skeleton or rest pose changed"
    check_fbx(fbx, name, arm)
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
    print(f"{name}: " + " | ".join(hands), flush=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = Path(args[0]).resolve() if args else ROOT
    names = args[1:] or CHARACTERS
    failures = []
    for character in names:
        try:
            check_one(character, root)
        except AssertionError as error:
            failures.append(character)
            print(f"FAIL {character}: {error}", flush=True)
    if failures:
        raise RuntimeError(f"Geometry verification failed for {', '.join(failures)}")
    print(f"PASS: {len(names)} Blender/FBX pairs, {2 * len(names)} hands, unchanged rigs and non-Torso meshes.")
