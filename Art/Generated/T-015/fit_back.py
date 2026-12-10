"""Fit and check back carries using the T-012 surface ranking and BVH checks."""

import json
from itertools import product
from pathlib import Path

SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")

TOOLS = {"fishing_rod": "Rod", "axe": "Axe", "hoe": "Hoe", "pickaxe": "Pickaxe"}




import bpy
import numpy as np
from math import cos, radians, sin
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree


def socket_matrix(socket):
    basis = Matrix(tuple(socket["axes"][axis] for axis in "xyz")).transposed()
    return Matrix.Translation(Vector(socket["location"])) @ basis.to_4x4()


def back_socket(original, old_outward, outward, down, side, tilt, *, flipped=False):
    angle = radians(tilt)
    vertical = -1 if flipped else 1
    return {
        "outward": outward, "down": down, "side": side, "tilt_deg": tilt,
        "location": [side, original["location"][1] - old_outward + outward,
                     original["bone_head"][2] - down],
        "axes": {"x": [0, -1, 0], "y": [vertical * cos(angle), 0, sin(angle)],
                 "z": [-sin(angle), 0, vertical * cos(angle)]},
    }


def placement_matrix(socket, placement):
    rotation = Euler(tuple(radians(a) for a in placement["rotation_deg"])).to_matrix()
    return (socket_matrix(socket) @ rotation.to_4x4()
            @ Matrix.Translation(-Vector(placement["offset_cm"])))


def points_in(points, matrix):
    transform = np.asarray(matrix)
    return points @ transform[:3, :3].T + transform[:3, 3]


def evaluated_mesh(obj, depsgraph):
    obj = obj.evaluated_get(depsgraph)
    mesh = obj.data
    mesh.calc_loop_triangles()
    points = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get("co", points)
    faces = np.empty(len(mesh.loop_triangles) * 3, dtype=np.int32)
    mesh.loop_triangles.foreach_get("vertices", faces)
    return points_in(points.reshape(-1, 3), obj.matrix_world), faces.reshape(-1, 3)


def tree_for(points, faces):
    return BVHTree.FromPolygons(points.tolist(), faces.tolist(), all_triangles=True)


def tool_entries():
    entries = json.loads((SOURCE / "Tools/tools.json").read_text())["tools"]
    return {entry["id"]: entry for entry in entries if entry["id"] in TOOLS}


def load_tool(entry):
    asset = entry["asset"]
    with bpy.data.libraries.load(str(SOURCE / "Tools" / f"{asset}.blend")) as (_, target):
        target.objects = [asset]
    tool, = target.objects
    bpy.context.collection.objects.link(tool)
    return tool


def rear_surface(tree):
    """Half-centimetre posterior depth grid for ranking candidates only."""
    depths = np.full((321, 461), -np.inf, dtype=np.float32)
    for row in range(depths.shape[0]):
        x = row * 0.5 - 80
        for col in range(depths.shape[1]):
            hit = tree.ray_cast((x, 100, col * 0.5 - 10), (0, -1, 0))[0]
            if hit is not None:
                depths[row, col] = hit.y
    return depths


def sample_depth(surface, x, z):
    row = np.rint((x + 80) * 2).astype(int).clip(0, 320)
    col = np.rint((z + 10) * 2).astype(int).clip(0, 460)
    return surface[row, col]


def posterior_score(world, local_z, offset, torso, forbidden, sole):
    x, y, z = world.transpose(2, 0, 1)
    torso_gap = y - sample_depth(torso, x, z)
    near_shaft = np.abs(local_z - offset) <= 8
    gap = torso_gap[:, near_shaft].min(axis=1)
    clearance = (y - sample_depth(forbidden, x, z)).min(axis=1)
    return (np.maximum(0, gap - 2.45) * 4 + np.maximum(0, -torso_gap.min(axis=1) - .35) * 10
            + np.maximum(0, .35 - clearance) * 10 + np.maximum(0, sole - z.min(axis=1)) * 10)


def fit_surfaces(geometry):
    torso = rear_surface(tree_for(*geometry["Torso"]))
    forbidden = np.maximum.reduce([rear_surface(tree_for(*mesh)) for label, mesh in geometry.items()
                                   if label != "Torso"])
    return torso, forbidden, float(geometry["Feet"][0][:, 2].min())


