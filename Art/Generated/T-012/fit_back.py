"""Fit the four back tools. Run with Blender, or use system Python for sheets."""

import json
import sys
from pathlib import Path

SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")
FARMERS = {"YoungFarmer": 12, "GirlFarmer": 20, "BeardedFarmer": 12}
TOOLS = {"fishing_rod": "Rod", "axe": "Axe", "hoe": "Hoe", "pickaxe": "Pickaxe"}
GIRL = "GirlFarmer"
SHEET_MODES = {"--sheets", "--girl-flip-sheets"}


if not (len(sys.argv) > 1 and sys.argv[1] in SHEET_MODES):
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


def load_farmer(name):
    folder = SOURCE / name
    sockets = {s["name"]: s for s in json.loads((folder / "sockets.json").read_text())["sockets"]}
    bpy.ops.wm.open_mainfile(filepath=str(folder / f"{name}.blend"))
    armature = next(obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE")
    armature.data.pose_position = "REST"
    parts = {obj.name.rsplit("_", 1)[-1]: obj for obj in bpy.context.scene.objects
             if obj.type == "MESH" and obj.name.startswith("SK_")}
    parts["Head"].data.shape_keys.key_blocks["UnderHat"].value = 1
    hat_file, = folder.glob("SM_*.fbx")
    old_hat = bpy.data.objects[hat_file.stem]
    bpy.data.objects.remove(old_hat, do_unlink=True)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(hat_file))
    hat, = (obj for obj in set(bpy.data.objects) - before if obj.type == "MESH")
    hat.matrix_world = socket_matrix(sockets["head_hat"]) @ hat.matrix_world
    parts["Hat"] = hat
    depsgraph = bpy.context.evaluated_depsgraph_get()
    geometry = {}
    for label, obj in parts.items():
        points, faces = evaluated_mesh(obj, depsgraph)
        if label == "Torso":
            # The torso mesh also contains the arms and hands. Classify its
            # triangles using the same half-weight convention as the grip check.
            arm_groups = {g.index for g in obj.vertex_groups
                          if g.name.startswith(("upperarm_", "lowerarm_", "hand_",
                                                "thumb_", "index_", "middle_", "ring_", "pinky_"))}
            weight = np.array([sum(g.weight for g in v.groups if g.group in arm_groups)
                               for v in obj.data.vertices])
            arms = weight[faces].mean(axis=1) >= 0.5
            geometry["Arms"] = (points, faces[arms])
            faces = faces[~arms]
        geometry[label] = (points, faces)
    return sockets["back_tool"], geometry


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


def measure(ident, mesh, socket, placement, trees, sole, detailed=True):
    points, faces = mesh
    matrix = placement_matrix(socket, placement)
    world = points_in(points, matrix)
    tool = tree_for(world, faces)
    shaft = shaft_faces(ident, points, faces)
    intersections = {label: {a for a, _ in tool.overlap(tree)} for label, tree in trees.items()}
    torso_contact = intersections["Torso"]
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
    nonshaft = int((~shaft[involved]).sum())
    forbidden = sum(len(hits) for label, hits in intersections.items() if label != "Torso")
    below = max(0.0, sole - float(world[:, 2].min()))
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


def fit_penalty(metrics):
    # Prefer separation over the permitted shallow shaft contact.
    return sum(violation(m) + .05 * m["intersecting_faces"]["Torso"]
               + .03 * max(0, m["gap_cm"] - 2.8) for m in metrics.values())


def source_geometry():
    farmers = {}
    for name in FARMERS:
        farmers[name] = load_farmer(name)
    return farmers, tool_geometry()


def tool_geometry():
    tools = {}
    for ident, entry in tool_entries().items():
        obj = load_tool(entry)
        tools[ident] = evaluated_mesh(obj, bpy.context.evaluated_depsgraph_get())
        bpy.data.objects.remove(obj, do_unlink=True)
    return tools


