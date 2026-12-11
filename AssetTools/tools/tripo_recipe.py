"""Shared farmer recipe, extracted from the Hunyuan modular builder.

Character measurements, fit conventions, stock hats, sockets and FBX settings are reused here.
"""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector

import farmer_parts
import make_straw_hat


def lum(rgb):
    return 0.3 * rgb[0] + 0.6 * rgb[1] + 0.1 * rgb[2]


def is_light(rgb, y=0):
    """Skin, shirt and rope against the browns of hair, vest, trousers and shoes."""
    return lum(rgb) > 135


def is_hair(rgb):
    """Dark warm brown, as opposed to olive cloth, cream cloth or skin."""
    return lum(rgb) < 122 and rgb[0] > 1.25 * rgb[1]


def is_skin(rgb, y=0):
    return lum(rgb) > 135 and rgb[0] - rgb[2] > 75


CHARACTERS = {
    'YoungFarmer': dict(
        height=140.0,
        spine={'pelvis': (0, -0.22, 0.04), 'spine_01': (0, -0.10, 0.05), 'spine_02': (0, 0.03, 0.06),
               'spine_03': (0, 0.16, 0.05), 'neck_01': (0, 0.31, 0.03), 'head': (0, 0.40, 0.04),
               'head_end': (0, 0.95, 0.04)},
        side={'clavicle': (0.05, 0.27, 0.03), 'upperarm': (0.20, 0.24, 0.03), 'lowerarm': (0.34, 0.07, 0.03),
              'hand': (0.43, -0.14, 0.04), 'hand_end': (0.51, -0.38, 0.06), 'thigh': (0.12, -0.28, 0.04),
              'calf': (0.14, -0.58, 0.04), 'foot': (0.145, -0.87, 0.02), 'ball': (0.145, -0.96, 0.17),
              'ball_end': (0.145, -0.97, 0.28)},
        arm=((0.10, 0.255), (-0.02, 0.265), (-0.20, 0.345)),
        neck=(0.30, 0.378, 0.16, is_light), waist=-0.150, waist_cut=False,
        tassel=(-1, 0.10, -0.46, is_light), bun=None, shoe_cut=-0.800,
        eyes=((-0.094, 0.576), (0.086, 0.576)), eye_half=(0.031, 0.046),
        hat=('straw', 0.47, 0.795, 12.0), hip_back={'r': 6.0, 'l': 0.0}, back_carry=(0.5, 18.0, -9.0, 46.0)),
    'GirlFarmer': dict(
        height=142.0,
        spine={'pelvis': (0, -0.22, 0.05), 'spine_01': (0, -0.10, 0.06), 'spine_02': (0, 0.03, 0.06),
               'spine_03': (0, 0.15, 0.05), 'neck_01': (0, 0.30, 0.04), 'head': (0, 0.39, 0.05),
               'head_end': (0, 0.95, 0.05)},
        side={'clavicle': (0.05, 0.26, 0.04), 'upperarm': (0.19, 0.22, 0.04), 'lowerarm': (0.31, 0.05, 0.04),
              'hand': (0.40, -0.12, 0.06), 'hand_end': (0.50, -0.35, 0.08), 'thigh': (0.12, -0.28, 0.04),
              'calf': (0.14, -0.55, 0.04), 'foot': (0.15, -0.87, 0.04), 'ball': (0.15, -0.96, 0.19),
              'ball_end': (0.15, -0.97, 0.30)},
        arm=((0.10, 0.232), (-0.02, 0.242), (-0.10, 0.272), (-0.20, 0.305)),
        neck=(0.29, 0.372, 0.15, is_skin), waist=-0.100, waist_cut=True,
        tassel=None, bun=(0.115, 0.40, 0.095, 0.19), shoe_cut=-0.745,     # bun: low y, high y, behind, |x|
        eyes=((-0.101, 0.574), (0.092, 0.574)), eye_half=(0.031, 0.046),
        hat=('felt', 0.50, 0.800, 14.0), hip_back={'r': 0.0, 'l': 0.0}, back_carry=(1.0, 17.0, -3.0, 75.0)),
    'BeardedFarmer': dict(
        height=172.0,
        spine={'pelvis': (0, -0.23, 0.04), 'spine_01': (0, -0.10, 0.05), 'spine_02': (0, 0.03, 0.05),
               'spine_03': (0, 0.16, 0.04), 'neck_01': (0, 0.31, 0.03), 'head': (0, 0.41, 0.04),
               'head_end': (0, 0.95, 0.04)},
        side={'clavicle': (0.06, 0.27, 0.03), 'upperarm': (0.22, 0.23, 0.03), 'lowerarm': (0.36, 0.06, 0.03),
              'hand': (0.43, -0.12, 0.05), 'hand_end': (0.52, -0.34, 0.07), 'thigh': (0.13, -0.30, 0.03),
              'calf': (0.15, -0.57, 0.03), 'foot': (0.155, -0.87, 0.02), 'ball': (0.155, -0.96, 0.17),
              'ball_end': (0.155, -0.97, 0.27)},
        arm=((0.10, 0.270), (-0.02, 0.285), (-0.10, 0.300), (-0.20, 0.340)),
        neck=(0.265, 0.400, 0.24, lambda rgb, y: is_hair(rgb) or (y > 0.345 and is_skin(rgb))),
        waist=-0.190, waist_cut=False,
        tassel=(1, 0.07, -0.54, lambda rgb, y=0: rgb[0] - rgb[1] > 30 and lum(rgb) < 125,
                -0.095), bun=None, shoe_cut=-0.800,
        eyes=((-0.097, 0.570), (0.087, 0.570)), eye_half=(0.029, 0.040),
        hat=('straw', 0.48, 0.800, 12.0), hip_back={'r': 0.0, 'l': 7.0}, back_carry=(2.75, 17.0, -10.0, 20.0)),
}