def rank_sockets(surfaces, tools, placements, candidates):
    torso, forbidden, sole = surfaces
    locations = np.array([socket["location"] for socket in candidates])
    bases = np.array([[socket["axes"][axis] for axis in "xyz"] for socket in candidates])
    scores = np.zeros(len(candidates))
    for ident, (points, faces) in tools.items():
        placement = placements[ident]
        # Triangle centres supplement the decimated meshes' uneven vertex spacing.
        samples = np.concatenate((points, points[faces].mean(axis=1)))
        if len(samples) > 420:
            samples = samples[np.linspace(0, len(samples) - 1, 420, dtype=int)]
        rotation = Euler(tuple(radians(a) for a in placement["rotation_deg"])).to_matrix()
        local = (samples - placement["offset_cm"]) @ np.asarray(rotation).T
        for start in range(0, len(candidates), 96):
            batch = slice(start, start + 96)
            world = local @ bases[batch] + locations[batch, None]
            scores[batch] += posterior_score(world, samples[:, 2], placement["offset_cm"][2],
                                             torso, forbidden, sole)
    return scores


def shaft_faces(ident, points, faces):
    z = points[:, 2]
    if ident == "fishing_rod":
        stations = [(-23, 0), (35, 0), (56, -1.9), (67.25, -4.3), (74.75, -6.6),
                    (89.75, -13.6), (101, -21.6), (116, -40.5), (124, -59), (128, -63)]
        center = np.interp(z, *zip(*stations))
        radius = np.hypot(points[:, 0], points[:, 1] - center)
        mask = radius <= np.where((z >= 18) & (z <= 33), 2.2, 2.65)
    else:
        end = {"axe": 34, "hoe": 61, "pickaxe": 39}[ident]
        mask = (z < end) & (np.linalg.norm(points[:, :2], axis=1) <= 3.65)
    return mask[faces].all(axis=1)


def clipped_shaft(triangles, offset):
    """Clip the shaft surface to 8 cm either side of the carry point."""
    for triangle in triangles:
        poly = list(triangle)
        for plane, sign in ((offset - 8, 1), (offset + 8, -1)):
            clipped = []
            for a, b in zip(poly[-1:] + poly[:-1], poly):
                inside_a, inside_b = sign * (a[2] - plane) >= 0, sign * (b[2] - plane) >= 0
                if inside_a != inside_b:
                    clipped.append(a + (b - a) * ((plane - a[2]) / (b[2] - a[2])))
                if inside_b:
                    clipped.append(b)
            poly = clipped
        for i in range(1, len(poly) - 1):
            yield (poly[0], poly[i], poly[i + 1])


def mesh_gap(triangles, torso, tolerance):
    """Bound the nearest surface distance using each triangle's covering radius."""
    if not len(triangles):
        return float("inf")
    cache = {}
    best = float("inf")
    pending = triangles
    while len(pending):
        distances = []
        for point in pending.reshape(-1, 3):
            key = tuple(point)
            if key not in cache:
                cache[key] = torso.find_nearest(point)[3]
            distances.append(cache[key])
        distance = np.asarray(distances).reshape(-1, 3).min(axis=1)
        best = min(best, float(distance.min()))
        # An equilateral triangle has the largest vertex covering radius
        # for a given longest edge.
        radius = np.linalg.norm(pending - np.roll(pending, 1, axis=1), axis=2).max(axis=1)
        pending = pending[distance - radius / np.sqrt(3) < best - tolerance]
        a, b, c = pending.transpose(1, 0, 2)
        ab, bc, ca = (a + b) / 2, (b + c) / 2, (c + a) / 2
        pending = np.concatenate([np.stack(group, axis=1) for group in
                                  ((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca))])
    return best


def rear_embed(torso, point):
    front, _, _, _ = torso.ray_cast((point[0], -100, point[2]), (0, 1, 0))
    back, _, _, _ = torso.ray_cast((point[0], 100, point[2]), (0, -1, 0))
    if front is None or point[1] < front.y or point[1] > back.y:
        return 0.0
    return float(back.y - point[1])


