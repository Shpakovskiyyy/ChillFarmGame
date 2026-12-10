import bpy, json, os, math, sys
from mathutils import Vector

SOURCE = 'W:/Dev/Hunyuan3D-2/outputs/ue'
NAMES = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer')
OUT = os.path.abspath(sys.argv[sys.argv.index('--') + 1])
BACK_CLEARANCE = {
    'YoungFarmer': (0, 12, -4),
    'GirlFarmer': (0, 20, -2),
    'BeardedFarmer': (0, 12, -6),
}

def socket(name, bone, location, x_axis, z_axis):
    z = z_axis.normalized()
    x = (x_axis - z * x_axis.dot(z)).normalized()
    y = z.cross(x)
    return {'name': name, 'bone': bone, 'location': [round(c, 3) for c in location],
            'axes': {k: [round(c, 4) for c in a] for k, a in (('x', x), ('y', y), ('z', z))}}

def surface_hit(obj, start, direction):
    to_local = obj.matrix_world.inverted()
    hit, point, _, _ = obj.ray_cast(to_local @ start, to_local.to_3x3() @ direction)
    return obj.matrix_world @ point if hit else None


def hip_location(parts, original, sign):
    _, y, z = original
    direction = Vector((-sign, 0, 0))
    legs, torso = parts
    # The torso also contains the hands. Search the legs at nearby depths
    # first, and limit torso fallback rays to the pelvis width.
    hip_limit = max(abs((legs.matrix_world @ Vector(v)).x) for v in legs.bound_box) + 3
    for part, distance in ((legs, 100), (torso, hip_limit)):
        for dz in (0, -2, 2, -4, 4):
            for dy in (0, -2, 2, -4, 4, -6, 6):
                start = Vector((sign * distance, y + dy, z + dz))
                point = surface_hit(part, start, direction)
                if point is not None and sign * point.x > 0:
                    return point - direction * 2.5
    raise ValueError(f'No hip surface on side {sign:+d} near {original}')


def sockets(arm, parts, original, farmer):
    result = []
    for old in original:
        name = old['name']
        if name == 'head_hat':
            result.append(old)
            continue
        location = Vector(old['location'])
        z = Vector(old['axes']['z'])
        if name.startswith('hand_'):
            bone = arm.data.bones[old['bone']]
            fingers = (bone.tail_local - bone.head_local).normalized()
            # -Y points along the fingers; X = Y cross Z.
            y = -fingers
            x = y.cross(z)
        elif name.startswith('hip_'):
            z = Vector((0, 0, 1))
            x = Vector((1, 0, 0))
            sign = -1 if name == 'hip_r_tool' else 1
            location = hip_location(parts, location, sign)
        else:
            z = Vector((-math.sin(math.radians(30)), 0, math.cos(math.radians(30))))
            # -Y points right and down in the back plane.
            y = Vector((math.cos(math.radians(30)), 0, math.sin(math.radians(30))))
            x = y.cross(z)
            # Measured against all four back carries on the source farmer meshes.
            location += Vector(BACK_CLEARANCE[farmer])
        point = socket(name, old['bone'], location, x, z)
        point['bone_head'] = old['bone_head']
        result.append(point)
    return result

for name in NAMES:
    source = os.path.join(SOURCE, name)
    with open(os.path.join(source, 'sockets.json'), encoding='utf-8') as f:
        data = json.load(f)
    bpy.ops.wm.open_mainfile(filepath=os.path.join(source, name + '.blend'))
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE' and 'hand_r' in o.data.bones)
    parts = [next(o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name.endswith(suffix))
             for suffix in ('_Legs', '_Torso')]
    data['sockets'] = sockets(arm, parts, data['sockets'], name)
    dest = os.path.join(OUT, 'sockets', name)
    os.makedirs(dest, exist_ok=True)
    with open(os.path.join(dest, 'sockets.json'), 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=2)
    print('Wrote', name)
