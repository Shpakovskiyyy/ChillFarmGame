"""Render Blender hand checks, or assemble the 2048 px sheets with system Python."""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT))
VIEWS = (("front", "Palm"), ("back", "Back"), ("thumb", "Thumb side"), ("quarter", "Three-quarter"))


def make_sheet(name):
    from PIL import Image, ImageDraw, ImageFont

    fonts = Path("C:/Windows/Fonts")
    title = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 58)
    subtitle = ImageFont.truetype(str(fonts / "segoeui.ttf"), 24)
    label = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 25)
    sheet = Image.new("RGB", (2048, 2048), "#292e2d")
    draw = ImageDraw.Draw(sheet)
    draw.text((40, 17), name, fill="#ffffff", font=title)
    draw.text((2008, 58), "Slim A / T-019", fill="#c6d5d4", font=subtitle, anchor="ra")

    def card(col, row, caption):
        x, y = 33 + col * 499, 104 + row * 481
        draw.rounded_rectangle((x, y, x + 485, y + 467), radius=13, fill="#e9e6db")
        draw.text((x + 16, y + 11), caption, fill="#213032", font=label)
        return x, y

    def paste(key, box, fill=False):
        x, y, w, h = box
        with Image.open(ROOT / "renders" / f"{name}_{key}.png") as render:
            if fill:
                render = render.crop(render.getbbox())
            render.thumbnail((w, h), Image.Resampling.LANCZOS)
            sheet.paste(render, (x + (w - render.width) // 2, y + (h - render.height) // 2),
                        render.getchannel("A"))

    for row, (side, label_side) in enumerate((("r", "Right"), ("l", "Left"))):
        for col, (view, caption) in enumerate(VIEWS):
            x, y = card(col, row, f"{label_side} / {caption}")
            paste(f"{side}_{view}", (x + 8, y + 43, 469, 417))
    x, y = card(0, 2, "Previous hand / Slim A")
    paste("old", (x + 2, y + 45, 237, 410))
    paste("r_compare", (x + 246, y + 45, 237, 410))
    x, y = card(1, 2, "Cheek / Forearm")
    paste("face", (x + 6, y + 55, 267, 371), True)
    paste("r_front", (x + 275, y + 47, 204, 408))
    x, y = card(2, 2, "Front")
    paste("body", (x + 12, y + 45, 461, 414), True)
    x, y = card(3, 2, "Back")
    paste("body_back", (x + 12, y + 45, 461, 414), True)
    for col, (side, angle, caption) in enumerate((("r", "a", "Right axe grip / Thumb"),
                                                    ("r", "b", "Right axe grip / Fingers"),
                                                    ("l", "a", "Left axe grip / Thumb"),
                                                    ("l", "b", "Left axe grip / Fingers"))):
        x, y = card(col, 3, caption)
        paste(f"{side}_grip_{angle}", (x + 7, y + 43, 470, 417))
        if angle == "a":
            draw.rounded_rectangle((x + 357, y + 54, x + 468, y + 215), radius=7, fill="#dedfd3")
            paste(f"{side}_axe", (x + 364, y + 58, 97, 150))
    (ROOT / "sheets").mkdir(exist_ok=True)
    sheet.save(ROOT / "sheets" / f"{name}.png")


def make_master_review(names):
    from PIL import Image, ImageDraw, ImageFont

    renders = ROOT / "renders"
    font_path = Path("C:/Windows/Fonts/segoeui.ttf")
    font = ImageFont.truetype(str(font_path), 28)

    def board(path, entries, columns, cell):
        rows = (len(entries) + columns - 1) // columns
        canvas = Image.new("RGB", (columns * cell[0], rows * cell[1]), "#e9e6db")
        draw = ImageDraw.Draw(canvas)
        for i, (filename, label) in enumerate(entries):
            x, y = (i % columns) * cell[0], (i // columns) * cell[1]
            with Image.open(renders / filename) as render:
                render.thumbnail((cell[0] - 8, cell[1] - 37), Image.Resampling.LANCZOS)
                canvas.paste(render, (x + (cell[0] - render.width) // 2, y + 4), render.getchannel("A"))
            draw.text((x + cell[0] // 2, y + cell[1] - 34), label, fill="#233231", font=font, anchor="mt")
        canvas.save(renders / path)

    poses = ("source", "rest", "rest_side", "fist", "pinky", "ring", "middle", "index", "thumb")
    labels = ("Generated source", "Rigged rest", "Rest profile", "Master fist",
              "Pinky flex", "Ring flex", "Middle flex", "Index flex", "Thumb flex")
    board("Hand_A_comparison.png", [(f"Hand_A_{pose}.png", label) for pose, label in zip(poses, labels)],
          3, (440, 470))
    pairs = [entry for name in names for entry in
             (("Hand_A_source.png", "Generated source"), (f"{name}_slim.png", name))]
    board("Slim_A_fit_comparisons.png", pairs, 4, (405, 430))


def render_character(name, rest_only=False):
    import json
    import bmesh
    import bpy
    from mathutils import Matrix, Vector

    from build import open_character, socket_manifest, source_file
    from grip import apply_grip, load_axe, socket_matrix
    from hands import FITS, Wrist
    from skin import CUFF_RANGE
    from master import PALM_JOIN

    target = ROOT / "out" / name / f"{name}.blend"
    output = ROOT / "renders"
    output.mkdir(exist_ok=True)

    def setup():
        scene = bpy.context.scene
        bpy.ops.object.camera_add()
        camera = bpy.context.object
        camera.data.type = "ORTHO"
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
        scene.display.render_aa = "16"
        scene.view_settings.view_transform = "Standard"
        scene.view_settings.look = "None"
        scene.render.film_transparent = True
        scene.render.resolution_percentage = 100
        scene.render.image_settings.file_format = "PNG"
        scene.render.image_settings.color_mode = "RGBA"
        return scene, camera

    def render(scene, camera, label, focus, view, up, span, size):
        view = view.normalized()
        right = up.cross(view).normalized()
        up = view.cross(right)
        camera.matrix_world = Matrix((right, up, view)).transposed().to_4x4()
        camera.location = focus + view * 240
        camera.data.ortho_scale = span
        scene.render.resolution_x, scene.render.resolution_y = size
        scene.render.filepath = str(output / f"{name}_{label}.png")
        bpy.ops.render.render(write_still=True)

    def isolate(scene, torso, frame, posed=False):
        if posed:
            evaluated = torso.evaluated_get(bpy.context.evaluated_depsgraph_get())
            mesh = bpy.data.meshes.new_from_object(evaluated)
        else:
            mesh = torso.data.copy()
        obj = bpy.data.objects.new("Review forearm", mesh)
        scene.collection.objects.link(obj)
        obj.matrix_world = torso.matrix_world
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        local = {v: frame.xyz(v.co) for v in bm.verts}
        available = {f for f in bm.faces if all(-28.0 < local[v].y < 27.0 and
                                               abs(local[v].x) < (12 if local[v].y < 0 else 17)
                                               and abs(local[v].z) < (11 if local[v].y < 0 else 17)
                                               for v in f.verts)}
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f not in available], context="FACES")
        clip = min(CUFF_RANGE[name][0] + .55, -8.5) / frame.fit.scale
        bmesh.ops.bisect_plane(
            bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces), dist=1e-5,
            plane_co=frame.point(0, clip, 0), plane_no=frame.along, clear_inner=True,
        )
        seed = min(bm.faces, key=lambda f: (f.calc_center_median() - frame.point(0, 5, 0)).length_squared)
        keep = {seed}
        pending = [seed]
        while pending:
            for edge in pending.pop().edges:
                for face in edge.link_faces:
                    if face not in keep:
                        keep.add(face)
                        pending.append(face)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f not in keep], context="FACES")
        bm.to_mesh(obj.data)
        bm.free()
        for other in scene.objects:
            if other.type == "MESH":
                other.hide_render = other != obj
        return obj

    def hand_views(scene, camera, arm, torso, side, old=False):
        frame = (Wrist(arm, torso, side, FITS[name]) if old
                 else Wrist.from_weld(arm, torso, side, FITS[name]))
        obj = isolate(scene, torso, frame)
        front = frame.front
        along = frame.along
        across = frame.across
        views = (front, -front, across + front * 0.49 + along * 0.18,
                 front * 0.80 - across * 0.65 + along * 0.21)
        clip_cm = min(CUFF_RANGE[name][0] + .55, -8.5)
        span_cm = 22.8 * frame.fit.scale - clip_cm
        if old or side == "r":
            comparison_center = (24.4 + clip_cm / frame.fit.scale) / 2
            render(scene, camera, "old" if old else "r_compare", frame.point(.2, comparison_center, .25),
                   front, -along, 27.1 * frame.fit.scale - clip_cm, (760, 760))
        if not old:
            for (key, _), view in zip(VIEWS, views):
                middle_y = (20.1 + clip_cm / frame.fit.scale) / 2
                focus = frame.point(.2, middle_y, .25)
                render(scene, camera, f"{side}_{key}", focus, view, -along, span_cm, (760, 760))
        bpy.data.objects.remove(obj, do_unlink=True)

    arm, torso = open_character(target, name)
    scene, camera = setup()
    for side in "rl":
        hand_views(scene, camera, arm, torso, side)

    # Match the generated source camera, with the same scale and the same
    # origin, and crop the attached wrist so the slim shape is easy to compare.
    frame = Wrist.from_weld(arm, torso, "r", FITS[name])
    isolated = isolate(scene, torso, frame)
    # The detached source has a scanner stub, so the comparison uses the
    # generation's own cut plane on the fitted side.
    bm = bmesh.new()
    bm.from_mesh(isolated.data)
    bmesh.ops.bisect_plane(
        bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces), dist=1e-5,
        plane_co=frame.point(0, PALM_JOIN, 0), plane_no=frame.along, clear_inner=True,
    )
    bm.to_mesh(isolated.data)
    bm.free()
    render(scene, camera, "slim", frame.point(0, 8.5, 1), frame.front, frame.along,
           26 * frame.fit.scale, (760, 760))
    bpy.data.objects.remove(isolated, do_unlink=True)
    if rest_only:
        return

    for obj in scene.objects:
        if obj.type == "MESH":
            obj.hide_render = False
    head = scene.objects[f"SK_{name}_Head"]
    if head.data.shape_keys and "UnderHat" in head.data.shape_keys.key_blocks:
        head.data.shape_keys.key_blocks["UnderHat"].value = 1.0
    bpy.context.view_layer.update()
    z_min = min(v[2] for v in scene.objects[f"SK_{name}_Feet"].bound_box)
    z_max = max(v[2] for obj in scene.objects if obj.type == "MESH" for v in obj.bound_box)
    height = z_max - z_min
    render(scene, camera, "body", Vector((0, 0, (z_min + z_max) * 0.5)), Vector((0, -1, 0)),
           Vector((0, 0, 1)), height * 1.11, (650, 840))

    render(scene, camera, "body_back", Vector((0, 0, (z_min + z_max) * 0.5)), Vector((0, 1, 0)),
           Vector((0, 0, 1)), height * 1.11, (650, 840))

    for obj in scene.objects:
        if obj.type == "MESH":
            obj.hide_render = obj != head
    z_head = [corner[2] for corner in head.bound_box]
    render(scene, camera, "face", Vector((0, -2, max(z_head) - .107 * height)), Vector((0, -1, 0)),
           Vector((0, 0, 1)), .37 * height, (760, 760))

    apply_grip(arm, json.loads(arm["t019_grip"]))
    sockets = {socket["bone"]: socket for socket in socket_manifest(name)["sockets"]}
    axe, tool = load_axe()
    scene.collection.objects.link(axe)
    for side in "rl":
        frame = Wrist.from_weld(arm, torso, side, FITS[name])
        obj = isolate(scene, torso, frame, posed=True)
        axe.hide_render = False
        outside = socket_matrix(sockets[f"hand_{side}"])
        axe.matrix_world = outside @ tool
        focus = outside.translation - frame.front * .5 - frame.along * 2.0
        for key, view in (("a", frame.across * .90 + frame.front * .50 - frame.along * .25),
                          ("b", -frame.across * .92 + frame.front * .38 + frame.along * .39)):
            render(scene, camera, f"{side}_grip_{key}", focus, view,
                   -frame.along + frame.across * .60, 28.5 * frame.fit.scale, (800, 800))
        shaft = outside.to_3x3().col[2]
        render(scene, camera, f"{side}_axe", outside.translation + shaft * 20,
               frame.front + frame.along * .35, shaft, 75, (410, 730))
        bpy.data.objects.remove(obj, do_unlink=True)

    arm, torso = open_character(source_file(name), name)
    scene, camera = setup()
    hand_views(scene, camera, arm, torso, "r", old=True)


if __name__ == "__main__":
    if "--sheet" in sys.argv:
        names = sys.argv[sys.argv.index("--sheet") + 1:]
        for character in names:
            make_sheet(character)
        if len(names) == 6:
            make_master_review(names)
    else:
        args = sys.argv[sys.argv.index("--") + 1:]
        for character in [arg for arg in args if arg != "--rest-only"]:
            render_character(character, rest_only="--rest-only" in args)