def measure(ident, mesh, socket, placement, trees, sole, detailed=True, reject=False):
    points, faces = mesh
    matrix = placement_matrix(socket, placement)
    world = points_in(points, matrix)
    tool = tree_for(world, faces)
    shaft = shaft_faces(ident, points, faces)
    intersections = {label: {a for a, _ in tool.overlap(tree)} for label, tree in trees.items()}
    torso_contact = intersections["Torso"]
    nonshaft = sum(not shaft[i] for i in torso_contact)
    forbidden = sum(len(hits) for label, hits in intersections.items() if label != "Torso")
    below = max(0.0, sole - float(world[:, 2].min()))
    if reject and (nonshaft or forbidden or below > .001):
        return None
    # Include contained shaft points and test the crossing triangles' interiors.
    # Posterior depth measures along the outward direction and is conservative
    # on sloped surfaces.
    torso = trees["Torso"]
    involved = np.array(sorted(torso_contact), dtype=int)
    crossing = world[faces[involved]]
    samples = np.concatenate((world, crossing.mean(axis=1),
                              ((crossing + np.roll(crossing, 1, axis=1)) / 2).reshape(-1, 3)))
    depth = max((rear_embed(torso, p) for p in samples if p[1] < socket["location"][1]),
                default=0.0)
    shaft_near = np.array(list(clipped_shaft(points[faces[shaft]], placement["offset_cm"][2])))
    if not len(shaft_near):
        gap = float("inf")
    else:
        gap = mesh_gap(points_in(shaft_near, matrix), torso, .015 if detailed else .12)
    return {"gap_cm": gap, "shaft_penetration_cm": depth, "nonshaft_torso_faces": nonshaft,
            "intersecting_faces": {label: len(hits) for label, hits in intersections.items()},
            "below_soles_cm": below, "forbidden_faces": forbidden}


def violation(metrics):
    return (max(0, metrics["gap_cm"] - 3) * 4 + max(0, metrics["shaft_penetration_cm"] - 1) * 10
            + metrics["nonshaft_torso_faces"] + metrics["forbidden_faces"]
            + metrics["below_soles_cm"] * 10)


def tool_geometry():
    tools = {}
    for ident, entry in tool_entries().items():
        obj = load_tool(entry)
        tools[ident] = evaluated_mesh(obj, bpy.context.evaluated_depsgraph_get())
        bpy.data.objects.remove(obj, do_unlink=True)
    return tools


def back_geometry(parts, accessories):
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    geometry = {label: evaluated_mesh(obj, depsgraph) for label, obj in parts.items()}
    for obj in accessories:
        geometry[obj.name] = evaluated_mesh(obj, depsgraph)
    torso = parts["Torso"]
    points, faces = geometry["Torso"]
    arm_groups = {g.index for g in torso.vertex_groups
                  if g.name.startswith(("upperarm_", "lowerarm_", "hand_"))}
    weight = np.array([sum(g.weight for g in v.groups if g.group in arm_groups)
                       for v in torso.data.vertices])
    arms = weight[faces].mean(axis=1) >= .5
    geometry["Torso"] = points, faces[~arms]
    geometry["Arms"] = points, faces[arms]
    return geometry


def back_placements():
    return {ident: {key: p[key] for key in ("offset_cm", "rotation_deg")}
            for ident, entry in tool_entries().items()
            for p in entry["placements"] if p["socket"] == "back_tool"}


