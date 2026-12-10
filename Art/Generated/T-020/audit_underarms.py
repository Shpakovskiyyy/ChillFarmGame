"""Build and compare pipeline stages with or without the underarm repair."""

import hashlib
import json
import sys
from collections import Counter
from math import radians
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree


ROOT = Path(__file__).resolve().parent
VERTEX_TAG = "UnderarmAuditVertex"
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools"))
import farmer_bridges
import farmer_grip
import farmer_hands
import farmer_palms
import farmer_parts


def snapshot(part):
    mesh = part.data
    fields = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get("co", fields)
    digest = hashlib.sha256(fields.tobytes())
    for face in mesh.polygons:
        digest.update(np.array(face.vertices, np.int32).tobytes())
    coords = [tuple(round(c, 4) for c in v.co) for v in mesh.vertices]
    topology = sorted(tuple(sorted(coords[i] for i in p.vertices)) for p in mesh.polygons)
    geometry = hashlib.sha256(repr(topology).encode()).hexdigest()[:16]
    return [len(mesh.vertices), len(mesh.polygons), digest.hexdigest()[:16], geometry]


def cuff_triangles(torso):
    arm = torso.find_armature()
    mesh = torso.data
    mesh.calc_loop_triangles()
    centers = [torso.matrix_world @ face.center for face in mesh.polygons]
    counts = {}
    for side in "lr":
        elbow, wrist = farmer_palms.forearm(arm, side)
        axis = (wrist - elbow).normalized()
        cuff = set()
        for i, center in enumerate(centers):
            offset = center - elbow
            station = offset.dot(axis)
            if -5. < station < 8. and (offset - axis * station).length < 13.:
                cuff.add(i)
        counts[side] = sum(t.polygon_index in cuff for t in mesh.loop_triangles)
    return counts


