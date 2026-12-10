"""Verify the shipped Blender/FBX rigs and compare the rebuilt GirlFarmer with production.

Use --rebuild-regression from the writable task folder to regenerate the GirlFarmer files.
The verification command can read those outputs from the repository root.
"""

import json
import math
from pathlib import Path
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from fit_back import (back_geometry, back_placements, measure, placement_matrix, points_in,
                      tool_geometry, tree_for)

SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs")
PRODUCTION = SOURCE / "ue"
PARTS = ("Head", "Torso", "Legs", "Feet")
HEIGHTS = {"Carpenter": 168, "Fisher": 140, "Beekeeper": 148}
SOCKETS = {
    "hand_r_tool": "hand_r", "hand_l_tool": "hand_l", "back_tool": "spine_03",
    "hip_r_tool": "pelvis", "hip_l_tool": "pelvis", "head_hat": "head",
}
WEIGHT_TOLERANCE = 2e-4


def armature():
    arm, = [obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE"]
    return arm


def bones(arm):
    return {b.name: (b.parent.name if b.parent else None, b.matrix_local.to_quaternion())
            for b in arm.data.bones}


def rotation_error(reference, actual):
    assert set(actual) == set(reference), "Bone names differ"
    assert all(value[0] == reference[name][0] for name, value in actual.items()), "Bone hierarchy differs"
    errors = [math.degrees(rotation.rotation_difference(reference[name][1]).angle)
              for name, (_, rotation) in actual.items()]
    return max(min(angle, abs(360 - angle)) for angle in errors)


def triangles(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def sockets(path):
    data = json.loads(path.read_text())
    points = data["sockets"]
    assert len(points) == len(SOCKETS)
    assert {p["name"]: p["bone"] for p in points} == SOCKETS
    for p in points:
        assert all(len(p[field]) == 3 and all(math.isfinite(v) for v in p[field])
                   for field in ("location", "bone_head")), p["name"]
        assert set(p["axes"]) == set("xyz"), p["name"]
        axes = Matrix(tuple(p["axes"][axis] for axis in "xyz")).transposed()
        assert all(abs(column.length - 1) < .001 for column in axes.col), p["name"]
        assert abs(axes.determinant() - 1) < .001, p["name"]
    return data["height_cm"], {p["name"]: p for p in points}


def weights(obj, bone_names):
    groups = {g.index for g in obj.vertex_groups if g.name in bone_names}
    for v in obj.data.vertices:
        attached = [g.weight for g in v.groups if g.weight > 0 and g.group in groups]
        assert attached and abs(sum(attached) - 1) <= WEIGHT_TOLERANCE, f"{obj.name} vertex {v.index}: {attached}"
        assert all(g.group in groups for g in v.groups if g.weight > 0), f"{obj.name} has an orphan weight"


def morph(obj):
    keys = obj.data.shape_keys
    assert keys and "UnderHat" in keys.key_blocks, f"{obj.name} missing UnderHat"
    basis, pressed = keys.reference_key, keys.key_blocks["UnderHat"]
    assert any((before.co - after.co).length > .01 for before, after in zip(basis.data, pressed.data)), (
        f"{obj.name} empty UnderHat")


def read_fbx(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.scale_length = .01
    bpy.ops.import_scene.fbx(filepath=str(path), ignore_leaf_bones=False)
    obj, = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    return obj


def socket_space(socket):
    return Matrix.Translation(Vector(socket["location"])) @ Matrix(
        tuple(socket["axes"][axis] for axis in "xyz")).transposed().to_4x4()


def axe_arm_overlaps(axe, socket, placement, arms):
    """Sample the axe head in the rear and both rear-quarter views."""
    points, faces = axe
    blade = points[faces[points[faces, 2].min(axis=1) > 31.]]
    samples = np.unique(np.concatenate((blade.reshape(-1, 3), blade.mean(axis=1),
                        ((blade + np.roll(blade, 1, axis=1)) / 2).reshape(-1, 3))), axis=0)
    samples = points_in(samples, placement_matrix(socket, placement))
    points, faces = arms
    right = tree_for(points, faces[points[faces, 0].mean(axis=1) < 0])
    counts = []
    for direction in ((0, 1, 0), (.32, 1, .06), (-.32, 1, .06)):
        view = Vector(direction).normalized()
        counts.append(sum(right.ray_cast(Vector(co) + 230 * view, -view)[0] is not None
                          for co in samples))
    return counts


def verify_character(folder, name, reference):
    output = folder / "out" / name
    asset_names = [f"SK_{name}_{slot}" for slot in PARTS]
    accessory_names = [f"SM_{name}_Hat"] + (["SM_Beekeeper_Glasses"] if name == "Beekeeper" else [])
    files = [f"{name}.blend", "sockets.json"] + [f"{asset}.fbx" for asset in asset_names + accessory_names]
    assert all((output / filename).is_file() and (output / filename).stat().st_size
               for filename in files), f"{name}: missing or empty requested output"
    stated_height, points = sockets(output / "sockets.json")
    assert stated_height == HEIGHTS[name]
    bpy.ops.wm.open_mainfile(filepath=str(output / f"{name}.blend"))
    arm = armature()
    error = rotation_error(reference, bones(arm))
    assert error <= .5, f"{name}: rest rotations differ by {error:.4f} degrees"
    parts = {slot: bpy.data.objects[asset] for slot, asset in zip(PARTS, asset_names)}
    attachments = [bpy.data.objects[asset] for asset in accessory_names]
    deform = {bone.name for bone in arm.data.bones if bone.use_deform}
    for obj in parts.values():
        assert obj.parent == arm
        assert any(mod.type == "ARMATURE" and mod.object == arm for mod in obj.modifiers)
        weights(obj, deform)
    morph(parts["Head"])
    extrema = [obj.matrix_world @ v.co for obj in parts.values() for v in obj.data.vertices]
    height = max(v.z for v in extrema) - min(v.z for v in extrema)
    assert abs(height - HEIGHTS[name]) <= 1.5, (name, height)
    for point in points.values():
        bone = arm.data.bones[point["bone"]]
        assert (Vector(point["bone_head"]) - bone.head_local).length < .002, point["name"]
    frame = socket_space(points["head_hat"])
    accessory_counts = {}
    local_bounds = {}
    for obj in attachments:
        assert obj.parent == arm and obj.parent_type == "BONE" and obj.parent_bone == "head"
        assert max(abs(a - b) for r1, r2 in zip(obj.matrix_world, frame) for a, b in zip(r1, r2)) < .002
        accessory_counts[obj.name] = triangles(obj)
        budget = 800 if obj.name.endswith("_Glasses") else 6000
        assert 0 < accessory_counts[obj.name] <= budget, (obj.name, accessory_counts[obj.name], budget)
        local_bounds[obj.name] = [tuple(corner) for corner in obj.bound_box]
    counts = {slot: triangles(obj) for slot, obj in parts.items()}

    parts["Head"].data.shape_keys.key_blocks["UnderHat"].value = 1
    geometry = back_geometry(parts, attachments)
    trees = {label: tree_for(*mesh) for label, mesh in geometry.items()}
    sole = float(geometry["Feet"][0][:, 2].min())
    placements = back_placements()
    overrides = json.loads((output / "sockets.json").read_text())["back_tool_placements"]
    assert set(overrides) == {"fishing_rod", "axe"}
    axis = Vector(points["back_tool"]["axes"]["z"])
    tilt = math.degrees(math.atan2(-axis.x, axis.z))
    assert 43. <= tilt <= 49., (name, tilt)
    print(f"{name} carry tilt {tilt:.1f} degrees", flush=True)
    placements.update(overrides)
    for ident, mesh in tool_geometry().items():
        fit = measure(ident, mesh, points["back_tool"], placements[ident], trees, sole)
        print(f"  {ident}: gap {fit['gap_cm']:.2f} cm, shaft {fit['shaft_penetration_cm']:.2f} cm, "
              f"{fit['nonshaft_torso_faces']} non-shaft torso faces, {fit['forbidden_faces']} other faces, "
              f"{fit['below_soles_cm']:.2f} cm below soles", flush=True)
        if ident == "axe":
            overlaps = axe_arm_overlaps(mesh, points["back_tool"], placements[ident], geometry["Arms"])
            print(f"  axe right-arm projection: {overlaps} samples", flush=True)
            assert not any(overlaps), (name, ident, overlaps)
        assert (fit["gap_cm"] <= 3. and fit["shaft_penetration_cm"] <= 1.
                and fit["below_soles_cm"] <= .001 and not fit["nonshaft_torso_faces"]
                and not fit["forbidden_faces"]), (name, ident, fit)

    export_rig = None
    for slot, asset in zip(PARTS, asset_names):
        obj = read_fbx(output / f"{asset}.fbx")
        imported = bones(armature())
        if export_rig is None:
            export_rig = imported
        assert rotation_error(export_rig, imported) <= .5, f"{asset} differs from sibling FBX rigs"
        fbx_error = rotation_error(reference, imported)
        assert fbx_error <= .5, f"{asset} differs from Farmer.blend by {fbx_error:.4f} degrees"
        assert triangles(obj) == counts[slot], (asset, triangles(obj), counts[slot])
        weights(obj, deform)
        if slot == "Head":
            morph(obj)
    for asset, count in accessory_counts.items():
        obj = read_fbx(output / f"{asset}.fbx")
        assert not any(o.type == "ARMATURE" for o in bpy.context.scene.objects)
        assert triangles(obj) == count
        world_bounds = [tuple(obj.matrix_world @ Vector(corner)) for corner in obj.bound_box]
        for axis in range(3):
            before = [p[axis] for p in local_bounds[asset]]
            after = [p[axis] for p in world_bounds]
            assert abs(min(before) - min(after)) < .02 and abs(max(before) - max(after)) < .02, (
                f"{asset}: FBX bounds moved from socket space")
    print(f"{name}: {height:.2f} cm, {error:.4f} degrees rest error, {counts}, accessories {accessory_counts}",
          flush=True)


def rebuild_regression(folder):
    out = folder / "out" / "regression"
    command = [bpy.app.binary_path, "-b", "--factory-startup", "--python-exit-code", "1",
               "-t", "6", "-P", str(folder / "blender_modular_farmer.py"), "--",
               str(SOURCE / "char_girl_nohat_textured.glb"), str(PRODUCTION / "Farmer.blend"),
               str(out), "GirlFarmer"]
    run = subprocess.run(command, cwd=folder, capture_output=True, text=True, errors="replace", timeout=180)
    assert run.returncode == 0, run.stdout + run.stderr


def regression(folder):
    out = folder / "out" / "regression"
    production = PRODUCTION / "GirlFarmer"
    assert sockets(production / "sockets.json") == sockets(out / "sockets.json"), "GirlFarmer sockets changed"

    def part_counts(path):
        bpy.ops.wm.open_mainfile(filepath=str(path / "GirlFarmer.blend"))
        return {slot: triangles(bpy.data.objects[f"SK_GirlFarmer_{slot}"]) for slot in PARTS}

    counts = part_counts(out)
    assert counts == part_counts(production), f"GirlFarmer triangle counts changed: {counts}"
    print(f"GirlFarmer regression: {counts}, all six sockets match production", flush=True)


def main(folder, *, rebuild=False):
    if rebuild:
        rebuild_regression(folder)
    bpy.ops.wm.open_mainfile(filepath=str(PRODUCTION / "Farmer.blend"))
    reference = bones(armature())
    for name in HEIGHTS:
        verify_character(folder, name, reference)
    regression(folder)


if __name__ == "__main__":
    folder, *options = sys.argv[sys.argv.index("--") + 1:]
    main(Path(folder).resolve(), rebuild="--rebuild-regression" in options)
