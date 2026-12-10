"""Blender: -- <sandbox>. No arm membrane left, no new holes, other parts unchanged on the three rebuilt farmers."""
import collections
import sys
from math import radians
from pathlib import Path

import bpy
from mathutils import Matrix

sandbox = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")
problems = []


def load(path, name):
    bpy.ops.wm.open_mainfile(filepath=str(path))
    scene = bpy.context.scene
    torso = scene.objects[f"SK_{name}_Torso"]
    arm = torso.find_armature()
    mesh = torso.data
    key = [tuple(round(c, 3) for c in v.co) for v in mesh.vertices]
    edges = collections.Counter()
    for face in mesh.polygons:
        for a, b in face.edge_keys:
            if key[a] != key[b]:
                edges[tuple(sorted((key[a], key[b])))] += 1
    opened = sum(count == 1 for count in edges.values())
    world = [torso.matrix_world @ v.co for v in mesh.vertices]
    stretched = {}
    for side in "lr":
        ids = {g.index for g in torso.vertex_groups if g.name in (f"upperarm_{side}", f"lowerarm_{side}", f"hand_{side}")
               or (g.name.endswith(f"_{side}") and g.name.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky"))}
        share = []
        for v in mesh.vertices:
            total = sum(g.weight for g in v.groups)
            share.append(sum(g.weight for g in v.groups if g.group in ids) / total if total else 0.)
        head = arm.matrix_world @ arm.data.bones[f"upperarm_{side}"].head_local
        elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
        ceiling = elbow.z + (head.z - elbow.z) * .2
        found = set()
        for angle in (50, -50):
            turn = Matrix.Rotation(radians(angle), 3, "X")
            posed = [p.lerp(head + turn @ (p - head), s) for p, s in zip(world, share)]
            for face in mesh.polygons:
                if face.center.z >= ceiling:
                    continue
                for a, b in face.edge_keys:
                    length = (posed[a] - posed[b]).length
                    if length > 3 and length > 2.2 * max((world[a] - world[b]).length, .3):
                        found.add(face.index)
        stretched[side] = len(found)
    others = {part: (len(scene.objects[f"SK_{name}_{part}"].data.vertices), len(scene.objects[f"SK_{name}_{part}"].data.polygons))
              for part in ("Head", "Legs", "Feet")}
    unweighted = sum(1 for v in mesh.vertices if abs(sum(g.weight for g in v.groups) - 1) > .02)
    return opened, stretched, others, len(arm.data.bones), unweighted, len(mesh.polygons)


for name in ("YoungFarmer", "GirlFarmer", "BeardedFarmer"):
    path = sandbox / "out" / name / f"{name}.blend"
    if not path.is_file() or not (path.parent / f"SK_{name}_Torso.fbx").is_file():
        problems.append(f"{name}: blend or Torso FBX missing")
        continue
    before = load(SOURCE / name / f"{name}.blend", name)
    after = load(path, name)
    print(f"CHECK {name}: open edges {before[0]} -> {after[0]}, stretched {before[1]} -> {after[1]}, "
          f"torso faces {before[5]} -> {after[5]}, unnormalised {after[4]}")
    if max(after[1].values()) > 6:
        problems.append(f"{name}: membrane still stretches {after[1]}")
    if after[0] > before[0]:
        problems.append(f"{name}: more open edges than before ({before[0]} -> {after[0]})")
    if after[2] != before[2]:
        problems.append(f"{name}: Head, Legs or Feet changed {before[2]} -> {after[2]}")
    if after[3] != before[3]:
        problems.append(f"{name}: bone count changed")
    if after[4] > before[4]:
        problems.append(f"{name}: new unnormalised weights")
print("PROBLEMS", problems)
if problems:
    raise SystemExit(1)