def diagnose(torso):
    """Run the membrane criterion before the production wrist pass, with face locations."""
    mesh = torso.data
    arm = torso.find_armature()
    key = [tuple(round(c, 3) for c in v.co) for v in mesh.vertices]
    incident = Counter(tuple(sorted((key[a], key[b]))) for f in mesh.polygons for a, b in f.edge_keys if key[a] != key[b])
    world = np.array([tuple(torso.matrix_world @ v.co) for v in mesh.vertices])
    edges = np.array([e for f in mesh.polygons for e in f.edge_keys])
    face_ids = np.array([f.index for f in mesh.polygons for _ in f.edge_keys])
    dist = np.linalg.norm(world[edges[:, 0]] - world[edges[:, 1]], axis=1)
    mesh.calc_loop_triangles()
    patch = {p.index for p in mesh.polygons if "_Underarm" in mesh.materials[p.material_index].name}
    triangles = [tuple(t.vertices) for t in mesh.loop_triangles if t.polygon_index in patch]
    surface = BVHTree.FromPolygons(world, triangles, all_triangles=True) if triangles else None
    print(f"Geometric open edges: {sum(count == 1 for count in incident.values())}", flush=True)
    for side in "lr":
        ids = {g.index for g in torso.vertex_groups
               if g.name in (f"upperarm_{side}", f"lowerarm_{side}", f"hand_{side}")
               or (g.name.endswith(f"_{side}") and g.name.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky"))}
        share = np.array([sum(g.weight for g in v.groups if g.group in ids) / max(sum(g.weight for g in v.groups), 1e-8)
                          for v in mesh.vertices])
        head = arm.matrix_world @ arm.data.bones[f"upperarm_{side}"].head_local
        elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
        ceiling = elbow.z + (head.z - elbow.z) * .2
        eligible = np.array([f.center.z < ceiling for f in mesh.polygons])[face_ids]
        found = set()
        for angle in (50, -50):
            turn = np.array(Matrix.Rotation(radians(angle), 3, "X"))
            posed = world + share[:, None] * ((world - head) @ (turn.T - np.eye(3)))
            length = np.linalg.norm(posed[edges[:, 0]] - posed[edges[:, 1]], axis=1)
            found.update(face_ids[eligible & (length > 3) & (length > 2.2 * np.maximum(dist, .3))])
        centers = [tuple(round(c, 2) for c in mesh.polygons[i].center) for i in sorted(found)]
        counts = Counter(mesh.materials[mesh.polygons[i].material_index].name for i in found)
        print(f"Stretched {side} ({len(found)}): {counts}, centers {centers[:12]}", flush=True)
        if centers:
            print(f"Stretched {side} bounds: {np.min(centers, axis=0)} to {np.max(centers, axis=0)}", flush=True)
            for idx in sorted(found)[:6]:
                face = mesh.polygons[idx]
                print("    ", [(tuple(round(float(c), 2) for c in world[i]), round(float(share[i]), 3),
                                round(surface.find_nearest(world[i])[3], 2) if surface else None)
                               for i in face.vertices])


def compare_outputs():
    for name in ("YoungFarmer", "GirlFarmer", "BeardedFarmer"):
        def load(version):
            bpy.ops.wm.open_mainfile(filepath=str(ROOT / "out" / version / f"{name}.blend"))
            return {k: bpy.context.scene.objects[f"SK_{name}_{k}"] for k in ("Head", "Legs", "Feet", "Torso")}

        before = load(f"before_{name}")
        point_trees = {}
        for part in ("Head", "Legs", "Feet"):
            vertices = before[part].data.vertices
            tree = KDTree(len(vertices))
            for v in vertices:
                tree.insert(v.co, v.index)
            tree.balance()
            point_trees[part] = tree
        after = load(name)
        for part, tree in point_trees.items():
            distances = [tree.find(v.co)[2] for v in after[part].data.vertices]
            print(f"{name} {part}: {sum(d > 1e-6 for d in distances)} vertices > 1e-6 cm, max {max(distances):.7f} cm",
                  flush=True)
        mesh = after["Torso"].data
        is_patch = lambda poly: "_Underarm" in mesh.materials[poly.material_index].name
        verts = {i for face in mesh.polygons if is_patch(face) for i in face.vertices}
        key = [tuple(round(c, 3) for c in v.co) for v in mesh.vertices]
        all_edges = Counter()
        patch_edges = set()
        for face in mesh.polygons:
            for a, b in face.edge_keys:
                if key[a] == key[b]:
                    continue
                edge = tuple(sorted((key[a], key[b])))
                all_edges[edge] += 1
                if is_patch(face):
                    patch_edges.add(edge)
        print(f"{name}: {sum(all_edges[e] == 1 for e in patch_edges)} open patch edges; "
              f"max patch influences {max(sum(g.weight > 1e-5 for g in mesh.vertices[i].groups) for i in verts)}",
              flush=True)


def original_vertices(torso, coords, weights, uv, ids):
    mesh = torso.data
    layer = mesh.uv_layers.active.uv
    indexed = {}
    for face in mesh.polygons:
        for loop, i in zip(face.loop_indices, face.vertices):
            point = tuple(round(v, 5) for v in layer[loop].vector)
            indexed.setdefault(i, set()).add(point)
    for i, vertex in enumerate(mesh.vertices):
        coords[i] = tuple(torso.matrix_world @ vertex.co)
        weights[i] = {torso.vertex_groups[group.group].name: group.weight
                      for group in vertex.groups if group.weight > 1e-6}
        uv[i] = sorted(indexed.get(i, ()))
    id_layer = mesh.attributes.get(VERTEX_TAG)
    if id_layer:
        id_layer.data.foreach_get("value", ids)


def tag_original_vertices(torso, baseline, save_base):
    mesh = torso.data
    tag = mesh.attributes.new(VERTEX_TAG, "INT", "POINT")
    count = len(mesh.vertices)
    if save_base:
        tag.data.foreach_set("value", np.arange(1, count + 1, dtype=np.int32))
        return
    rows = json.loads(baseline.read_text())
    keys, values = zip(*rows.items())
    reference_uv = [set(map(tuple, row[2])) for row in values]
    tree = KDTree(len(values))
    for i, (point, _, _) in enumerate(values):
        tree.insert(point, i)
    tree.balance()
    coords = np.empty((count, 3), np.float32)
    uv = [None] * count
    ids = np.zeros(count, np.int32)
    original_vertices(torso, coords, [None] * count, uv, ids)
    candidates = []
    for vertex, point in enumerate(coords):
        for _, i, distance in tree.find_range(point, .015):
            overlap = bool(reference_uv[i].intersection(uv[vertex]))
            candidates.append((not overlap, distance, vertex, i))
    matched = set()
    for _, _, vertex, i in sorted(candidates):
        if not ids[vertex] and i not in matched:
            ids[vertex] = int(keys[i])
            matched.add(i)
    print(f"Matched {len(matched)} of {count} original torso vertices to same-tool baseline", flush=True)
    tag.data.foreach_set("value", ids)


def measure(torso, baseline, source, save_base, original=None):
    mesh = torso.data
    n = len(mesh.vertices)
    coords = np.empty((n, 3), np.float32)
    weights = [None] * n
    uv = [None] * n
    ids = np.zeros(n, np.int32)
    original_vertices(torso, coords, weights, uv, ids)
    grouped = {}
    for i, key in enumerate(ids):
        if key > 0:
            grouped.setdefault(str(key), []).append(i)

    def matching(indices, point, uv_ref):
        if not indices:
            return None
        ref_uv = set(map(tuple, uv_ref))
        return min(indices, key=lambda i: (not bool(ref_uv & set(uv[i])), np.linalg.norm(coords[i] - point)))

    if save_base:
        prior = json.loads(original.read_text()) if original else None
        rows = {}
        for key, indices in grouped.items():
            index = indices[0]
            if prior and key in prior:
                point, _, uv_ref = prior[key]
                index = matching(indices, point, uv_ref)
            rows[key] = [coords[index].tolist(), weights[index], uv[index]]
        baseline.write_text(json.dumps(rows))
        return {}
    ref = json.loads(baseline.read_text())
    patch = {p.index for p in mesh.polygons if "_Underarm" in mesh.materials[p.material_index].name}
    mesh.calc_loop_triangles()
    triangles = [tuple(t.vertices) for t in mesh.loop_triangles if t.polygon_index in patch]
    tree = BVHTree.FromPolygons(coords, triangles, all_triangles=True)
    stats = {kind: [] for kind in ("position", "weights", "uv", "any", "removed", "knot_change", "knot_removed",
                                   "tassel_change", "tassel_removed")}
    for key, (point, w, u) in ref.items():
        distance = tree.find_nearest(Vector(point))[3]
        region = source.get(key)
        i = matching(grouped.get(key, []), point, u)
        if i is None:
            stats["removed"].append(distance)
            if region:
                stats[f"{region}_removed"].append(distance)
            continue
        position_changed = float(np.linalg.norm(coords[i] - point)) > .001
        weights_changed = any(abs(w.get(g, 0) - weights[i].get(g, 0)) > .0001
                              for g in w.keys() | weights[i].keys())
        # A retained original corner may lose some incident faces, but adding a different
        # UV value at the vertex is a UV change. Subdivision can introduce small UV rounding.
        uv_changed = any(not any(max(abs(a - c), abs(b - d)) <= .00005 for c, d in reference_uv)
                         for corners, reference_uv in ((uv[i], u), (u, uv[i])) for a, b in corners)
        for kind, changed in (("position", position_changed), ("weights", weights_changed), ("uv", uv_changed)):
            if changed:
                stats[kind].append(distance)
        if position_changed or weights_changed or uv_changed:
            stats["any"].append(distance)
            if region:
                stats[f"{region}_change"].append(distance)
    return {kind: [len(distances), round(max(distances, default=0), 3)] for kind, distances in stats.items()}


def main():
    mode, scan, reference, output, name = sys.argv[sys.argv.index("--") + 1:]
    output = Path(output)
    save_base = mode == "baseline"
    baseline = output.parent / f"before_{name}"
    stages = {}
    sash_region = {}
    tagged = {}

    def stage(label, parts):
        stages[label] = {p: snapshot(part) for p, part in parts.items()}
        print(f"AUDIT {name} {label}: {stages[label]}", flush=True)

    original_apply = farmer_bridges.apply
    original_keep_cut = farmer_bridges._keep_local_cut
    original_smooth = farmer_parts.smooth_sections
    original_palms = farmer_palms.apply
    original_hands = farmer_hands.replace_hands
    original_save_grip = farmer_grip.save_grip_action

    def apply(name, parts):
        torso = parts["Torso"]
        tag_original_vertices(torso, baseline / "bridge_vertices.json", save_base)
        tag = torso.data.attributes[VERTEX_TAG].data
        if name == "YoungFarmer":
            pelvis = torso.vertex_groups["pelvis"].index
            for v in torso.data.vertices:
                x, y, z = torso.matrix_world @ v.co
                key = str(tag[v.index].value)
                if 62. < z < 68.6 and -24. < x < -13. and -15.5 < y < -.8:
                    sash_region[key] = "knot"
                elif any(g.group == pelvis and g.weight > .999 for g in v.groups):
                    sash_region[key] = "tassel"
        stage("before_bridge", parts)
        if mode != "geometry":
            stages["before_bridge"]["cuff_triangles"] = cuff_triangles(torso)
        if mode == "geometry":
            diagnose(torso)
        original_apply(name, parts)
        stage("after_bridge", parts)
        if mode == "geometry":
            diagnose(torso)
            raise SystemExit(0)
        stages["after_bridge"]["cuff_triangles"] = cuff_triangles(torso)
        tagged["bridge"] = measure(torso, baseline / "bridge_vertices.json", sash_region, save_base)

    def smooth(parts):
        original_smooth(parts)
        stage("after_smooth", parts)

    def palms(arm, torso, manifest, name):
        original_palms(arm, torso, manifest, name)
        print(f"AUDIT {name} after_palms: {snapshot(torso)}", flush=True)
        stages["after_palms"] = {"Torso": snapshot(torso), "cuff_triangles": cuff_triangles(torso)}
        return None

    def hands(arm, torso, name):
        frames = original_hands(arm, torso, name)
        stages["after_hands"] = {"Torso": snapshot(torso), "cuff_triangles": cuff_triangles(torso)}
        return frames

    def save_grip_action(arm, grips):
        parts = {p: bpy.context.scene.objects[f"SK_{name}_{p}"] for p in ("Torso", "Head", "Legs", "Feet")}
        stage("final", parts)
        torso = parts["Torso"]
        tagged["final"] = measure(torso, baseline / "final_vertices.json", sash_region, save_base,
                                  original=baseline / "bridge_vertices.json")
        torso.data.attributes.remove(torso.data.attributes[VERTEX_TAG])
        return original_save_grip(arm, grips)

    def keep_cut(mesh, original, *args):
        original_keep_cut(mesh, original, *args)
        expected = {}
        source_tag = original.attributes[VERTEX_TAG].data
        for v in original.vertices:
            expected.setdefault(tuple(round(c, 5) for c in v.co), set()).add(source_tag[v.index].value)
        label = mesh.attributes[VERTEX_TAG].data
        for v in mesh.vertices:
            candidates = expected.get(tuple(round(c, 5) for c in v.co), ())
            tag = label[v.index].value
            if tag not in candidates:
                label[v.index].value = next(iter(candidates)) if len(candidates) == 1 else 0

    def trace_original_vertices(fn):
        def traced(bm, *args):
            tag = bm.verts.layers.int[VERTEX_TAG]
            existing = {hash(v): v[tag] for v in bm.verts if v[tag]}
            result = fn(bm, *args)
            scan_faces = bm.faces.layers.int.get("farmer_original_face")
            for v in bm.verts:
                # The wrist pass can reuse a deleted scan vertex's BMesh address.
                # A vertex on the new hand alone never represents an original.
                has_scan = scan_faces is None or any(face[scan_faces] for face in v.link_faces)
                v[tag] = existing.get(hash(v), 0) if has_scan else 0
            return result
        return traced

    farmer_bridges.apply = apply
    if save_base:
        farmer_bridges.rebuild_underarms = lambda *_: None
    elif mode == "geometry":
        farmer_bridges._paint_underarms = lambda *_: None
    farmer_parts.smooth_sections = smooth
    farmer_palms.apply = palms
    farmer_hands.replace_hands = hands
    farmer_bridges._keep_local_cut = keep_cut
    farmer_palms.refine = trace_original_vertices(farmer_palms.refine)
    farmer_hands.add_hand = trace_original_vertices(farmer_hands.add_hand)
    farmer_grip.save_grip_action = save_grip_action
    sys.argv = [sys.argv[0], "--", scan, reference, str(output), name]
    path = ROOT / "tools" / "blender_modular_farmer.py"
    source, ending = path.read_text().rsplit("\nmain()", 1)
    assert not ending.strip(), "Expected the production entry point at the end of the script."
    entry = {"__file__": str(path), "__name__": "__main__"}
    exec(compile(source, str(path), "exec"), entry)

    def trace_parts(key, fn, parts):
        def traced(*args):
            result = fn(*args)
            stage(key, parts(args, result))
            return result
        return traced

    def trace_rest_bake(objects, *args):
        parts = {obj.name.rsplit("_", 1)[-1]: obj for obj in objects}
        stage("before_rest_bake", parts)
        result = original_rest_bake(objects, *args)
        stage("after_rest_bake", parts)
        return result

    if mode != "geometry":
        entry["split"] = trace_parts("after_split", entry["split"], lambda args, parts: parts)
        entry["plug_bun_contact"] = trace_parts("after_bun", entry["plug_bun_contact"], lambda args, _: args[0])
        original_rest_bake = entry["match_reference_pose"]
        entry["match_reference_pose"] = trace_rest_bake
        entry["repair_cuff_bridge"] = trace_parts("after_trouser_cuffs", entry["repair_cuff_bridge"],
                                                 lambda args, _: {"Legs": args[0]})
    entry["main"]()
    (output / "audit.json").write_text(json.dumps({
        "stages": stages, "changes_cm": tagged, "sash_region": dict(Counter(sash_region.values())),
    }, indent=2))


if __name__ == "__main__":
    if sys.argv[-1] == "compare":
        compare_outputs()
    elif sys.argv[-2] == "diagnose":
        name = sys.argv[-1]
        bpy.ops.wm.open_mainfile(filepath=str(ROOT / "out" / name / f"{name}.blend"))
        diagnose(bpy.context.scene.objects[f"SK_{name}_Torso"])
    else:
        main()
