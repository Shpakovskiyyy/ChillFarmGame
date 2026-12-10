"""Measure T-012 back carries and render the fishing rod comparison.

Run: python carry.py
The system Python composes the Blender renders using Pillow.
"""
import json
from pathlib import Path
import sys

SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")
BLENDER = Path("W:/Dev/Blender/blender.exe")
ASSET = "SM_FishingRod"
FOLDER = Path(__file__).resolve().parent
LABELS = {
    "YoungFarmer": "Young Farmer",
    "GirlFarmer": "Girl Farmer",
    "BeardedFarmer": "Bearded Farmer",
    "girl_flipped": "Girl Farmer / flipped",
}


def socket_matrix(socket):
    basis = Matrix(tuple(socket["axes"][axis] for axis in "xyz")).transposed()
    return Matrix.Translation(Vector(socket["location"])) @ basis.to_4x4()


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


def measure(mesh, shaft, socket, placement, trees, sole, detailed=True):
    points, faces = mesh
    matrix = placement_matrix(socket, placement)
    world = points_in(points, matrix)
    tool = tree_for(world, faces)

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


def load_rod(directory):
    with bpy.data.libraries.load(str(directory / f"{ASSET}.blend")) as (_, target):
        target.objects = [ASSET]
    rod, = target.objects
    bpy.context.collection.objects.link(rod)
    return rod


def carry_context(cases):
    _, geometry = load_farmer(cases)
    return ({part: tree_for(*mesh) for part, mesh in geometry.items()},
            float(geometry["Feet"][0][:, 2].min()),
            np.concatenate([points for points, _ in geometry.values()]))


def penalty(metrics):
    """T-012 limits, with zero surface intersections for this brief."""
    return (4 * max(0, metrics["gap_cm"] - 3)
            + sum(metrics["intersecting_faces"].values())
            + 10 * metrics["shaft_penetration_cm"]
            + 10 * max(0, metrics["below_soles_cm"] - .001))


def fit_group(mesh, shaft, contexts, cases, original):
    def try_offset(z, detailed=False):
        placement = {**original, "offset_cm": [*original["offset_cm"][:2], float(z)]}
        metrics = {label: measure(mesh, shaft, socket, placement, *contexts[farmer][:2],
                                  detailed=detailed)
                   for label, (farmer, socket) in cases.items()}
        costs = [penalty(values) for values in metrics.values()]
        return (sum(costs), max(costs), abs(z - start)), placement, metrics

    start = original["offset_cm"][2]
    best = try_offset(start, detailed=True)
    for label, metrics in best[2].items():
        print(f"{label} baseline Z={start}: {metrics}", flush=True)
    if best[0][0] == 0:
        return best[1:]

    # Sweep the full attachable shaft at quarter-centimetre spacing, nearest
    # to the original first. If blocked, refine around the lowest-penalty fit.
    low, high = mesh[0][:, 2].min(), mesh[0][:, 2].max()
    stations = np.arange(np.ceil(low * 4) / 4, high, .25)
    for z in sorted(stations, key=lambda value: abs(value - start)):
        trial = try_offset(z)
        if trial[0] < best[0]:
            best = trial
        if best[0][0] == 0:
            return try_offset(z, detailed=True)[1:]
    seed = best[1]["offset_cm"][2]
    for z in np.arange(max(low, seed - .25), min(high, seed + .251), .025):
        trial = try_offset(round(float(z), 3))
        if trial[0] < best[0]:
            best = trial
    return try_offset(best[1]["offset_cm"][2], detailed=True)[1:]


def fit():
    data = json.loads((FOLDER.parent / "T-012/result.json").read_text())
    farmers = {name: (name, socket) for name, socket in data["farmers"].items()}
    flipped = {"girl_flipped": ("GirlFarmer", data["girl_flipped"]["socket"])}
    contexts = {name: carry_context(name) for name in farmers}
    rod = load_rod(FOLDER / "out")
    mesh = evaluated_mesh(rod, bpy.context.evaluated_depsgraph_get())
    bpy.data.objects.remove(rod, do_unlink=True)
    points, faces = mesh
    z = points[:, 2]
    radius = np.linalg.norm(points[:, :2], axis=1)
    # The T-012 shaft mask in straight tool space. The tighter reel band
    # excludes the welded reel and crank from proximity samples.
    shaft = (radius <= np.where((z >= 18) & (z <= 33), 2.2, 2.65))[faces].all(axis=1)
    report = {}
    for cases, original in ((farmers, data["tools"]["fishing_rod"]),
                            (flipped, data["girl_flipped"]["tools"]["fishing_rod"])):
        placement, metrics = fit_group(mesh, shaft, contexts, cases, original)
        for label, (_, socket) in cases.items():
            report[label] = {
                "baseline_offset_cm": original["offset_cm"],
                **placement,
                **metrics[label],
                "fits": penalty(metrics[label]) == 0,
            }
            print(f"{label}: {report[label]}", flush=True)

    (FOLDER / "carry.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    return farmers | flipped, contexts, report


def render_frame(path, direction, target, span, pixels):
    scene = bpy.context.scene
    view = Vector(direction)
    target = Vector(target)
    bpy.ops.object.camera_add(location=target + 350 * view)
    camera = bpy.context.object
    camera.rotation_euler = (-view).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = float(max(wanted * max(pixels) / actual
                                        for wanted, actual in zip(span, pixels)))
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
    scene.render.resolution_x, scene.render.resolution_y = pixels
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)