def tighten_socket(original, old_outward, socket, surfaces, trees, meshes, placements):
    """Reduce the largest gap around a clear socket while preserving zero contact."""
    from itertools import product

    sole = surfaces[2]
    rod = "fishing_rod"
    best_gap = max(measure(ident, mesh, socket, placements[ident], trees, sole,
                           detailed=False)["gap_cm"] for ident, mesh in meshes.items())
    outward, down, side, tilt = (socket[key] for key in ("outward", "down", "side", "tilt_deg"))
    candidates = [
        back_socket(original, old_outward, float(push), height, shift, angle)
        for push, height, shift, angle in product(
            np.arange(max(0, outward - 1.5), min(4, outward + .5) + .01, .25),
            range(max(0, down - 2), down + 4),
            range(side - 2, side + 5),
            range(max(20, tilt - 15), min(75, tilt + 9) + 1, 3),
        )
    ]
    scores = rank_sockets(surfaces, meshes, placements, candidates)
    for index in np.argsort(scores, kind="stable")[:200]:
        candidate = candidates[index]
        rod_metrics = measure(rod, meshes[rod], candidate, placements[rod], trees, sole,
                              detailed=False)
        if fit_penalty({rod: rod_metrics}) or rod_metrics["gap_cm"] >= best_gap:
            continue
        metrics = {ident: measure(ident, mesh, candidate, placements[ident], trees, sole,
                                  detailed=False)
                   for ident, mesh in meshes.items() if ident != rod}
        metrics[rod] = rod_metrics
        gap = max(m["gap_cm"] for m in metrics.values())
        if fit_penalty(metrics) == 0 and gap < best_gap:
            best_gap, socket = gap, candidate
    return socket


def fit(folder):
    from itertools import product

    farmers, tools = source_geometry()
    placements = {ident: {key: p[key] for key in ("offset_cm", "rotation_deg")}
                  for ident, entry in tool_entries().items()
                  for p in entry["placements"] if p["socket"] == "back_tool"}
    result = {"farmers": {}, "tools": placements, "measurements": {}}
    for name, old_outward in FARMERS.items():
        original, geometry = farmers[name]
        surfaces = fit_surfaces(geometry)
        trees = {label: tree_for(*mesh) for label, mesh in geometry.items()}
        candidates = [back_socket(original, old_outward, outward, down, side, tilt)
                      for outward, down, side, tilt in product(range(5), range(0, 25, 2),
                                                              range(-10, 11, 2), range(20, 76, 5))]
        score = rank_sockets(surfaces, tools, placements, candidates)
        preference = np.array([s["outward"] * .09 + abs(s["side"]) * .012
                               + abs(s["tilt_deg"] - 30) * .008 + s["down"] * .001
                               for s in candidates])
        order = np.argsort(score + preference, kind="stable")
        best = float("inf")
        # Refine the outward coordinate between whole-centimetre search steps.
        refined = {}
        for k in order[:80]:
            seed = candidates[k]
            for delta in (0, -.25, -.5, -.75, .25, .5, .75):
                outward = seed["outward"] + delta
                if 0 <= outward <= 4:
                    key = (outward, seed["down"], seed["side"], seed["tilt_deg"])
                    refined.setdefault(key, back_socket(original, old_outward, *key))
        for candidate in refined.values():
            metrics = {ident: measure(ident, mesh, candidate, placements[ident],
                                      trees, surfaces[2], detailed=False)
                       for ident, mesh in tools.items()}
            penalty = fit_penalty(metrics)
            if penalty < best:
                best, socket = penalty, candidate
            if penalty == 0:
                break
        if best == 0:
            socket = tighten_socket(original, old_outward, socket, surfaces, trees,
                                    tools, placements)
        result["farmers"][name] = socket
        result["measurements"][name] = {
            ident: measure(ident, mesh, socket, placements[ident], trees, surfaces[2])
            for ident, mesh in tools.items()
        }
        gaps = [round(m["gap_cm"], 2) for m in result["measurements"][name].values()]
        print(f"{name}: {socket['outward']} out, {socket['down']} down, {socket['side']} side, "
              f"{socket['tilt_deg']} deg, gaps {gaps}", flush=True)
    (folder / "result.json").write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")


def flipped_placements(ident, mesh, offset_step, roll_step):
    points, faces = mesh
    shaft = points[faces[shaft_faces(ident, points, faces)], 2]
    start = int(np.ceil(shaft.min() / offset_step)) * offset_step
    offsets = range(start, int(shaft.max()) + 1, offset_step)
    # A half-turn about a transverse axis reverses the rod's +Z. Changing
    # the final Euler angle varies that axis and clocks the reel and tip.
    flip = 180 if ident == "fishing_rod" else 0
    return [{"offset_cm": [0, 0, offset], "rotation_deg": [flip, 0, roll]}
            for offset in offsets for roll in range(0, 360, roll_step)]


