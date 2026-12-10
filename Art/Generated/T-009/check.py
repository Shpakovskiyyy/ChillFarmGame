"""Compare the draft characters with their production Blender files."""
import json
import math
import sys
from collections import Counter
from pathlib import Path

import bpy
from mathutils.kdtree import KDTree


def matrices_close(a, b, tolerance=0.0001):
    return max(abs(x - y) for row_a, row_b in zip(a, b) for x, y in zip(row_a, row_b)) <= tolerance


def snapshot(directory, character):
    bpy.ops.wm.open_mainfile(filepath=str(directory / f"{character}.blend"))
    scene = bpy.context.scene
    armature, = [obj for obj in scene.objects if obj.type == "ARMATURE"]
    bones = {b.name: (b.parent.name if b.parent else None, b.matrix_local.copy(), b.length, b.use_deform)
             for b in armature.data.bones}
    parts = {}
    hat, = [obj for obj in scene.objects if obj.type == "MESH" and obj.name.startswith("SM_")]
    hat_data = (hat.name, hat.matrix_world.copy(), [s.material.name for s in hat.material_slots],
                [v.co.copy() for v in hat.data.vertices], [tuple(p.vertices) for p in hat.data.polygons])
    for obj in scene.objects:
        if obj.type != "MESH" or obj == hat:
            continue
        mesh = obj.data
        mesh.calc_loop_triangles()
        edge_uses = Counter(tuple(sorted(key)) for p in mesh.polygons for key in p.edge_keys)
        boundary = [(mesh.vertices[a].co.copy(), mesh.vertices[b].co.copy())
                    for (a, b), count in edge_uses.items() if count == 1]
        bad = []
        maximum = 0
        group_names = {g.index: g.name for g in obj.vertex_groups}
        for v in mesh.vertices:
            weights = [g for g in v.groups if g.weight > 0.0]
            maximum = max(maximum, len(weights))
            if (not 1 <= len(weights) <= 4 or abs(sum(g.weight for g in weights) - 1.0) > 0.0002
                    or any(group_names[g.group] not in bones for g in weights)):
                bad.append(v.index)
        parts[obj.name] = (len(mesh.loop_triangles), boundary, bad, maximum,
                           [s.material.name for s in obj.material_slots],
                           sum(count > 2 for count in edge_uses.values()))
    sockets = json.loads((directory / "sockets.json").read_text())
    return armature.matrix_world.copy(), bones, parts, hat_data, sockets


def new_boundaries(before, after):
    """Match both endpoints of every remaining open edge, independent of vertex indices."""
    if not before:
        return len(after)
    tree = KDTree(2 * len(before))
    for i, (a, b) in enumerate(before):
        tree.insert(a, 2 * i)
        tree.insert(b, 2 * i + 1)
    tree.balance()
    matched = set()
    unmatched = 0
    epsilon = 0.001  # cm, accommodates file and armature float roundoff
    for a, b in after:
        candidates = [index // 2 for _, index, _ in tree.find_range(a, epsilon)
                      if index // 2 not in matched
                      and (before[index // 2][1 - index % 2] - b).length <= epsilon]
        if candidates:
            matched.add(candidates[0])
        else:
            unmatched += 1
    return unmatched


def check(before_path, after_path, character):
    before = snapshot(before_path, character)
    after = snapshot(after_path, character)
    old_matrix, old_bones, old_parts, old_hat, old_sockets = before
    matrix, bones, parts, hat, sockets = after
    assert matrices_close(old_matrix, matrix)
    assert old_bones.keys() == bones.keys()
    for name, (parent, rest, length, deform) in bones.items():
        old_parent, old_rest, old_length, old_deform = old_bones[name]
        assert parent == old_parent and deform == old_deform, name
        assert matrices_close(old_rest, rest) and abs(length - old_length) <= 0.0001, name
    assert old_parts.keys() == parts.keys() == {f"SK_{character}_{slot}" for slot in ("Head", "Torso", "Legs", "Feet")}
    assert old_hat[0] == hat[0] and matrices_close(old_hat[1], hat[1]) and old_hat[2:] == hat[2:], "Hat changed"

    assert old_sockets["space"] == sockets["space"] and old_sockets["height_cm"] == sockets["height_cm"]
    old_points = {socket["name"]: socket for socket in old_sockets["sockets"]}
    points = {socket["name"]: socket for socket in sockets["sockets"]}
    assert old_points.keys() == points.keys()
    worst_socket = 0
    for name, point in points.items():
        old = old_points[name]
        assert point["bone"] == old["bone"] and point["axes"].keys() == old["axes"].keys(), name
        for axis in point["axes"]:
            assert math.dist(point["axes"][axis], old["axes"][axis]) <= 0.0002, (name, axis)
        for vector in ("location", "bone_head"):
            worst_socket = max(worst_socket, math.dist(point[vector], old[vector]))
    assert worst_socket <= 0.5, worst_socket

    rows, failures = [], []
    for name, (new_count, new_boundary, bad, maximum, slots, nonmanifold) in sorted(parts.items()):
        old_count, old_boundary, _, _, old_slots, old_nonmanifold = old_parts[name]
        new_open = new_boundaries(old_boundary, new_boundary)
        delta = (new_count / old_count - 1) * 100
        assert slots == old_slots, name
        rows.append(f"{name.rsplit('_', 1)[-1]} {old_count}->{new_count} ({delta:+.2f}%), "
                    f"open {len(old_boundary)}->{len(new_boundary)} ({new_open} new), {maximum} influences")
        if abs(delta) > 3 or new_open or bad or nonmanifold > old_nonmanifold:
            failures.append(f"{name}: {len(bad)} invalid weights, {new_open} new edges, "
                            f"{nonmanifold - old_nonmanifold:+} non-manifold, {delta:+.2f}%")
    for row in rows:
        print(row)
    assert not failures, "; ".join(failures)
    print(f"PASS {character}, {len(bones)} bones, {len(points)} sockets, max shift {worst_socket:.3f} cm")


if __name__ == "__main__":
    before_path, after_path, character = sys.argv[sys.argv.index("--") + 1:]
    check(Path(before_path).resolve(), Path(after_path).resolve(), character)
