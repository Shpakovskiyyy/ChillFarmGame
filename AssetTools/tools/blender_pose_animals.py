"""Shows the cut animals in the poses the game gives them, to find holes and bad joints before importing.

blender -b -P blender_pose_animals.py -- <parts_dir> <out_dir> [Name ...]
One row per animal: standing, head down, head up, two steps of the walk, wings up and down where it has them.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

FEED = {'Stag': 90, 'Doe': 90, 'Fawn': 90, 'Fox': 30, 'Rabbit': 30, 'Songbird': 42, 'DuckHen': 70, 'Drake': 70}
args = sys.argv[sys.argv.index('--') + 1:]
parts, out, names = os.path.abspath(args[0]), os.path.abspath(args[1]), args[2:]
os.makedirs(out, exist_ok=True)
override = {}
for item in list(names):
    if '=' in item:
        key, value = item.split('=')
        override[key] = float(value)
        names.remove(item)
        names.append(key)

for name in names or [f[:-12] for f in os.listdir(parts) if f.endswith('_parts.blend')]:
    bpy.ops.wm.open_mainfile(filepath=os.path.join(parts, f'{name}_parts.blend'))
    scene = bpy.context.scene
    source = {o.name.split('_')[-1].split('.')[0]: o for o in bpy.data.objects if o.type == 'MESH'}
    feed = override.get(name, FEED.get(name, 0))
    poses = [(0, 0, None), (feed, 0, None), (-6, 0, None), (0, 26, None), (0, -26, None)]
    if 'Wing0' in source:
        poses = [(0, 0, None), (feed, 0, None), (0, 0, 0), (0, 0, 45), (0, 0, -45)]
    size = max(max(o.dimensions) for o in source.values())
    height = max((o.matrix_world @ Vector(c)).z + o['joint'][2] for o in source.values() for c in o.bound_box)
    step = max(size, height) * 1.45
    for column, (neck, swing, wing) in enumerate(poses):
        for row, turn in enumerate((0, -math.radians(140))):
            place = Matrix.Translation((column * step, 0, -row * step * 1.05)) @ Matrix.Rotation(turn, 4, 'Z')
            for part, obj in source.items():
                if part.startswith('Wing') and wing is None:
                    continue
                joint = Matrix.Translation(Vector(obj['joint']))
                pose = Matrix()
                if part == 'Head':
                    pose = Matrix.Rotation(math.radians(neck), 4, 'Y')
                elif part.startswith('Leg'):
                    pose = Matrix.Rotation(math.radians(swing if part[-1] in '03' else -swing), 4, 'Y')
                elif part.startswith('Wing'):
                    pose = Matrix.Rotation(math.radians(wing if part[-1] == '0' else -wing), 4, 'X')
                copy = obj.copy()
                copy.matrix_world = place @ joint @ pose
                scene.collection.objects.link(copy)
    for obj in source.values():
        obj.hide_render = True
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light, shading.color_type, shading.show_cavity = 'STUDIO', 'TEXTURE', False
    shading.show_backface_culling = True
    scene.view_settings.view_transform = 'Standard'
    scene.world = scene.world or bpy.data.worlds.new('World')
    shading.background_type, shading.background_color = 'VIEWPORT', (.33, .47, .2)
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type, camera.data.clip_end = 'ORTHO', 100000
    camera.data.ortho_scale = step * len(poses)
    camera.rotation_euler = (math.radians(78), 0, 0)
    middle = Vector((step * (len(poses) - 1) / 2, 0, height / 2 - step * .52))
    camera.location = middle + Vector((0, -math.sin(math.radians(78)), math.cos(math.radians(78)))) * step * 10
    scene.render.resolution_x, scene.render.resolution_y = 1500, 620
    scene.render.film_transparent = False
    scene.render.filepath = os.path.join(out, f'pose_{name}.png')
    bpy.ops.render.render(write_still=True)
