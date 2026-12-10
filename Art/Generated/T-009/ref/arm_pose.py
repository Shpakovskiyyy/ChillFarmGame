"""Torso close-ups with the left arm swung forward, back and out, textured."""
import bpy, sys, math
from mathutils import Vector, Matrix

blend, out = sys.argv[sys.argv.index('--') + 1:]
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
head = next(o for o in sc.objects if o.name.endswith('_Head'))
for o in sc.objects:
    if o.name.startswith('SM_'):
        o.hide_render = True
tall = max(v.co.z for v in head.data.vertices)
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = 'ORTHO'; cam.data.clip_end = 100000; cam.data.ortho_scale = tall * 0.62
sc.render.engine = 'BLENDER_WORKBENCH'; sc.view_settings.view_transform = 'Standard'
sc.render.resolution_x, sc.render.resolution_y = 500, 560
sh = sc.display.shading; sh.light = 'FLAT'; sh.color_type = 'TEXTURE'

def turn(bone, axis, deg):
    pb = arm.pose.bones[bone]; bpy.context.view_layer.update()
    h = pb.matrix.translation.copy()
    pb.matrix = Matrix.Translation(h) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-h) @ pb.matrix

poses = {'rest': (), 'forward': (('upperarm_l', 'X', -55),), 'back': (('upperarm_l', 'X', 45),),
         'out': (('upperarm_l', 'Y', -55),)}
for name, moves in poses.items():
    for pb in arm.pose.bones:
        pb.matrix_basis.identity()
    for move in moves:
        turn(*move)
    bpy.context.view_layer.update()
    for view, az in (('side', 90), ('quarter', 40), ('back', 145), ('front', 0)):
        a = math.radians(az); d = Vector((math.sin(a), -math.cos(a), 0.08)).normalized()
        target = Vector((10, 0, tall * 0.43))
        cam.location = target + d * 800; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = f'{out}/{name}_{view}.png'; bpy.ops.render.render(write_still=True)