CHARACTERS.update(farmer_parts.CHARACTERS)


def configure(source, name):
    global SRC, PREFIX, C, HEIGHT, JOINTS, TAILS, ARM_TOP, NECK_HIGH, EYES, HAT_STYLE, HAT_RADIUS, HAT_SEAT, HAT_PITCH
    SRC, PREFIX = str(source), name
    C = dict(CHARACTERS[name])
    HEIGHT = C['height']
    JOINTS = dict(C['spine'])
    TAILS = {'pelvis': 'spine_01', 'spine_01': 'spine_02', 'spine_02': 'spine_03', 'spine_03': 'neck_01',
             'neck_01': 'head', 'head': 'head_end'}
    for side, sign in (('l', 1), ('r', -1)):
        JOINTS.update({f'{n}_{side}': (x * sign, y, z) for n, (x, y, z) in C['side'].items()})
        for bone, tail in (('clavicle', 'upperarm'), ('upperarm', 'lowerarm'), ('lowerarm', 'hand'),
                           ('hand', 'hand_end'), ('thigh', 'calf'), ('calf', 'foot'), ('foot', 'ball'),
                           ('ball', 'ball_end')):
            TAILS[f'{bone}_{side}'] = f'{tail}_{side}'
    ARM_TOP = C['arm'][0][0]
    NECK_HIGH = C['neck'][1]
    EYES = C['eyes']
    HAT_STYLE, HAT_RADIUS, HAT_SEAT, HAT_PITCH = C['hat']


ARM_BONES = ('clavicle', 'upperarm', 'lowerarm', 'hand')


def reference_bones(path):
    """name -> (parent, 3x3 rest rotation) from the existing farmer's armature, in hierarchy order."""
    bpy.ops.wm.open_mainfile(filepath=path)
    arm = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE')
    return [(b.name, b.parent.name if b.parent else None, b.matrix_local.to_3x3().copy()) for b in arm.data.bones]


