"""The head part alone and the torso part alone, from both sides and behind."""
import bpy, sys, math
from mathutils import Vector

blend, out = sys.argv[sys.argv.index('--') + 1:]
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
head = next(o for o in sc.objects if o.name.endswith('_Head'))
torso = next(o for o in sc.objects if o.name.endswith('_Torso'))
tall = max(v.co.z for v in head.data.vertices)
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = 'ORTHO'; cam.data.clip_end = 100000; cam.data.ortho_scale = tall * 0.5
sc.render.engine = 'BLENDER_WORKBENCH'; sc.view_settings.view_transform = 'Standard'
sc.render.resolution_x = sc.render.resolution_y = 500
sh = sc.display.shading; sh.light = 'FLAT'; sh.color_type = 'TEXTURE'
for part, height in ((head, 0.72), (torso, 0.55)):
    for o in sc.objects:
        if o.type == 'MESH':
            o.hide_render = o is not part
    for view, az in (('left', 90), ('quarter', 135), ('back', 180), ('right', -90)):
        a = math.radians(az); d = Vector((math.sin(a), -math.cos(a), 0.0))
        target = Vector((0, 0, tall * height))
        cam.location = target + d * 800; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = f'{out}/{part.name.split("_")[-1]}_{view}.png'; bpy.ops.render.render(write_still=True)
