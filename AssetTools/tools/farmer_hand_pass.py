"""Replace the scanned hands of a built farmer with the rigged five-finger hand.

Runs at the end of blender_modular_farmer.py: reopens <out>/<name>.blend, rolls the forearms so the palms
face the body (farmer_palms.py), swaps both hands on the Torso,
adds the finger bones, fits the tool grip (which may shift the hand sockets) and saves the blend,
sockets.json and the Torso FBX again. The young farmer also exports the shared grip pose.
The hand itself comes from outputs/hand_a_12345_shape.glb (Hunyuan3D) via farmer_hand_master.py.
"""
import json
import os
from pathlib import Path

import bpy

import farmer_bridges
import farmer_grip
import farmer_hand_master
import farmer_hands
import farmer_palms


def apply(out, name):
    if not farmer_hand_master.MASTER.is_file():
        farmer_hand_master.prepare()
    out = Path(out).resolve()
    blend = str(out / f"{name}.blend")
    bpy.ops.wm.open_mainfile(filepath=blend)
    torso = bpy.context.scene.objects[f"SK_{name}_Torso"]
    arm = torso.find_armature()
    manifest = json.loads((out / "sockets.json").read_text())
    farmer_palms.apply(arm, torso, manifest, name)
    frames = farmer_hands.replace_hands(arm, torso, name)
    farmer_bridges.smooth_underarm_normals(torso)
    grips = farmer_grip.fit_grips(arm, torso, frames, manifest)
    (out / "sockets.json").write_text(json.dumps(manifest, indent=2) + "\n")
    arm["farmer_grip"] = json.dumps(grips)
    farmer_grip.apply_grip(arm, grips)
    axe, tool = farmer_grip.load_axe()
    print(f"{name} grip: {farmer_grip.grip_clearance(torso, manifest, axe, tool)}", flush=True)
    mesh = axe.data
    bpy.data.objects.remove(axe)
    bpy.data.meshes.remove(mesh)
    action = farmer_grip.save_grip_action(arm, grips)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=blend)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in (arm, torso):
        obj.select_set(True)
    bpy.context.view_layer.objects.active = torso
    bpy.ops.export_scene.fbx(
        filepath=os.path.join(str(out), f"SK_{name}_Torso.fbx"), use_selection=True,
        object_types={"MESH", "ARMATURE"}, apply_scale_options="FBX_SCALE_NONE",
        global_scale=1.0, axis_forward="-Z", axis_up="Y", mesh_smooth_type="FACE",
        add_leaf_bones=False, use_armature_deform_only=False, bake_anim=False,
        path_mode="COPY", embed_textures=True,
    )
    if name == "YoungFarmer":
        farmer_grip.export_animation(arm, action, out / "A_Farmer_Grip.fbx")