def load_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)          # before the unit change: the importer rescales to it
    bpy.context.scene.unit_settings.scale_length = 0.01
    bpy.context.scene.unit_settings.length_unit = 'CENTIMETERS'
    obj = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
    for other in [o for o in bpy.context.scene.objects if o is not obj]:
        matrix = obj.matrix_world.copy()
        if obj.parent is other:
            obj.parent = None
            obj.matrix_world = matrix
        bpy.data.objects.remove(other, do_unlink=True)
    activate(obj)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bm.to_mesh(obj.data)
    bm.free()
    return obj


def activate(obj, *also):
    bpy.ops.object.select_all(action='DESELECT')
    for o in (obj,) + also:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obj


class Space:
    """Raw glTF units <-> final Blender centimetres."""
    def __init__(self, mesh):
        zs = [v.co.z for v in mesh.vertices]
        self.low = min(zs)
        self.scale = HEIGHT / (max(zs) - self.low)
        self.offset = Vector((0.0, -0.04, self.low))

    def final(self, p):
        x, y, z = p
        return (Vector((x, -z, y)) - self.offset) * self.scale

    def raw_xy(self, co):
        """(raw x, raw y-up) of a final-space point."""
        return co.x / self.scale, co.z / self.scale + self.low

    def raw_back(self, co):
        """How far behind the raw origin a final-space point is, in raw units."""
        return co.y / self.scale + self.offset.y


def arm_edge(y):
    """|x| beyond which a point at height y (<= ARM_TOP) is forearm or hand, not shirt, sash or trousers."""
    points = C['arm']
    for (y0, x0), (y1, x1) in zip(points, points[1:]):
        if y >= y1:
            return x0 + (x1 - x0) * (y0 - y) / (y0 - y1)
    return points[-1][1]


def is_forearm(x, y):
    return -0.5 < y <= ARM_TOP and abs(x) > arm_edge(y)


