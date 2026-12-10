"""Build T-018 hand drafts in Blender. Pass one or more character names after --."""

import json
from pathlib import Path
import sys
from shutil import copyfile

import bpy

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
UE_SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")
CHARACTERS = ("YoungFarmer", "GirlFarmer", "BeardedFarmer", "Fisher", "Beekeeper", "Carpenter")


def source_file(name):
    base = UE_SOURCE if name in CHARACTERS[:3] else ROOT.parent / "T-015" / "out"
    return base / name / f"{name}.blend"


def open_character(path, name):
    bpy.ops.wm.open_mainfile(filepath=str(path))
    torso = bpy.context.scene.objects[f"SK_{name}_Torso"]
    return torso.find_armature(), torso


def hand_socket(name, side):
    sockets = json.loads(source_file(name).with_name("sockets.json").read_text())["sockets"]
    return next(socket for socket in sockets if socket["name"] == f"hand_{side}_tool")


def build(name):
    from hands import replace_hands

    source = source_file(name)
    target = ROOT / "out" / name
    target.mkdir(parents=True, exist_ok=True)
    staged = target / "source.blend"
    copyfile(source, staged)
    try:
        arm, torso = open_character(staged, name)
        replace_hands(arm, torso, name)
    finally:
        staged.unlink()
    bpy.context.preferences.filepaths.save_version = 0
    copyfile(source.with_name("sockets.json"), target / "sockets.json")
    bpy.ops.wm.save_as_mainfile(filepath=str(target / source.name))
    bpy.ops.object.select_all(action="DESELECT")
    for obj in (arm, torso):
        obj.select_set(True)
    bpy.context.view_layer.objects.active = torso
    bpy.ops.export_scene.fbx(
        filepath=str(target / f"SK_{name}_Torso.fbx"), use_selection=True,
        object_types={"MESH", "ARMATURE"}, apply_scale_options="FBX_SCALE_NONE",
        global_scale=1.0, axis_forward="-Z", axis_up="Y", mesh_smooth_type="FACE",
        add_leaf_bones=False, use_armature_deform_only=False, bake_anim=False,
        path_mode="COPY", embed_textures=True,
    )


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for character in args or CHARACTERS:
        build(character)
