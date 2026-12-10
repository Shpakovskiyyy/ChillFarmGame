"""Render the three comparison poses from each saved modular farmer blend."""

import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


ROOT = Path(__file__).resolve().parent
POSES = {"rest": 0, "swing_a": 50, "swing_b": -50}
WIDTH, HEIGHT = 760, 600


def pose_arms(arm, angle):
    for bone in arm.pose.bones:
        bone.matrix_basis.identity()
    bpy.context.view_layer.update()
    for side, sign in (("l", 1), ("r", -1)):
        upper = arm.pose.bones[f"upperarm_{side}"]
        head = upper.bone.head_local
        upper.matrix = (
            Matrix.Translation(head)
            @ Matrix.Rotation(math.radians(sign * angle), 4, "X")
            @ Matrix.Translation(-head)
            @ upper.bone.matrix_local
        )
        bpy.context.view_layer.update()


def views(arm, height, swing, name):
    bone = arm.data.bones
    chest = bone["spine_03"].head_local
    target = (0, (chest.y + bone["pelvis"].head_local.y) / 2, height * .5)
    span = height * 1.09
    yield "front", target, (0, -1, 0), span
    yield "side", target, (1, 0, 0), span
    yield "back", target, (0, 1, 0), span
    for side, sign in (("l", 1), ("r", -1)):
        upper = bone[f"upperarm_{side}"].head_local
        elbow = bone[f"lowerarm_{side}"].head_local
        centre = upper.lerp(elbow, .70)
        centre.z -= height * .062
        # Look obliquely into the opening on the side opposite the swung forearm.
        direction = (sign * .80, -1 if swing == 0 else -sign * swing / 50, -.28)
        yield side, centre, direction, height * .36
        axis = (elbow - upper).normalized()
        inward = Vector((-sign, 0, -.7))
        inward = (inward - axis * inward.dot(axis)).normalized()
        transform = arm.pose.bones[f"upperarm_{side}"].matrix @ bone[f"upperarm_{side}"].matrix_local.inverted()
        centre = elbow + axis * height * .012 + inward * height * .036
        direction = inward + axis * .30 + Vector((0, -.17, 0))
        if swing == 0:
            # At rest the torso blocks a medial view of the cuff.
            direction = Vector((sign * .38, -1, -.62))
        yield f"cuff_{side}", transform @ centre, transform.to_3x3() @ direction, height * .155
    if name == "YoungFarmer":
        direction = (-.68, -.75, .16) if swing == 0 else (-1, .30, .08)
        yield "knot_r", (-17.5, -4.5, 63.5), direction, 24.


def render(name, version, *only):
    folder = name if version == "after" else f"before_{name}"
    bpy.ops.wm.open_mainfile(filepath=str(ROOT / "out" / folder / f"{name}.blend"))
    scene = bpy.context.scene
    for obj in scene.objects:
        obj.hide_render = not obj.name.startswith(f"SK_{name}_")
    torso = scene.objects[f"SK_{name}_Torso"]
    arm = torso.find_armature()
    if arm.animation_data:
        arm.animation_data.action = None
    head = scene.objects[f"SK_{name}_Head"]
    height = max(v.co.z for v in head.data.vertices)

    scene.render.engine = "BLENDER_WORKBENCH"
    shade = scene.display.shading
    shade.light, shade.color_type = "STUDIO", "TEXTURE"
    shade.show_shadows = False
    shade.show_cavity = False
    shade.show_specular_highlight = False
    shade.background_type = "WORLD"
    if scene.world is None:
        scene.world = bpy.data.worlds.new("Inspection Background")
    scene.world.color = (.075, .082, .095)
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x = WIDTH
    scene.render.resolution_y = HEIGHT
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.film_transparent = False

    camera = bpy.data.objects.new("Inspection Camera", bpy.data.cameras.new("Inspection Camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    camera.data.clip_end = 1000
    for pose, swing in POSES.items():
        pose_arms(arm, swing)
        for view, target, direction, vertical_span in views(arm, height, swing, name):
            if only and view not in only:
                continue
            direction = Vector(direction).normalized()
            camera.location = Vector(target) + direction * 300
            camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
            camera.data.ortho_scale = vertical_span * WIDTH / HEIGHT
            scene.render.filepath = str(ROOT / "renders" / f"{name}_{version}_{pose}_{view}.png")
            bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    name, version, *views_to_render = sys.argv[sys.argv.index("--") + 1:]
    for version in ("before", "after") if version == "pair" else (version,):
        render(name, version, *views_to_render)
