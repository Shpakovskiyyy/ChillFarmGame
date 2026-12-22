"""Counts how much of a split tree's inner caps shows through the closed crown.

  blender -b -P tools/blender_check_tree_caps.py -- <props_pads folder> [Name ...]

Renders each tree of blender_tree_pads.py with and without its caps from 16 directions, flat coloured with the caps
in magenta. Only solid patches of at least 3 x 3 pixels count: the cut between two pads is a hairline that takes the
cap's leaf colour and does not show. Up to 0.02% of the tree's pixels in one picture passes.
"""
import math, os, sys, tempfile
import bpy
import numpy as np
from mathutils import Vector

root, *names = sys.argv[sys.argv.index('--') + 1:]
shot = os.path.join(tempfile.mkdtemp(), 'shot.png')
bad = 0
for name in names:
    bpy.ops.wm.open_mainfile(filepath=os.path.join(root, 'Trees', f'SM_{name}.blend'))
    scene, obj = bpy.context.scene, bpy.data.objects[f'SM_{name}']
    bpy.data.objects[f'UCX_SM_{name}_00'].hide_render = True
    cap = np.zeros(len(obj.data.polygons), bool)
    obj.data.attributes['cap'].data.foreach_get('value', cap)
    colours = np.where(np.repeat(cap, 3)[:, None], (1, 0, 1, 1), (0, 1, 0, 1)).astype(np.float32)
    layer = obj.data.color_attributes.new('Caps', 'FLOAT_COLOR', 'CORNER')
    layer.data.foreach_set('color', colours.ravel())
    obj.data.color_attributes.active_color = layer
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light, shading.color_type, shading.show_backface_culling = 'FLAT', 'VERTEX', True
    scene.view_settings.view_transform = 'Standard'
    scene.render.resolution_x = scene.render.resolution_y = 700
    camera = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    size = max(obj.dimensions)
    # A near plane at the default 0.1 cm leaves about 1 cm of depth precision here, and hidden caps flicker through.
    camera.data.clip_start, camera.data.clip_end = size * 0.5, size * 4
    target = Vector((0, 0, obj.dimensions.z * 0.5))
    shares = []
    for i in range(16):
        turn, tilt = i * math.tau / 8 + (i // 8) * 0.39, (0.9, 0.25)[i // 8]
        view = Vector((math.cos(turn) * math.cos(tilt), math.sin(turn) * math.cos(tilt), math.sin(tilt)))
        camera.location = target + view * size * 2.0
        camera.rotation_euler = (-view).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = shot
        bpy.ops.render.render(write_still=True)
        image = bpy.data.images.load(shot, check_existing=False)
        px = np.empty(700 * 700 * 4, np.float32)
        image.pixels.foreach_get(px)
        bpy.data.images.remove(image)
        px = px.reshape(-1, 4)
        caps = (px[:, 0] > 0.4) & (px[:, 2] > 0.4)
        leaves = (px[:, 1] > 0.4) & ~caps
        total = max(1, caps.sum() + leaves.sum())
        grid = caps.reshape(700, 700)
        core = np.ones((698, 698), bool)
        for y in range(3):
            for x in range(3):
                core &= grid[y:y + 698, x:x + 698]
        shares.append(core.sum() / total)
    ok = max(shares) <= 0.0002
    bad += not ok
    print('[caps]', 'ok ' if ok else 'BAD', f'{name}: notches on {np.mean(shares):.3%} of the tree, at worst {max(shares):.3%}', flush=True)
print(f'[caps] {len(names) - bad} of {len(names)} trees pass')
