"""Checks the pad data Unreal holds against what blender_tree_pads.py wrote, for every LOD.

  blender -b -P tools/blender_check_tree_pads.py -- <props_pads folder> [Name ...]

Reads roundtrip/<Name>.fbx (exported by ue_import_tree_pads.py). Every triangle must belong to one known pad or to
the wood, every pad must survive in every LOD, and every pad's vertices must lie within its radius.
LOD 0 must be exact (0.5 cm). Simplifying moves rim vertices: LOD 1 may pass the radius by 10% of it, LOD 2, seen only
from far beyond the see-through opening, by 15%.
"""
import json, os, sys
import bpy
import numpy as np

root, *names = sys.argv[sys.argv.index('--') + 1:]
bad = 0
for name in names:
    with open(os.path.join(root, 'Trees', f'SM_{name}.json')) as f:
        pads = np.array([[*p['centre'], p['radius']] for p in json.load(f)['pads']] + [[0, 0, 0, 0]], float)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=os.path.join(root, 'roundtrip', f'{name}.fbx'))
    meshes = sorted((o for o in bpy.data.objects if o.type == 'MESH'), key=lambda o: -len(o.data.polygons))
    result, ok = [], len(meshes) == 3
    for obj in meshes:
        mesh = obj.data
        n = len(mesh.loops)
        layers = []
        for layer in list(mesh.uv_layers)[2:4]:
            uv = np.empty(n * 2, np.float32)
            layer.data.foreach_get('uv', uv)
            layers.append(uv.reshape(-1, 2).astype(float))
        if len(layers) < 2:
            ok = False
            result.append('no pad UVs')
            continue
        # The exporter turns V round again.
        found = np.stack([layers[0][:, 0], 1 - layers[0][:, 1], layers[1][:, 0] - 8192, -(1 - layers[1][:, 1]) - 4096], 1)
        off = np.abs(found[:, None] - pads[None]).max(-1)
        part = off.argmin(1)
        unknown = int((off.min(1) > 0.25).sum())
        corners = part.reshape(-1, 3)
        mixed = int((corners != corners[:, :1]).any(1).sum())
        missing = len(pads) - len(np.unique(part))
        vert = np.empty(n, np.int32)
        mesh.loops.foreach_get('vertex_index', vert)
        co = np.array([(obj.matrix_world @ v.co)[:] for v in mesh.vertices])
        scale = 100.0 if np.abs(co).max() < 50 else 1.0
        at = co[vert] * scale * (1, -1, 1)
        own = part < len(pads) - 1
        reach = np.linalg.norm(at - pads[part, :3], axis=1) - pads[part, 3]
        over = float(reach[own].max()) if own.any() else 0.0
        share = float((reach[own] / pads[part[own], 3]).max()) if own.any() else 0.0
        level = meshes.index(obj)
        ok &= unknown == 0 and mixed == 0 and missing == 0 and (over < 0.5 if level == 0 else share < (0.10, 0.15)[level - 1])
        result.append(f'{len(mesh.polygons)} tris, unknown {unknown}, mixed {mixed}, lost parts {missing}, past radius {over:.1f} cm ({share:.0%})')
    bad += not ok
    print('[check]', 'ok ' if ok else 'BAD', name, '|', ' | '.join(result), flush=True)
print(f'[check] {len(names) - bad} of {len(names)} trees pass')
