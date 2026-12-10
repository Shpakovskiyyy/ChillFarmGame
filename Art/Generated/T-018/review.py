"""Render Blender hand checks, or assemble the 2048 px sheets with system Python."""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT))
VIEWS = (("front", "Front"), ("back", "Back"), ("thumb", "Thumb side"), ("quarter", "Three-quarter"))


def make_sheet(name):
    from PIL import Image, ImageDraw, ImageFont

    fonts = Path("C:/Windows/Fonts")
    title = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 58)
    subtitle = ImageFont.truetype(str(fonts / "segoeui.ttf"), 25)
    label = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 26)
    sheet = Image.new("RGB", (2048, 2048), "#252c30")
    draw = ImageDraw.Draw(sheet)
    draw.text((40, 14), name, fill="#ffffff", font=title)
    draw.text((2008, 47), "ChillFarmGame  /  T-018", fill="#c6d5d4", font=subtitle, anchor="ra")

    def card(box, caption, fill="#e9e9e3"):
        draw.rounded_rectangle(box, radius=12, fill=fill)
        draw.text((box[0] + 17, box[1] + 10), caption, fill="#213032", font=label)

    def paste(key, box):
        x, y, w, h = box
        with Image.open(ROOT / "renders" / f"{name}_{key}.png") as render:
            render.thumbnail((w, h), Image.Resampling.LANCZOS)
            sheet.paste(render, (x + (w - render.width) // 2, y + (h - render.height) // 2),
                        render.getchannel("A"))

    for row, (side, label_side) in enumerate((("r", "Right"), ("l", "Left"))):
        for col, (view, caption) in enumerate(VIEWS):
            x = 32 + col * 499
            y = 104 + row * 544
            card((x, y, x + 485, y + 530), f"{label_side}  /  {caption}")
            paste(f"{side}_{view}", (x + 5, y + 48, 475, 477))
    y = 1192
    card((32, y, 770, 2016), "Right hand  /  source and draft")
    paste("old", (33, y + 81, 367, 665))
    paste("r_front", (400, y + 81, 367, 665))
    draw.text((216, 1948), "Source", fill="#364442", font=subtitle, anchor="ma")
    draw.text((584, 1948), "Draft", fill="#364442", font=subtitle, anchor="ma")
    card((787, y, 1253, 2016), "Body proportions")
    paste("body", (793, y + 54, 454, 758))
    card((1270, y, 2016, 2016), "Axe grip study  /  right hand")
    paste("grip", (1280, y + 83, 726, 699))
    draw.rounded_rectangle((1832, 1248, 2004, 1510), radius=9, fill="#d9ded6")
    paste("axe", (1839, 1253, 158, 252))
    (ROOT / "sheets").mkdir(exist_ok=True)
    sheet.save(ROOT / "sheets" / f"{name}.png")


def render_character(name, rest_only=False):
    import bmesh
    import bpy
    from mathutils import Matrix, Vector

    from build import UE_SOURCE, hand_socket, open_character, source_file
    from hands import FITS, Wrist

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

    def isolate(scene, torso, frame):
        obj = bpy.data.objects.new("Review forearm", torso.data.copy())
        scene.collection.objects.link(obj)
        obj.matrix_world = torso.matrix_world
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        local = {v: frame.xyz(v.co) for v in bm.verts}
        available = {f for f in bm.faces if all(-15.0 < local[v].y < 27.0 and
                                               abs(local[v].x) < 16 and abs(local[v].z) < 13 for v in f.verts)}
        seed = min(available, key=lambda f: (f.calc_center_median() - frame.point(0, 5, 0)).length_squared)
        keep = {seed}
        pending = [seed]
        while pending:
            for edge in pending.pop().edges:
                for face in edge.link_faces:
                    if face in available and face not in keep:
                        keep.add(face)
                        pending.append(face)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f not in keep], context="FACES")
        bmesh.ops.bisect_plane(
            bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces), dist=1e-5,
            plane_co=frame.point(0, -12.0, 0), plane_no=frame.along, clear_inner=True,
        )
        bm.to_mesh(obj.data)
        bm.free()
        for other in scene.objects:
            if other.type == "MESH":
                other.hide_render = other != obj
        return obj

    def hand_views(scene, camera, arm, torso, side, old=False):
        frame = Wrist(arm, torso, side, FITS[name])
        obj = isolate(scene, torso, frame)
        front = frame.front
        along = frame.along
        across = frame.across
        views = (front, -front, across + front * 0.49 + along * 0.18,
                 front * 0.80 - across * 0.65 + along * 0.21)
        for (key, _), view in zip(VIEWS, views):
            focus = frame.point(1.0, 7.0, 0.25)
            render(scene, camera, "old" if old else f"{side}_{key}", focus, view,
                   -along, 32.0 * frame.fit.scale, (650, 650))
            if old:
                break
        bpy.data.objects.remove(obj, do_unlink=True)

    arm, torso = open_character(target, name)
    scene, camera = setup()
    for side in "rl":
        hand_views(scene, camera, arm, torso, side)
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

    from grip import render_grip
    frame = Wrist(arm, torso, "r", FITS[name])
    obj = isolate(scene, torso, frame)
    render_grip(name, scene, camera, frame, obj, hand_socket(name, "r"), UE_SOURCE, render)

    arm, torso = open_character(source_file(name), name)
    scene, camera = setup()
    hand_views(scene, camera, arm, torso, "r", old=True)


if __name__ == "__main__":
    if "--sheet" in sys.argv:
        for character in sys.argv[sys.argv.index("--sheet") + 1:]:
            make_sheet(character)
    else:
        args = sys.argv[sys.argv.index("--") + 1:]
        for character in [arg for arg in args if arg != "--rest-only"]:
            render_character(character, rest_only="--rest-only" in args)