def fit_existing(original, old_outward, parts, accessories, *, axe_placement=None):
    head_key = parts["Head"].data.shape_keys.key_blocks["UnderHat"]
    head_key.value = 1
    geometry = back_geometry(parts, accessories)
    head_key.value = 0
    tools = tool_geometry()
    placements = back_placements()
    if axe_placement is not None:
        placements['axe'] = axe_placement
    surfaces = fit_surfaces(geometry)
    trees = {label: tree_for(*mesh) for label, mesh in geometry.items()}
    rigid = {ident: mesh for ident, mesh in tools.items() if ident != "fishing_rod"}
    candidates = [back_socket(original, old_outward, out, down, side, tilt)
                  for out, down, side, tilt in product(np.arange(-3., 6.01, .5), range(8, 29, 2),
                                                       range(-18, 7, 2), (46, 44, 48, 42, 50, 54, 58, 62, 66, 70, 74))]
    score = rank_sockets(surfaces, rigid, placements, candidates)
    keys = ("outward", "down", "side", "tilt_deg")
    for angle_error in sorted({abs(c["tilt_deg"] - 46) for c in candidates}):
        print(f"BACK search at {angle_error}° from the target", flush=True)
        order = sorted((i for i, c in enumerate(candidates) if abs(c["tilt_deg"] - 46) == angle_error),
                       key=lambda i: score[i] + .23 * abs(candidates[i]["down"] - 16)
                       + .31 * abs(candidates[i]["side"] + 7))
        for index in order[:180]:
            candidate = candidates[index]
            measurements = {}
            for ident, mesh in rigid.items():
                metrics = measure(ident, mesh, candidate, placements[ident], trees, surfaces[2],
                                  detailed=False, reject=True)
                if metrics is None or violation(metrics) or metrics["gap_cm"] > 2.98:
                    break
                measurements[ident] = metrics
            else:
                rod, metrics = rod_placement(tools["fishing_rod"], candidate, trees, surfaces[2], surfaces=surfaces)
                if metrics is None or violation(metrics) or metrics["gap_cm"] > 2.98:
                    continue
                for ident, fit in measurements.items():
                    fit = measure(ident, rigid[ident], candidate, placements[ident], trees, surfaces[2])
                    print(f"BACK {ident}: {fit}", flush=True)
                print(f"ROD {rod}: {metrics}", flush=True)
                print("BACK_CARRY", tuple(float(candidate[key]) for key in keys), flush=True)
                return candidate, rod
    raise RuntimeError("No passing shared socket found in the diagonal carry search")


def fit_rod(socket, parts, accessories):
    key = parts["Head"].data.shape_keys.key_blocks["UnderHat"]
    key.value = 1.
    geometry = back_geometry(parts, accessories)
    key.value = 0.
    trees = {label: tree_for(*mesh) for label, mesh in geometry.items()}
    sole = float(geometry["Feet"][0][:, 2].min())
    ident = "fishing_rod"
    tool = load_tool(tool_entries()[ident])
    mesh = evaluated_mesh(tool, bpy.context.evaluated_depsgraph_get())
    bpy.data.objects.remove(tool, do_unlink=True)
    chosen, full = rod_placement(mesh, socket, trees, sole)
    print(f"ROD {chosen}: {full}", flush=True)
    return chosen


def rod_placement(mesh, socket, trees, sole, *, surfaces=None):
    ident = "fishing_rod"
    offsets = (48., 51., 55., 59., 63.25, 68., 72., 77., 82.)
    rolls = (0., -15., 15., -30., 30., -45., 45., -60., 60., 90., 180., 270.)
    options = [{"offset_cm": [0., 0., offset], "rotation_deg": [0., 0., roll]}
               for offset, roll in product(offsets, rolls)]
    if surfaces is not None:
        points = mesh[0]
        samples = points[np.linspace(0, len(points) - 1, min(len(points), 340), dtype=int)]
        world = np.array([points_in(samples, placement_matrix(socket, p)) for p in options])
        scores = [posterior_score(w[None, ...], samples[:, 2], p["offset_cm"][2], *surfaces)[0]
                  for w, p in zip(world, options)]
        options = [options[i] for i in np.argsort(scores, kind="stable")[:24]]
    for placement in options:
        current = measure(ident, mesh, socket, placement, trees, sole, detailed=False, reject=True)
        if current is not None and violation(current) == 0 and current["gap_cm"] < 2.98:
            full = measure(ident, mesh, socket, placement, trees, sole)
            if not violation(full) and full["gap_cm"] < 2.98:
                return placement, full
    return None, None


if __name__ == "__main__":
    import sys

    folder_arg, outward, *options = sys.argv[sys.argv.index("--") + 1:]
    folder = Path(folder_arg).resolve()
    data_path = folder / "sockets.json"
    data = json.loads(data_path.read_text())
    back = next(point for point in data["sockets"] if point["name"] == "back_tool")
    bpy.ops.wm.open_mainfile(filepath=str(folder / f"{folder.name}.blend"))
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    parts = {obj.name.rsplit("_", 1)[-1]: obj for obj in meshes if obj.name.startswith("SK_")}
    accessories = [obj for obj in meshes if obj.name.startswith("SM_")]
    if options:
        socket = back_socket(back, float(outward), *(float(value) for value in options))
        fit_rod(socket, parts, accessories)
    else:
        axe = data.get('back_tool_placements', {}).get('axe')
        fit_existing(back, float(outward), parts, accessories, axe_placement=axe)