def rank_flipped_tool(ident, mesh, placements, candidates, surfaces):
    points, faces = mesh
    torso, forbidden, sole = surfaces
    shaft = shaft_faces(ident, points, faces)
    shaft_centers = points[faces[shaft]].mean(axis=1)
    # Use evenly spaced indices for the first pass, and include each shaft
    # station separately so a sparse sample cannot erase the carry point.
    samples = points[np.linspace(0, len(points) - 1, min(len(points), 320), dtype=int)]
    locations = np.array([s["location"] for s in candidates], dtype=np.float32)
    bases = np.array([[s["axes"][axis] for axis in "xyz"] for s in candidates], dtype=np.float32)
    scores = np.full((len(candidates), len(placements)), np.inf, dtype=np.float32)
    for column, placement in enumerate(placements):
        offset = placement["offset_cm"]
        near = shaft_centers[np.abs(shaft_centers[:, 2] - offset[2]) <= 8]
        if not len(near):
            continue
        near = near[np.linspace(0, len(near) - 1, min(len(near), 32), dtype=int)]
        rotation = Euler(tuple(radians(a) for a in placement["rotation_deg"])).to_matrix()
        local = (samples - np.asarray(offset, dtype=np.float32)) @ np.asarray(rotation).T
        local_shaft = (near - np.asarray(offset, dtype=np.float32)) @ np.asarray(rotation).T
        for start in range(0, len(candidates), 192):
            batch = slice(start, start + 192)
            x, y, z = (local @ bases[batch] + locations[batch, None]).transpose(2, 0, 1)
            sx, sy, sz = (local_shaft @ bases[batch] + locations[batch, None]).transpose(2, 0, 1)
            gap = (sy - sample_depth(torso, sx, sz)).min(axis=1)
            embed = (sample_depth(torso, x, z) - y).max(axis=1)
            clearance = (y - sample_depth(forbidden, x, z)).min(axis=1)
            scores[batch, column] = (
                np.maximum(0, gap - 2.7) * 4 + np.maximum(0, embed - .25) * 6
                + np.maximum(0, .35 - clearance) * 6
                + np.maximum(0, sole - z.min(axis=1)) * 10
            )
    return scores


def search_flipped(meshes, candidates, placements, surfaces, trees, *, socket_limit, tool_limit,
                   best=None):
    scores = {ident: rank_flipped_tool(ident, mesh, placements[ident], candidates, surfaces)
              for ident, mesh in meshes.items()}
    preference = np.array([.04 * s["outward"] + .004 * abs(s["side"]) for s in candidates])
    order = np.argsort(sum(score.min(axis=1) for score in scores.values()) + preference,
                       kind="stable")[:socket_limit]
    # Start with the rod, whose upturned tip makes it the limiting tool.
    for index in order:
        socket = candidates[index]
        penalty = 0
        chosen = {}
        for ident in TOOLS:
            row = scores[ident][index]
            ranking = np.argsort(row, kind="stable")[:tool_limit]
            tool_best = float("inf")
            for column in ranking:
                placement = placements[ident][column]
                metrics = measure(ident, meshes[ident], socket, placement, trees, surfaces[2],
                                  detailed=False)
                cost = violation(metrics)
                if cost < tool_best:
                    tool_best = cost
                    chosen[ident] = placement
                if cost == 0:
                    break
            penalty += tool_best
            if best is not None and penalty >= best[0]:
                break
        if len(chosen) == len(TOOLS) and (best is None or penalty < best[0]):
            best = penalty, socket, chosen
            parameters = tuple(socket[k] for k in ("outward", "down", "side", "tilt_deg"))
            print(f"Girl flipped: penalty {penalty:.2f} at {parameters}", flush=True)
            if penalty == 0:
                break
    return best


