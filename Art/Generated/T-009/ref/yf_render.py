import bpy, sys, math
from mathutils import Vector, Matrix, Euler
blend, out = sys.argv[sys.argv.index('--') + 1:]
bpy.ops.wm.open_mainfile(filepath=blend)
sc = bpy.context.scene
for m in bpy.data.materials:
    nt = m.node_tree
    tex = next((n for n in nt.nodes if n.type == 'TEX_IMAGE'), None)
    em = nt.nodes.new('ShaderNodeEmission')
    if tex: nt.links.new(tex.outputs['Color'], em.inputs['Color'])
    else: em.inputs['Color'].default_value = m.diffuse_color
    nt.links.new(em.outputs[0], next(n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL').inputs['Surface'])
sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs[0].default_value = (0.25, 0.32, 0.4, 1)
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = 'ORTHO'; cam.data.clip_end = 100000
hat = next(o for o in sc.objects if o.name.startswith('SM_'))
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
head = next(o for o in sc.objects if o.name.endswith('_Head'))
key = head.data.shape_keys.key_blocks['UnderHat']
def shot(name, az, el=4, target=None, scale=None, w=500, h=800):
    tall = max(v.co.z for v in head.data.vertices)
    target = target or (0, 0, tall * 0.56); scale = scale or tall * 1.42
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))
    cam.location = Vector(target) + d * 800
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    cam.data.ortho_scale = scale; sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.filepath = f'{out}/{name}.png'; bpy.ops.render.render(write_still=True)
def hatted(on):
    hat.hide_render = not on; key.value = 1.0 if on else 0.0
hatted(False)
shot('bare_front', 0); hz = arm.data.bones['head'].head_local.z
shot('face', 0, 0, (0, 0, hz + 14), 62, 700, 600)
hatted(True)
shot('hat_front', 0); shot('hat_q', 40, 8); shot('hat_side', 90, 0); shot('hat_back', 180)
# deformation test: arms down, elbow bent, a stride, head turned
def turn(bone, axis, deg):
    pb = arm.pose.bones[bone]; bpy.context.view_layer.update()
    h = pb.matrix.translation.copy()
    pb.matrix = Matrix.Translation(h) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-h) @ pb.matrix
turn('upperarm_l', 'Y', 25); turn('upperarm_r', 'Y', -70); turn('lowerarm_r', 'X', -60)
turn('thigh_l', 'X', -40); turn('calf_l', 'X', 55); turn('thigh_r', 'X', 28); turn('head', 'Z', 28)
bpy.context.view_layer.update()
m = arm.pose.bones['head'].matrix @ arm.data.bones['head'].matrix_local.inverted()
hat.matrix_world = m @ hat.matrix_world
shot('pose_q', 35, 10); shot('pose_side', 90, 0)
hat.matrix_world = m.inverted() @ hat.matrix_world
for pb in arm.pose.bones: pb.matrix_basis.identity()
hatted(False)
# parts pulled apart
for o in sc.objects:
    for suffix, dz in (('_Head', 30), ('_Torso', 12), ('_Legs', -4), ('_Feet', -20)):
        if o.name.endswith(suffix):
            o.modifiers.clear(); o.parent = None; o.location.z = dz
hat.hide_render = False; hat.location.z += 68
shot('parts', 155, 8, None, max(v.co.z for v in head.data.vertices) * 1.85, 600, 900)