def cut_level(obj, space, level, *, back_only=False, front_tilt=0.):
    """A clean edge loop all round the body at raw height level."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    if back_only:
        faces = [f for f in bm.faces if all(v.co.y > -3.2 and abs(v.co.x) < 27 for v in f.verts)]
        geom = list(set(faces) | {edge for f in faces for edge in f.edges}
                    | {v for f in faces for v in f.verts})
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=space.final((0, level, .06 if front_tilt else 0)), plane_no=(0, -front_tilt, 1))
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bm.to_mesh(obj.data)
    bm.free()


def build_armature(space, reference):
    data = bpy.data.armatures.new('Armature')
    arm = bpy.data.objects.new('Armature', data)             # UE's FBX import drops an object of this name
    bpy.context.collection.objects.link(arm)
    activate(arm)
    bpy.ops.object.mode_set(mode='EDIT')
    made = {}
    for name, parent, _ in reference:
        bone = data.edit_bones.new(name)
        if name == 'root':
            bone.head, bone.tail = (0, 0, 0), (0, -0.08 * HEIGHT, 0)
            bone.use_deform = False
        else:
            bone.head = space.final(JOINTS[name])
            bone.tail = space.final(JOINTS[TAILS[name]])
        bone.parent = made.get(parent)
        bone.use_connect = False
        made[name] = bone
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm


def segment_distance(p, bone):
    d = bone.tail_local - bone.head_local
    t = max(0.0, min(1.0, (p - bone.head_local).dot(d) / d.length_squared))
    return (bone.head_local + d * t - p).length


def skin(obj, arm, space, rigid):
    activate(obj, arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')
    deform = [b for b in arm.data.bones if b.use_deform]
    groups = {b.name: obj.vertex_groups.get(b.name) or obj.vertex_groups.new(name=b.name) for b in deform}
    names = {g.index: g.name for g in obj.vertex_groups}
    patched = 0
    for v in obj.data.vertices:
        x, y = space.raw_xy(v.co)
        weights = {names[g.group]: g.weight for g in v.groups if g.weight > 1e-4}

        def allowed(name):
            if name.endswith('_l') and x < -0.02 or name.endswith('_r') and x > 0.02:
                return False
            if is_forearm(x, y):                # forearms and hands take nothing from the body or legs
                return name.startswith(('upperarm', 'lowerarm', 'hand'))
            if y < -0.02:                       # below the belt: sash and trousers take nothing from the arms
                return not name.startswith(ARM_BONES)
            return not name.startswith(('thigh', 'calf', 'foot', 'ball'))

        kept = {n: w for n, w in weights.items() if allowed(n)}
        if v.index in rigid['pelvis']:
            kept = {'pelvis': 1.0}
        elif y > NECK_HIGH + 0.03 or v.index in rigid['head']:
            kept = {'head': 1.0}                # face and hair move as one piece
        elif sum(kept.values()) < 0.05:
            ranked = sorted((segment_distance(v.co, b), b.name) for b in deform if allowed(b.name))[:3]
            kept = {n: 1.0 / max(d, 0.1) ** 4 for d, n in ranked}
            patched += 1
        kept = dict(sorted(kept.items(), key=lambda kv: -kv[1])[:4])
        total = sum(kept.values())
        for name in weights:
            groups[name].remove([v.index])
        for name, w in kept.items():
            groups[name].add([v.index], w / total, 'REPLACE')
    print('SKIN patched %d of %d vertices' % (patched, len(obj.data.vertices)))


def match_reference_pose(objects, arm, reference):
    """Swing each bone onto the reference direction, bake mesh and armature there, then copy the rolls."""
    activate(arm)
    bpy.ops.object.mode_set(mode='POSE')
    for name, _, rotation in reference:                       # hierarchy order: parents first
        if name == 'root':
            continue
        bpy.context.view_layer.update()
        pose = arm.pose.bones[name]
        now = pose.matrix.to_3x3()
        swing = now.col[1].rotation_difference(rotation.col[1]).to_matrix()
        head = pose.matrix.translation.copy()
        pose.matrix = Matrix.Translation(head) @ (swing @ now).to_4x4()
    bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode='OBJECT')
    for obj in objects:
        activate(obj)
        bpy.ops.object.modifier_apply(modifier=next(m.name for m in obj.modifiers if m.type == 'ARMATURE'))
    activate(arm)
    bpy.ops.object.mode_set(mode='POSE')
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode='EDIT')
    for name, _, rotation in reference:
        arm.data.edit_bones[name].align_roll(rotation.col[2])
    # Re-seat on the ground: straightening the legs onto the reference can move the soles.
    drop = min(v.co.z for o in objects for v in o.data.vertices)
    for bone in arm.data.edit_bones:
        if bone.name != 'root':
            bone.head.z -= drop
            bone.tail.z -= drop
    bpy.ops.object.mode_set(mode='OBJECT')
    for obj in objects:
        obj.data.transform(Matrix.Translation((0, 0, -drop)))
        modifier = obj.modifiers.new('Armature', 'ARMATURE')
        modifier.object = arm
    worst = max((arm.data.bones[n].matrix_local.to_3x3().col[i] - r.col[i]).length
                for n, _, r in reference for i in range(3))
    print('REST drop=%.2f cm, worst rest-axis error against the reference=%.5f' % (drop, worst))
    assert worst < 0.01, 'rest rotations do not match the reference skeleton'
    return drop


def split(body, slots):
    mesh = body.data
    normals = [Vector(n.vector) for n in mesh.vertex_normals]
    mesh.normals_split_custom_set_from_vertices(normals)
    parts = {}
    for slot in ('Head', 'Torso', 'Legs', 'Feet'):
        part = body.copy()
        part.data = mesh.copy()
        part.name = part.data.name = 'SK_%s_%s' % (PREFIX, slot)
        bpy.context.collection.objects.link(part)
        keep_normals = [Vector(c.vector) for c in part.data.corner_normals]
        loops = [i for p in part.data.polygons if slots[p.index] == slot for i in p.loop_indices]
        bm = bmesh.new()
        bm.from_mesh(part.data)
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if slots[f.index] != slot], context='FACES')
        bm.to_mesh(part.data)
        bm.free()
        part.data.normals_split_custom_set([keep_normals[i] for i in loops])
        parts[slot] = part
        print('PART %-5s triangles=%d' % (slot, sum(len(p.vertices) - 2 for p in part.data.polygons)))
    bpy.data.objects.remove(body, do_unlink=True)
    return parts


def fit_hat(head, space, drop):
    radius = HAT_RADIUS * space.scale
    hat = make_straw_hat.build(radius) if HAT_STYLE == 'straw' else make_straw_hat.build_felt(radius)
    hat.name = hat.data.name = 'SM_%s_Hat' % PREFIX if PREFIX != 'YoungFarmer' else 'SM_YoungFarmer_StrawHat'
    hair = [v.co for v in head.data.vertices if v.co.z > space.final((0, HAT_SEAT, 0)).z - drop]
    centre = Vector(((min(p.x for p in hair) + max(p.x for p in hair)) / 2,
                     (min(p.y for p in hair) + max(p.y for p in hair)) / 2,
                     space.final((0, HAT_SEAT, 0)).z - drop))
    frame = Matrix.Translation(centre) @ Matrix.Rotation(math.radians(-HAT_PITCH), 4, 'X')
    # UnderHat: pull any hair that would poke through the crown back inside its lining.
    inner = (make_straw_hat.CROWN_R - make_straw_hat.THICK - 0.012) * radius
    tall = (make_straw_hat.CROWN_H - make_straw_hat.THICK - 0.012) * radius
    head.shape_key_add(name='Basis', from_mix=False)
    key = head.shape_key_add(name='UnderHat', from_mix=False)
    inverse, pressed = frame.inverted(), 0
    for v in head.data.vertices:
        local = inverse @ v.co
        out = math.hypot(local.x, local.y)
        if inner < out < radius and -0.17 * radius < local.z <= -0.02 * radius:
            t = min(max((out / radius - make_straw_hat.CROWN_R) / (make_straw_hat.BRIM_R - make_straw_hat.CROWN_R), 0.0), 1.0)
            under = -(0.095 * t * t + 0.075) * radius
            if local.z > under:
                key.data[v.index].co = frame @ Vector((local.x, local.y, under))
                pressed += 1
            continue
        if local.z <= -0.02 * radius:
            continue
        # distance from the seat centre measured in units of the crown's superellipse
        r = math.hypot(local.x, local.y) / inner
        h = max(local.z, 0.0) / tall
        size = (r ** 2.35 + h ** 2.35) ** (1 / 2.35)
        if size > 1.0:
            key.data[v.index].co = frame @ Vector((local.x / size, local.y / size,
                                                    local.z / size if local.z > 0 else local.z))
            pressed += 1
    print('HAT radius=%.1f cm, %d hair vertices pressed under it' % (radius, pressed))
    hat.matrix_world = frame
    return hat, frame


def socket(name, bone, location, x_axis, z_axis):
    z = z_axis.normalized()
    x = (x_axis - z * x_axis.dot(z)).normalized()
    y = z.cross(x)
    return {'name': name, 'bone': bone, 'location': [round(c, 3) for c in location],
            'axes': {k: [round(c, 4) for c in a] for k, a in (('x', x), ('y', y), ('z', z))}}


def hip_surface(parts, side, y, z):
    """Outermost point of one hip near the height and depth asked for. The legs come first: the torso part also
    holds the hands, so a ray on it starts just outside the pelvis. A hit across the midline is the other leg."""
    legs = parts['Legs']
    outside = max(abs(corner[0]) for corner in legs.bound_box) + 3.0
    for part, start in ((legs, 100.0), (parts['Torso'], outside)):
        for dz in (0, -2, 2, -4, 4):
            for dy in (0, -2, 2, -4, 4, -6, 6):
                ok, point, _, _ = part.ray_cast(Vector((side * start, y + dy, z + dz)), Vector((-side, 0, 0)))
                if ok and side * point.x > 0:
                    return point
    raise RuntimeError('no hip surface on side %+d' % side)


def sockets(arm, parts, hat_frame):
    """Every tool socket reads the same way: +Z up the tool (thumb side in a hand), -Y where its blade points."""
    out = []
    bones = arm.data.bones
    for s, sign in (('r', -1), ('l', 1)):
        hand = bones['hand_' + s]
        fingers = (hand.tail_local - hand.head_local).normalized()
        palm = Vector((0, -1, 0))                                 # this mesh holds its palms forward
        thumb = fingers.cross(palm).normalized()
        if thumb.x * sign < 0:
            thumb.negate()
        grip = hand.head_local.lerp(hand.tail_local, 0.42) + palm * 2.2
        out.append(socket('hand_%s_tool' % s, 'hand_' + s, grip, (-fingers).cross(thumb), thumb))
    torso = parts['Torso']
    chest = bones['spine_03'].head_local
    ok, point, _, _ = torso.ray_cast(Vector((0, 100, chest.z)), Vector((0, -1, 0)))
    # Fitted per character against the carried tools: cm off the back, cm below the chest bone, sideways, and the
    # shaft's tilt towards the right shoulder.
    outward, down, side, tilt_degrees = C['back_carry']
    back = Vector((side, (point.y if ok else chest.y + 10) + 2.5 + outward, chest.z - down))
    tilt = math.radians(tilt_degrees)
    up = Vector((-math.sin(tilt), 0, math.cos(tilt)))
    lower_right = Vector((math.cos(tilt), 0, math.sin(tilt)))     # +Y, so blades point down and to the right
    out.append(socket('back_tool', 'spine_03', back, lower_right.cross(up), up))
    hips = bones['pelvis'].head_local
    for s, sign in (('r', -1), ('l', 1)):
        y = hips.y + C['hip_back'][s]                             # behind a sash knot or its hanging ends
        z = hips.z - 3.0
        edge = hip_surface(parts, sign, y, z)
        out.append(socket('hip_%s_tool' % s, 'pelvis', Vector((edge.x + sign * 2.5, edge.y, edge.z)),
                          Vector((1, 0, 0)), Vector((0, 0, 1))))
    out.append(socket('head_hat', 'head', hat_frame.translation, hat_frame.to_3x3() @ Vector((1, 0, 0)),
                      hat_frame.to_3x3() @ Vector((0, 0, 1))))
    for point in out:                                             # lets the importer check its axis conversion
        point['bone_head'] = [round(c, 3) for c in bones[point['bone']].head_local]
    return out


def export_fbx(path, objects, kinds):
    activate(*objects)
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types=kinds,
                             apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
                             mesh_smooth_type='FACE', add_leaf_bones=False, use_armature_deform_only=False,
                             bake_anim=False, path_mode='COPY', embed_textures=True)


def normalize_height(arm, parts, space, drop):
    vertices = (v.co.z for obj in parts.values() for v in obj.data.vertices)
    factor = HEIGHT / max(vertices)
    print(f'HEIGHT post-bake scale={factor:.6f}')
    if abs(1 - factor) < 1e-6:
        return drop
    activate(arm)
    bpy.ops.object.mode_set(mode='EDIT')
    for bone in arm.data.edit_bones:
        bone.head *= factor
        bone.tail *= factor
    bpy.ops.object.mode_set(mode='OBJECT')
    for obj in parts.values():
        obj.data.transform(Matrix.Scale(factor, 4))
    space.scale *= factor
    return drop * factor
