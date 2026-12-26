"""Blender: give every held tool a handle of one radius where the hand takes it, for the Tripo farmers' grip.

    blender.exe -b --factory-startup --python-exit-code 1 -P blender_tool_grips.py -- [--out DIR]

Reads the finished SM_*.blend of blender_farm_tools.py (never writes them) and narrows (the seed bag: widens) only
what the fingers close around: the whole wooden shaft of the long tools, the run of the bar or neck at the grip of
the hanging ones. The origin, the UVs and the texture stay, so sockets and materials do too.
"""
import argparse
from pathlib import Path
import sys

import bpy
import numpy as np

SOURCE = Path('W:/Dev/Hunyuan3D-2/outputs/ue/Tools')
RADIUS = 1.5     # cm: tripo_grip_fit.RADIUS
# name: (radius of what counts as handle around its centre line, z it is fully this radius between, fade beyond)
TOOLS = {
    'Axe': (4.2, (-12, 29), 3), 'Hoe': (4.2, (-20, 60), 4), 'Pickaxe': (4.2, (-14, 39), 3),
    'FishingRod': (3.2, (-22, 18), 4), 'WateringCan': (2.8, (-5, 5), 3), 'HarvestBasket': (3.8, (-6, 6), 4),
    'SeedBag': (2.4, (-4, 4), 2),
}
LONG = ('Axe', 'Hoe', 'Pickaxe', 'FishingRod')
# The basket hangs beside a short farmer's leg: its bowl is narrowed to this, the grip on its bail left as it was.
BOWL_WIDTH = .7
# cm below the grip: narrowed fully from here down, not at all from here up.
BOWL_FROM, BOWL_TO = -18., -2.


def smoothstep(values):
    t = np.clip(values, 0, 1)
    return t * t * (3 - 2 * t)


def centre_line(coords, reach, low, high):
    """The handle's middle and radius slice by slice, followed from the grip both ways."""
    levels = np.arange(low, high + .01, 1.0)
    centres, radii = np.zeros((len(levels), 2)), np.full(len(levels), np.nan)
    start = int(np.argmin(np.abs(levels)))
    for run in (range(start, len(levels)), range(start - 1, -1, -1)):
        centre = np.zeros(2)
        for i in run:
            near = coords[(np.abs(coords[:, 2] - levels[i]) < 1.2)]
            near = near[np.linalg.norm(near[:, :2] - centre, axis=1) < reach]
            if len(near) >= 4:
                lo, hi = near[:, :2].min(axis=0), near[:, :2].max(axis=0)
                centre = (lo + hi) / 2
                radii[i] = float(np.sqrt(np.prod(hi - lo))) / 2
            centres[i] = centre
    return levels, centres, radii


def slim(name, obj):
    reach, (low, high), fade = TOOLS[name]
    mesh = obj.data
    coords = np.empty(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get('co', coords)
    coords = coords.reshape(-1, 3)
    levels, centres, radii = centre_line(coords, reach, low - fade, high + fade)
    at_grip = radii[np.abs(levels) <= 4]
    radius = float(np.nanmedian(at_grip))
    z = coords[:, 2]
    centre = np.column_stack([np.interp(z, levels, centres[:, i]) for i in (0, 1)])
    offset = coords[:, :2] - centre
    weight = smoothstep((z - (low - fade)) / fade) * smoothstep(((high + fade) - z) / fade)
    weight *= 1 - smoothstep((np.linalg.norm(offset, axis=1) - reach) / 1.5)
    coords[:, :2] = centre + offset * (1 + (RADIUS / radius - 1) * weight)[:, None]
    mesh.vertices.foreach_set('co', coords.ravel().astype(np.float32))
    mesh.update()
    after = centre_line(coords, reach, low - fade, high + fade)
    print(f'GRIPTOOL {name}: radius at the grip {radius:.2f} -> {np.nanmedian(after[2][np.abs(after[0]) <= 4]):.2f}, '
          f'along the run {np.nanmin(after[2]):.2f}..{np.nanmax(after[2]):.2f}')


def narrow_bowl(obj):
    mesh = obj.data
    coords = np.empty(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get('co', coords)
    coords = coords.reshape(-1, 3)
    # The mesh's y is up, with the grip at 0.
    keep = smoothstep((coords[:, 1] - BOWL_FROM) / (BOWL_TO - BOWL_FROM))
    coords[:, [0, 2]] *= (BOWL_WIDTH + (1 - BOWL_WIDTH) * keep)[:, None]
    mesh.vertices.foreach_set('co', coords.ravel().astype(np.float32))
    mesh.update()
    print(f'GRIPTOOL bowl: width {np.ptp(coords[:, 0]):.1f} x {np.ptp(coords[:, 2]):.1f} cm')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=Path('W:/Dev/Hunyuan3D-2/outputs/tripo/grip_tools'))
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    args.out.mkdir(parents=True, exist_ok=True)
    for name in TOOLS:
        bpy.ops.wm.open_mainfile(filepath=str(SOURCE / f'SM_{name}.blend'))
        obj = bpy.data.objects[f'SM_{name}']
        slim(name, obj)
        if name == 'HarvestBasket':
            narrow_bowl(obj)
        bpy.context.preferences.filepaths.save_version = 0
        bpy.ops.wm.save_as_mainfile(filepath=str(args.out / f'SM_{name}.blend'), copy=True)
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(
            filepath=str(args.out / f'SM_{name}.fbx'), use_selection=True, object_types={'MESH'},
            apply_scale_options='FBX_SCALE_NONE', global_scale=1, axis_forward='-Z', axis_up='Y',
            mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='COPY', embed_textures=True)
    print(f'DONE {args.out}')


main()