def fit_girl_flipped(folder):
    from itertools import product

    original, geometry = load_farmer(GIRL)
    meshes = tool_geometry()
    surfaces = fit_surfaces(geometry)
    trees = {part: tree_for(*mesh) for part, mesh in geometry.items()}
    candidates = [back_socket(original, FARMERS[GIRL], *params, flipped=True)
                  for params in product(range(5), range(0, 43, 3), range(-18, 19, 3),
                                        range(0, 61, 5))]
    placements = {ident: flipped_placements(ident, mesh, 5, 45)
                  for ident, mesh in meshes.items()}
    best = search_flipped(meshes, candidates, placements, surfaces, trees,
                          socket_limit=100, tool_limit=16)
    if best[0] > 0:
        _, seed, _ = best
        candidates = [back_socket(original, FARMERS[GIRL], float(push), down, side, tilt,
                                  flipped=True)
                      for push, down, side, tilt in product(
                          np.arange(max(0, seed["outward"] - 1), min(4, seed["outward"] + 1) + .01, .5),
                          range(max(0, seed["down"] - 3), seed["down"] + 4),
                          range(seed["side"] - 3, seed["side"] + 4),
                          range(max(0, seed["tilt_deg"] - 6), min(60, seed["tilt_deg"] + 6) + 1, 2))]
        placements = {ident: flipped_placements(ident, mesh, 3, 30)
                      for ident, mesh in meshes.items()}
        best = search_flipped(meshes, candidates, placements, surfaces, trees,
                              socket_limit=120, tool_limit=22, best=best)
    _, socket, placements = best
    measurements = {ident: measure(ident, mesh, socket, placements[ident], trees, surfaces[2])
                    for ident, mesh in meshes.items()}
    result_path = folder / "result.json"
    result = json.loads(result_path.read_text())
    result["girl_flipped"] = {"socket": socket, "tools": placements, "measurements": measurements}
    result_path.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")


def render_view(path, direction, low, high):
    scene = bpy.context.scene
    target = Vector((low + high) / 2)
    view = Vector(direction)
    bpy.ops.object.camera_add(location=target + 350 * view)
    camera = bpy.context.object
    camera.rotation_euler = (-view).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    width_axis = 0 if direction[1] else 1
    span = high - low
    aspect = 488 / 600
    camera.data.ortho_scale = float(max(span[width_axis] * 1.07 / aspect, span[2] * 1.05))
    camera.data.clip_end = 2000
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.studio_light = "paint.sl"
    shading.color_type = "TEXTURE"
    shading.show_shadows = False
    shading.show_cavity = False
    shading.show_specular_highlight = False
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.render.film_transparent = True
    scene.render.resolution_x = 488
    scene.render.resolution_y = 600
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)


def render(folder):
    result = json.loads((folder / "result.json").read_text())
    renders = folder / "renders"
    renders.mkdir(exist_ok=True)
    entries = tool_entries()
    for name in FARMERS:
        _, geometry = load_farmer(name)
        body = np.concatenate([points for points, _ in geometry.values()])
        for ident in TOOLS:
            tool = load_tool(entries[ident])
            tool.matrix_world = placement_matrix(result["farmers"][name], result["tools"][ident])
            points, _ = evaluated_mesh(tool, bpy.context.evaluated_depsgraph_get())
            complete = np.vstack((body, points))
            for view, direction in (("back", (0, 1, 0)), ("side", (1, 0, 0))):
                render_view(renders / f"{name}_{ident}_{view}.png",
                            direction, complete.min(axis=0), complete.max(axis=0))
            bpy.data.objects.remove(tool, do_unlink=True)