def render_rods(scratch):
    for version, directory in (("old", SOURCE / "Tools"), ("new", FOLDER / "out")):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        load_rod(directory)
        render_frame(scratch / f"{version}_front.png", (0, -1, 0), (0, 0, 53),
                     (24, 164), (372, 810))
        render_frame(scratch / f"{version}_side.png", (1, 0, 0), (0, -29, 53),
                     (73, 164), (372, 810))
        render_frame(scratch / f"{version}_detail.png", (1, 0, 0), (0, -4, 12),
                     (30, 75), (752, 446))


def render_carries(scratch, cases, contexts, report):
    bounds = {}
    for label, (farmer, socket) in cases.items():
        load_farmer(farmer)
        rod = load_rod(FOLDER / "out")
        rod.matrix_world = placement_matrix(socket, report[label])
        points, _ = evaluated_mesh(rod, bpy.context.evaluated_depsgraph_get())
        scene_points = np.concatenate((contexts[farmer][2], points))
        bounds[label] = scene_points.min(axis=0), scene_points.max(axis=0)
    # All four back views have the same physical scale.
    spans = np.array([high - low for low, high in bounds.values()]).max(axis=0)
    for label, (farmer, socket) in cases.items():
        load_farmer(farmer)
        rod = load_rod(FOLDER / "out")
        rod.matrix_world = placement_matrix(socket, report[label])
        low, high = bounds[label]
        render_frame(scratch / f"{label}.png", (0, 1, 0), (low + high) / 2,
                     (spans[0] + 8, spans[2] + 10), (480, 752))


def compose(scratch):
    from PIL import Image, ImageDraw, ImageFont

    def font(size, bold=False):
        name = "segoeuib.ttf" if bold else "segoeui.ttf"
        return ImageFont.truetype(f"C:/Windows/Fonts/{name}", size)

    def panel(canvas, name, x, y, label, caption=None, fits=True):
        draw = ImageDraw.Draw(canvas)
        with Image.open(scratch / f"{name}.png") as image:
            width, height = image.size
            bottom = y + 56 + height + (58 if caption else 0)
            draw.rectangle((x, y, x + width - 1, bottom - 1), fill="#e1e9e4")
            canvas.paste(image, (x, y + 56), image)
        draw.text((x + 16, y + 10), label, font=font(27, True), fill="#182824")
        if caption:
            draw.text((x + 16, bottom - 48), caption, font=font(24),
                      fill="#245444" if fits else "#912f26")

    renders = FOLDER / "renders"
    renders.mkdir(exist_ok=True)
    canvas = Image.new("RGB", (1600, 1600), "#1b2529")
    draw = ImageDraw.Draw(canvas)
    draw.text((32, 28), "Fishing rod at rest", font=font(58, True), fill="#f3f5f2")
    draw.text((34, 103), "Orthographic comparison", font=font(27), fill="#bed2c8")
    columns = (("old_front", "Old / front"), ("new_front", "Straight / front"),
               ("old_side", "Old / side"), ("new_side", "Straight / side"))
    for index, (name, label) in enumerate(columns):
        panel(canvas, name, 32 + index * 388, 160, label)
    panel(canvas, "old_detail", 32, 1050, "Old / reel and handle")
    panel(canvas, "new_detail", 808, 1050, "Straight / reel and handle")
    canvas.save(renders / "rod.png")

    report = json.loads((FOLDER / "carry.json").read_text())
    canvas = Image.new("RGB", (2048, 1024), "#1b2529")
    draw = ImageDraw.Draw(canvas)
    draw.text((32, 22), "Straight rod on the back", font=font(50, True), fill="#f3f5f2")
    draw.text((34, 88), "Orthographic back views", font=font(26), fill="#bed2c8")
    for index, (name, label) in enumerate(LABELS.items()):
        values = report[name]
        hits = sum(values["intersecting_faces"].values())
        caption = f"Gap {values['gap_cm']:.2f} cm  /  {hits} face hits"
        panel(canvas, name, 32 + index * 502, 130, label, caption, values["fits"])
    canvas.save(renders / "carry.png")


if __name__ == "__main__":
    if "--" in sys.argv:
        import bpy
        import numpy as np
        from math import radians
        from mathutils import Euler, Matrix, Vector
        from mathutils.bvhtree import BVHTree

        args = sys.argv[sys.argv.index("--") + 1:]
        if args == ["--fit-only"]:
            fit()
        else:
            scratch = Path(args[0])
            render_rods(scratch)
            render_carries(scratch, *fit())
    else:
        import subprocess
        from tempfile import TemporaryDirectory

        with TemporaryDirectory(dir=FOLDER / "out") as scratch:
            subprocess.run([str(BLENDER), "-b", "--factory-startup", "--python-exit-code", "1",
                            "-P", __file__, "--", scratch], check=True)
            compose(Path(scratch))
