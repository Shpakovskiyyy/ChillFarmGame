"""Render the modular, posing and carry checks and assemble the 2048 px review sheets.

Blender: -b --factory-startup --python-exit-code 1 -P review.py -- Carpenter
System Python: review.py --sheet Carpenter
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
PARTS = ("Head", "Torso", "Legs", "Feet")
PANELS = (
    ("front", "Headwear on / front"), ("side", "Headwear on / side"),
    ("back", "Headwear on / back"), ("quarter", "Headwear on / quarter"),
    ("no_hat", "Headwear off"), ("hide_head", "Head hidden"),
    ("hide_torso", "Torso hidden"), ("hide_legs", "Legs hidden"),
    ("hide_feet", "Feet hidden"), ("walk", "Walk / thighs \u00b130\u00b0"),
    ("turn", "Head turn / 40\u00b0"), ("axe", "Back tool / axe"),
)


def make_sheet(name):
    from PIL import Image, ImageDraw, ImageFont

    fonts = Path("C:/Windows/Fonts")
    title = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 43)
    label = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 24)
    regular = ImageFont.truetype(str(fonts / "segoeui.ttf"), 25)
    sheet = Image.new("RGB", (2048, 2048), "#1b2529")
    draw = ImageDraw.Draw(sheet)
    draw.text((34, 20), name, fill="#f3f5f2", font=title)
    draw.text((2012, 39), "CHILLFARM  /  MODULAR RIG", fill="#b9cdc6", font=regular, anchor="ra")
    for i, (key, caption) in enumerate(PANELS):
        left = 34 + i % 4 * 500
        top = 88 + i // 4 * 646
        width, height = 480, 628
        draw.rounded_rectangle((left, top, left + width, top + height), radius=9, fill="#e2e8e3")
        with Image.open(ROOT / "renders" / f"{name}_{key}.png") as image:
            image.thumbnail((width - 10, height - 46), Image.Resampling.LANCZOS)
            sheet.paste(image, (left + (width - image.width) // 2, top + 44), image)
        draw.text((left + 14, top + 12), caption, fill="#182824", font=label)
    (ROOT / "sheets").mkdir(exist_ok=True)
    sheet.save(ROOT / "sheets" / f"{name}.png")


def make_comparison(name):
    from PIL import Image, ImageDraw, ImageFont

    labels = {
        "Fisher": (("sleeves", "Sleeve joins"), ("braid", "Braid"),
                   ("collar", "Collar with Head hidden"), ("collar_turn", "Collar in the head turn")),
        "Carpenter": (("trousers", "Trousers with Torso hidden"),
                      ("trousers_back", "Rear trousers with Torso hidden")),
        "Beekeeper": (("cuff_l_front", "Left cuff / front"), ("cuff_r_front", "Right cuff / front"),
                      ("cuff_l_back", "Left cuff / rear"), ("cuff_r_back", "Right cuff / rear")),
    }
    panels = (*labels[name], ("axe_back", "Axe / rear"), ("axe_oblique", "Axe / rear quarter"))
    font = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 22)
    title = ImageFont.truetype("C:/Windows/Fonts/segoeuib.ttf", 30)
    width, height, padding = 398, 490, 14
    block_width, block_height = 2 * width + 3 * padding, height + 80
    sheet = Image.new("RGB", (2 * block_width + padding, ((len(panels) + 1) // 2) * block_height + 62),
                      "#1b2529")
    draw = ImageDraw.Draw(sheet)
    draw.text((padding, 12), f"{name} / Round 3", fill="#f3f5f2", font=title)
    for i, (key, caption) in enumerate(panels):
        left = padding + (i % 2) * block_width
        top = 60 + (i // 2) * block_height
        draw.text((left, top), caption, fill="#f3f5f2", font=font)
        for column, version in enumerate(("before", "after")):
            x = left + column * (width + padding)
            draw.text((x, top + 28), version.title(), fill="#b9cdc6", font=font)
            with Image.open(ROOT / "renders" / f"{name}_r3_{key}_{version}.png") as render:
                render.thumbnail((width, height), Image.Resampling.LANCZOS)
                draw.rectangle((x, top + 56, x + width - 1, top + 55 + height), fill="#e2e8e3")
                sheet.paste(render, (x + (width - render.width) // 2, top + 56), render)
    sheet.save(ROOT / "renders" / f"{name}_r3_comparison.png")


def render_character(name, comparison=None):
    import json
    from math import radians

    import bpy
    from mathutils import Matrix, Vector

    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT))
    from fit_back import back_placements, load_tool, placement_matrix, tool_entries

    folder = ROOT / "out" / name
    socket_data = json.loads((folder / "sockets.json").read_text())
    height = socket_data["height_cm"]
    bpy.ops.wm.open_mainfile(filepath=str(folder / f"{name}.blend"))
    scene = bpy.context.scene
    arm = next(obj for obj in scene.objects if obj.type == "ARMATURE")
    parts = {slot: bpy.data.objects[f"SK_{name}_{slot}"] for slot in PARTS}
    hats = [obj for obj in scene.objects if obj.type == "MESH" and obj.name.startswith("SM_")]
    hat_key = parts["Head"].data.shape_keys.key_blocks["UnderHat"]
    axe = load_tool(tool_entries()["axe"])
    back = next(point for point in socket_data["sockets"] if point["name"] == "back_tool")
    placements = back_placements()
    placements.update(socket_data.get("back_tool_placements", {}))
    axe.matrix_world = placement_matrix(back, placements["axe"])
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
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.render.film_transparent = True
    scene.render.resolution_x = 760
    scene.render.resolution_y = 940
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"

    def rotate(bone, angle, axis):
        pose = arm.pose.bones[bone]
        at = pose.head.copy()
        rotation = Matrix.Rotation(radians(angle), 4, axis)
        pose.matrix = Matrix.Translation(at) @ rotation @ Matrix.Translation(-at) @ pose.matrix
        bpy.context.view_layer.update()

    def walk(direction):
        for side, sign in (("l", direction), ("r", -direction)):
            rotate(f"thigh_{side}", sign * 30, "X")
            rotate(f"calf_{side}", 23 if sign == -1 else 12, "X")
            rotate(f"upperarm_{side}", sign * -19, "X")
            rotate(f"lowerarm_{side}", -12, "X")

    def render(key, direction, *, on=True, hide=None, pose=None, carry=False, crop=None):
        for bone in arm.pose.bones:
            bone.matrix_basis = Matrix.Identity(4)
        bpy.context.view_layer.update()
        if pose == "walk":
            walk(1)
        elif pose == "reverse":
            walk(-1)
        elif pose == "turn":
            rotate("head", 40, "Z")
        for slot, obj in parts.items():
            obj.hide_render = slot == hide
        for obj in hats:
            obj.hide_render = not on
        axe.hide_render = not carry
        hat_key.value = float(on)
        at, span, x, y = (.53, 1.16, 0, 0) if crop is None else crop
        target = Vector((x * height, y * height, at * height))
        view = Vector(direction).normalized()
        camera.location = target + view * 345
        camera.rotation_euler = (-view).to_track_quat("-Z", "Y").to_euler()
        camera.data.ortho_scale = height * span
        scene.render.filepath = str(ROOT / "renders" / f"{name}_{key}.png")
        bpy.ops.render.render(write_still=True)

    front, side, back, quarter = (0, -1, 0), (1, 0, 0), (0, 1, 0), (.67, -1, .17)
    if comparison:
        def detail(label, direction, **options):
            render(f"r3_{label}_{comparison}", direction, **options)

        detail("axe_back", back, carry=True, crop=(.65, .66, 0, .11))
        detail("axe_oblique", (.32, 1, .06), carry=True, crop=(.65, .66, 0, .11))
        if name == "Fisher":
            detail("sleeves", front, on=False, crop=(.625, .52, 0, 0))
            detail("braid", (-.66, -1, .03), on=False, hide="Torso", crop=(.718, .365, -.13, -.12))
            detail("collar", (.25, 1, .40), on=False, hide="Head", crop=(.658, .26, 0, .06))
            detail("collar_turn", (-.28, 1, .08), on=False, pose="turn", crop=(.714, .32, 0, .07))
        elif name == "Carpenter":
            detail("trousers", (.27, -1, .05), on=False, hide="Torso", crop=(.352, .44, 0, 0))
            detail("trousers_back", back, on=False, hide="Torso", crop=(.352, .44, 0, 0))
        else:
            for side_name, sign in (("l", 1), ("r", -1)):
                for face, direction in (("front", -1), ("back", 1)):
                    detail(f"cuff_{side_name}_{face}", (.38 * sign, direction, .14), on=False,
                           crop=(.508, .265, .204 * sign, 0))
        return

    for label, direction in zip(("front", "side", "back", "quarter"), (front, side, back, quarter)):
        render(label, direction)
    render("no_hat", front, on=False)
    for slot in PARTS:
        render(f"hide_{slot.lower()}", front, on=False, hide=slot)
    render("walk", (.93, -1, .07), pose="walk")
    render("turn", front, pose="turn")
    render("axe", (.32, 1, .04), carry=True)
    render("detail_face", front, crop=(.855, .39, 0, 0))
    render("detail_neck", (.59, -1, .01), on=False, pose="turn", crop=(.721, .32, 0, 0))
    render("detail_separation", front, on=False, hide="Head", crop=(.635, .38, 0, 0))
    render("detail_hem", (.68, -1, .01), on=False, pose="walk", crop=(.317, .65, 0, 0))
    render("detail_reverse", (-.91, -1, .02), on=False, pose="reverse", crop=(.345, .69, 0, 0))
    render("detail_cuffs", front, on=False, hide="Feet", crop=(.14, .36, 0, 0))
    if name in {"Carpenter", "Beekeeper"}:
        render("detail_cloth", (-.91, -1, .02), on=False, pose="reverse", hide="Legs",
               crop=(.345, .69, 0, 0))
    render("detail_carry", side, carry=True, crop=(.52, .78, 0, .08))
    render("detail_axe", (.27, 1, .025), carry=True, crop=(.60, .78, -.035, .10))
    render("detail_waist", (.37, -1, .08), on=False, hide="Torso", crop=(.38, .52, 0, 0))
    if name in {"Fisher", "Carpenter"}:
        render("detail_headwear_back", (.2, 1, .08), crop=(.817, .51, 0, 0))
        render("detail_foot_caps", (.5, -1, .14), on=False, hide="Legs", crop=(.091, .32, 0, 0))
    if name == "Carpenter":
        render("detail_apron", (.68, -1, .01), on=False, pose="walk", hide="Legs", crop=(.317, .65, 0, 0))
    if name == "Beekeeper":
        render("detail_slit", (1, .05, .02), on=False, crop=(.322, .42, 0, 0))
    if name == "Fisher":
        render("detail_sash", (-.53, -1, .08), on=False, hide="Legs", crop=(.46, .42, -.055, 0))
        render("detail_braid", (-.65, -1, .03), on=False, hide="Torso", crop=(.755, .50, -.03, 0))


if __name__ == "__main__":
    if "--sheet" in sys.argv:
        make_sheet(sys.argv[sys.argv.index("--sheet") + 1])
    elif "--pairs" in sys.argv:
        make_comparison(sys.argv[sys.argv.index("--pairs") + 1])
    else:
        render_character(*sys.argv[sys.argv.index("--") + 1:])