def sheets(folder):
    from PIL import Image, ImageDraw, ImageFont

    fonts = Path("C:/Windows/Fonts")
    title = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 43)
    label = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 28)
    detail = ImageFont.truetype(str(fonts / "segoeui.ttf"), 24)
    result = json.loads((folder / "result.json").read_text())
    (folder / "sheets").mkdir(exist_ok=True)
    for view, heading in (("back", "Back view"), ("side", "Left side view")):
        canvas = Image.new("RGB", (2048, 2048), "#1b2529")
        draw = ImageDraw.Draw(canvas)
        draw.text((40, 22), heading, font=title, fill="#f3f5f2")
        draw.text((2008, 42), "CHILLFARM  /  BACK CARRY", font=detail, fill="#adc4bd", anchor="ra")
        for row, name in enumerate(FARMERS):
            for col, (ident, display) in enumerate(TOOLS.items()):
                left, top = 40 + col * 496, 96 + row * 640
                draw.rectangle((left, top, left + 480, top + 620), fill="#e2e8e3")
                with Image.open(folder / "renders" / f"{name}_{ident}_{view}.png") as image:
                    image.thumbnail((480, 558), Image.Resampling.LANCZOS)
                    canvas.paste(image, (left + (480 - image.width) // 2, top + 47), image)
                farmer = name.replace("Farmer", " Farmer")
                draw.text((left + 14, top + 9), f"{farmer}  /  {display}", font=label, fill="#182824")
                gap = result["measurements"][name][ident]["gap_cm"]
                draw.text((left + 466, top + 606), f"Gap {gap:.2f} cm", font=detail,
                          fill="#923a2c" if gap > 3 else "#284d3e", anchor="rs")
        canvas.save(folder / "sheets" / f"{view}.png")


def girl_carry_options(result):
    flipped = result["girl_flipped"]
    return {
        "CURRENT": (result["farmers"][GIRL], result["tools"], result["measurements"][GIRL]),
        "FLIPPED": (flipped["socket"], flipped["tools"], flipped["measurements"]),
    }


def girl_render_cell(folder, carry, ident, view):
    return folder / "renders" / f"girl_flip_cell_{carry.lower()}_{ident}_{view}.png"


def render_girl_flipped(folder):
    options = girl_carry_options(json.loads((folder / "result.json").read_text()))
    entries = tool_entries()
    _, geometry = load_farmer(GIRL)
    body = np.concatenate([points for points, _ in geometry.values()])
    (folder / "renders").mkdir(exist_ok=True)
    for ident in TOOLS:
        tool = load_tool(entries[ident])
        matrices = {carry: placement_matrix(socket, placements[ident])
                    for carry, (socket, placements, _) in options.items()}
        points, _ = evaluated_mesh(tool, bpy.context.evaluated_depsgraph_get())
        complete = np.vstack((body, *(points_in(points, matrix) for matrix in matrices.values())))
        low, high = complete.min(axis=0), complete.max(axis=0)
        for carry, matrix in matrices.items():
            tool.matrix_world = matrix
            for view, direction in (("back", (0, 1, 0)), ("side", (1, 0, 0))):
                render_view(girl_render_cell(folder, carry, ident, view), direction, low, high)
        bpy.data.objects.remove(tool, do_unlink=True)


def girl_flipped_sheets(folder):
    from PIL import Image, ImageDraw, ImageFont

    fonts = Path("C:/Windows/Fonts")
    title = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 42)
    label = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 26)
    detail = ImageFont.truetype(str(fonts / "segoeui.ttf"), 24)
    options = girl_carry_options(json.loads((folder / "result.json").read_text()))
    cells = []
    for view, heading in (("back", "Back view"), ("side", "Left side view")):
        canvas = Image.new("RGB", (2048, 1366), "#1b2529")
        draw = ImageDraw.Draw(canvas)
        draw.text((40, 20), f"Girl Farmer  /  {heading}", font=title, fill="#f3f5f2")
        for row, (carry, (_, _, measurements)) in enumerate(options.items()):
            for col, (ident, display) in enumerate(TOOLS.items()):
                left, top = 40 + col * 496, 82 + row * 640
                draw.rectangle((left, top, left + 480, top + 620), fill="#e2e8e3")
                path = girl_render_cell(folder, carry, ident, view)
                cells.append(path)
                with Image.open(path) as image:
                    image.thumbnail((480, 568), Image.Resampling.LANCZOS)
                    canvas.paste(image, (left + (480 - image.width) // 2, top + 43), image)
                draw.text((left + 14, top + 9), f"{display}  /  {carry}", font=label, fill="#182824")
                metrics = measurements[ident]
                gap = metrics["gap_cm"]
                failed = (gap > 3 or metrics["shaft_penetration_cm"] > 1
                          or metrics["nonshaft_torso_faces"] or metrics["forbidden_faces"]
                          or metrics["below_soles_cm"] > .001)
                draw.text((left + 466, top + 20), f"Gap {gap:.2f} cm", font=detail,
                          fill="#923a2c" if failed else "#284d3e", anchor="rm")
        canvas.save(folder / "renders" / f"girl_flip_{view}.png")
    for path in cells:
        path.unlink()


if __name__ == "__main__":
    if sys.argv[1] in SHEET_MODES:
        operation = {"--sheets": sheets, "--girl-flip-sheets": girl_flipped_sheets}[sys.argv[1]]
        operation(Path(sys.argv[2]).resolve())
    else:
        args = sys.argv[sys.argv.index("--") + 1:]
        operations = {"--fit-girl-flip": fit_girl_flipped, "--render-girl-flip": render_girl_flipped,
                      "--render": render}
        operation = next((operations[arg] for arg in args[1:] if arg in operations), fit)
        operation(Path(args[0]).resolve())
