"""Render matched Blender close-ups and assemble labeled PNG comparison sheets."""
import math
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
BEFORE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")
BLENDER = Path("W:/Dev/Blender/blender.exe")
CELL = 640

# Target (Blender cm), width (cm), azimuth, elevation.
VIEWS = {
    "GirlFarmer": {
        "underarm_rest": ((20, 0, 79), 33, 47, -6),
        "underarm_forward": ((20, 0, 79), 33, 99, -6),
        "underarm_back": ((20, 1, 79), 33, 135, -6),
        "underarm_out": ((20, 0, 79), 33, 45, -12),
        "collar_torso": ((0, 2, 94), 33, 157, 2),
        "collar_full": ((0, 2, 94), 33, 157, 2),
        "collar_body": ((0, 0, 71), 151, 157, 2),
    },
    "BeardedFarmer": {
        "underarm_rest": ((24, 0, 87), 38, 48, -6),
        "underarm_forward": ((24, 0, 87), 38, 66, -6),
        "underarm_back": ((24, 1, 87), 38, 138, -7),
        "underarm_out": ((24, 0, 87), 38, 50, -12),
        "cuffs_rest_front": ((0, 1, 32), 37, 0, 1),
        "cuffs_rest_back": ((0, 1, 32), 37, 180, 1),
        "cuffs_rest_three_quarter": ((0, 1, 32), 37, 48, -5),
        "cuffs_step_front": ((0, 1, 33), 46, 0, 1),
        "cuffs_step_back": ((0, 1, 33), 46, 180, 1),
        "cuffs_step_three_quarter": ((0, 1, 33), 46, 48, -5),
    },
}
CUFF_VIEWS = tuple(name for name in VIEWS["BeardedFarmer"] if name.startswith("cuffs_"))
POSES = {"forward": ("X", -38), "back": ("X", 35), "out": ("Y", -40)}


def render(character, stage, names):
    import bpy
    from mathutils import Matrix, Vector

    base = BEFORE if stage == "before" else HERE / "out"
    bpy.ops.wm.open_mainfile(filepath=str(base / character / f"{character}.blend"))
    scene = bpy.context.scene
    arm = next(obj for obj in scene.objects if obj.type == "ARMATURE")
    camera = bpy.data.objects.new("Detail camera", bpy.data.cameras.new("Detail camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    camera.data.clip_end = 2000
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x = scene.render.resolution_y = CELL
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    shading = scene.display.shading
    shading.light = "FLAT"
    shading.color_type = "TEXTURE"
    shading.show_shadows = False
    shading.show_cavity = False
    shading.show_object_outline = False
    shading.background_type = "WORLD"
    scene.world = bpy.data.worlds.new('Detail background')
    scene.world.color = (0.18, 0.23, 0.31)
    for name in names:
        target, scale, azimuth, elevation = VIEWS[character][name]
        shading.light = "STUDIO" if name in CUFF_VIEWS else "FLAT"
        for obj in scene.objects:
            if obj.type == "MESH":
                obj.hide_render = obj.name.startswith("SM_") or (
                    name == "collar_torso" and not obj.name.endswith("_Torso")
                )
        for bone in arm.pose.bones:
            bone.matrix_basis.identity()
        bpy.context.view_layer.update()
        moves = []
        move = POSES.get(name.removeprefix("underarm_"))
        if move:
            moves.append(("upperarm_l", *move))
        if name.startswith("cuffs_step_"):
            moves.extend((("thigh_l", "X", -14), ("thigh_r", "X", 11),
                          ("thigh_l", "Y", -7), ("thigh_r", "Y", 7)))
        for bone_name, axis, angle in moves:
            bpy.context.view_layer.update()
            bone = arm.pose.bones[bone_name]
            pivot = bone.matrix.translation.copy()
            bone.matrix = (Matrix.Translation(pivot)
                           @ Matrix.Rotation(math.radians(angle), 4, axis)
                           @ Matrix.Translation(-pivot) @ bone.matrix)
        bpy.context.view_layer.update()
        az, el = map(math.radians, (azimuth, elevation))
        direction = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
        camera.location = Vector(target) + direction * 400
        camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        camera.data.ortho_scale = scale
        scene.render.filepath = str(HERE / "probe" / f"{character}_{stage}_{name}.png")
        bpy.ops.render.render(write_still=True)


def assemble(only=None):
    from PIL import Image, ImageDraw, ImageFont

    groups = {
        f"underarm_{character}": (character, list(VIEWS[character])[:4]) for character in VIEWS
    }
    groups["collar_GirlFarmer"] = ("GirlFarmer", ["collar_torso", "collar_full", "collar_body"])
    groups["cuffs_BeardedFarmer"] = ("BeardedFarmer", CUFF_VIEWS)
    font = ImageFont.load_default(size=20)
    gutter, header = 8, 36
    for sheet, (character, names) in groups.items():
        if only is not None and sheet != only:
            continue
        canvas = Image.new("RGB", (2 * CELL + gutter, len(names) * (CELL + header)), "#202838")
        draw = ImageDraw.Draw(canvas)
        for row, name in enumerate(names):
            y = row * (CELL + header)
            label = {"collar_torso": "Torso alone", "collar_full": "Assembled collar",
                     "collar_body": "Full body"}
            if name in CUFF_VIEWS:
                _, pose, view = name.split("_", 2)
                label[name] = f"{'Mid-step' if pose == 'step' else 'Rest'} / {view.replace('_', '-').capitalize()}"
            label = label.get(name, name.removeprefix("underarm_").capitalize())
            for column, stage in enumerate(("before", "after")):
                x = column * (CELL + gutter)
                draw.text((x + 12, y + 6), f"{stage.upper()}  /  {label}", fill="white", font=font)
                with Image.open(HERE / "probe" / f"{character}_{stage}_{name}.png") as cell:
                    canvas.paste(cell.convert("RGB"), (x, y + header))
        canvas.save(HERE / "sheets" / f"{sheet}.png")


if __name__ == "__main__":
    if "--" in sys.argv:
        character, stage, *names = sys.argv[sys.argv.index("--") + 1:]
        render(character, stage, names or VIEWS[character])
    else:
        (HERE / "probe").mkdir(exist_ok=True)
        (HERE / "sheets").mkdir(exist_ok=True)
        if "--assemble" not in sys.argv:
            for character in VIEWS:
                for stage in ("before", "after"):
                    subprocess.run([str(BLENDER), "-b", "--factory-startup", "--threads", "4", "--python-exit-code",
                                    "1", "-P", __file__, "--", character, stage], check=True)
        assemble(sys.argv[2] if len(sys.argv) > 2 and sys.argv[1] == "--assemble" else None)

