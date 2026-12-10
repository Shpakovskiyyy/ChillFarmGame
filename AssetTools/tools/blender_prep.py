"""Blender (5.x) batch prep of Hunyuan3D outputs for Unreal.

  blender -b -P tools/blender_prep.py -- farmer   <in.glb> <out_dir> [height_m]
  blender -b -P tools/blender_prep.py -- backpack <in.glb> <out_dir> [height_m]
  blender -b -P tools/blender_prep.py -- prop     <in.glb> <out_root> <Category> <Name> [options]  (blender_prep_prop.py)

farmer:   scale to height, origin at feet, front = -Y, export static FBX (for Mixamo/AccuRig or UE).
backpack: same, plus cut the flap free, recess the opening, solidify the flap, add Root/Flap bones and a
          'Backpack_Open' action (flap swings up 110 deg), export skeletal FBX with the animation.
Both save a .blend and Workbench preview renders next to the FBX.

Flap location numbers are in the raw Hunyuan mesh units (bag ~2 units tall, Blender Z = glTF Y,
front = -Y) and were measured from tools/front_probe.py images of backpack_textured.glb.
"""
import math, os, sys
import bpy, bmesh
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index('--') + 1:]
if argv[0] == 'prop':
    # Static props (trees, rocks, bushes): their own module, see its docstring.
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import blender_prep_prop
    blender_prep_prop.run(argv[1:])
    sys.exit(0)
kind, src, out_dir = argv[0], os.path.abspath(argv[1]), os.path.abspath(argv[2])
height_m = float(argv[3]) if len(argv) > 3 else (1.8 if kind == 'farmer' else 0.55)
# Work in centimetres (scene unit scale 0.01): UE's importer ignores the FBX unit header and reads raw numbers
# as cm, so raw cm data + no export unit scaling = real size with every bone at scale 1.
height = height_m * 100.0
os.makedirs(out_dir, exist_ok=True)
name = {'farmer': 'Farmer', 'backpack': 'Backpack'}[kind]

# ---------------------------------------------------------------- scene + import
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)   # import first: the glTF importer rescales to the scene unit
bpy.context.scene.unit_settings.scale_length = 0.01
bpy.context.scene.unit_settings.length_unit = 'CENTIMETERS'
obj = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
for o in list(bpy.context.scene.objects):
    if o is not obj:
        bpy.data.objects.remove(o, do_unlink=True)
obj.parent = None
bpy.context.view_layer.objects.active = obj
obj.select_set(True)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
# glTF import splits vertices along UV seams; weld them (UVs live on face corners, so they survive)
_bm = bmesh.new(); _bm.from_mesh(obj.data)
_n = len(_bm.verts)
bmesh.ops.remove_doubles(_bm, verts=_bm.verts, dist=1e-6)
print(f'welded {_n - len(_bm.verts)} seam vertices')
_bm.to_mesh(obj.data); _bm.free()
mat_main = obj.data.materials[0]
mat_main.name = f'M_{name}'


def flap_edge_z(x):
    """Bottom edge of the flap (raw units): ~-0.08 at the centre, ~+0.05 at x = +-0.55; cut a bit below the lip."""
    return -0.095 + 0.4 * x * x


FLAP_TOP_Z = 0.43     # top of the bag body, just under the bedroll = hinge line
FLAP_HALF_W = 0.68


def cut_flap(mesh_obj):
    """Split the flap faces into their own object; returns (body, flap)."""
    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    bm.normal_update()  # from_mesh leaves face normals zeroed
    bm.faces.ensure_lookup_table()

    def front_faces(pred):
        return [f for f in bm.faces if f.calc_center_median().y < -0.05 and pred(f.calc_center_median())]

    # clean straight cuts: top line, then the bottom curve as short plane segments
    geom_faces = front_faces(lambda c: abs(c.z - FLAP_TOP_Z) < 0.12 and abs(c.x) < FLAP_HALF_W + 0.1)
    edges = list({e for f in geom_faces for e in f.edges})
    verts = list({v for f in geom_faces for v in f.verts})
    bmesh.ops.bisect_plane(bm, geom=geom_faces + edges + verts, dist=1e-5,
                           plane_co=(0, 0, FLAP_TOP_Z), plane_no=(0, 0, 1))
    xs = [i / 10 for i in range(-8, 9)]
    for x0, x1 in zip(xs[:-1], xs[1:]):
        z0, z1 = flap_edge_z(x0), flap_edge_z(x1)
        seg = front_faces(lambda c: x0 <= c.x < x1 and abs(c.z - flap_edge_z(c.x)) < 0.12)
        if not seg:
            continue
        no = Vector((-(z1 - z0), 0, x1 - x0)).normalized()
        edges = list({e for f in seg for e in f.edges})
        verts = list({v for f in seg for v in f.verts})
        bmesh.ops.bisect_plane(bm, geom=seg + edges + verts, dist=1e-5, plane_co=(x0, 0, z0), plane_no=no)

    bm.normal_update()
    bm.faces.ensure_lookup_table()
    cand = set()
    for f in bm.faces:
        c = f.calc_center_median()
        if (c.y < -0.12 and f.normal.y < -0.2 and abs(c.x) < FLAP_HALF_W
                and flap_edge_z(c.x) < c.z < FLAP_TOP_Z):
            cand.add(f)
    # keep the largest connected patch (drops stray specks)
    best, seen = set(), set()
    for f in cand:
        if f in seen:
            continue
        comp, stack = set(), [f]
        while stack:
            g = stack.pop()
            if g in seen:
                continue
            seen.add(g); comp.add(g)
            stack.extend(h for e in g.edges for h in e.link_faces if h in cand and h not in seen)
        if len(comp) > len(best):
            best = comp
    print(f'flap faces: {len(best)} of {len(bm.faces)}')

    # flap object = copy of those faces
    flap_bm = bm.copy()
    flap_bm.faces.ensure_lookup_table()
    keep = {f.index for f in best}
    bmesh.ops.delete(flap_bm, geom=[f for f in flap_bm.faces if f.index not in keep], context='FACES')
    flap_me = bpy.data.meshes.new(f'{name}_Flap')
    flap_bm.to_mesh(flap_me); flap_bm.free()
    flap = bpy.data.objects.new(f'{name}_Flap', flap_me)
    bpy.context.collection.objects.link(flap)
    flap_me.materials.append(mat_main)

    # body: delete flap faces, then recess the opening and cap it with a dark "inside" material
    bmesh.ops.delete(bm, geom=list(best), context='FACES')
    boundary = [e for e in bm.edges if e.is_boundary]
    ret = bmesh.ops.extrude_edge_only(bm, edges=boundary)
    new_verts = [v for v in ret['geom'] if isinstance(v, bmesh.types.BMVert)]
    centre = sum((v.co for v in new_verts), Vector()) / len(new_verts)
    for v in new_verts:  # shrink the rim a little and push it into the bag (+Y = backwards)
        d = v.co - centre
        v.co = Vector((centre.x + d.x * 0.94, v.co.y + 0.07, centre.z + d.z * 0.94))
    new_edges = [e for e in ret['geom'] if isinstance(e, bmesh.types.BMEdge) and e.is_boundary]
    wall_faces = [f for f in ret['geom'] if isinstance(f, bmesh.types.BMFace)]
    cap = bmesh.ops.holes_fill(bm, edges=new_edges, sides=0)['faces']
    cap = bmesh.ops.triangulate(bm, faces=cap, quad_method='BEAUTY', ngon_method='BEAUTY')['faces']
    inside_faces = set(wall_faces) | set(cap)
    mat_in = bpy.data.materials.new(f'M_{name}_Inside')
    mat_in.use_nodes = True
    mat_in.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.045, 0.028, 0.016, 1)
    mat_in.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = 0.9
    mat_in.diffuse_color = (0.045, 0.028, 0.016, 1)   # viewport / Workbench colour
    mesh_obj.data.materials.append(mat_in)
    for f in inside_faces:
        f.material_index = 1
    bm.normal_update()
    bm.to_mesh(mesh_obj.data); bm.free()

    # flap thickness; inner side + rim use the dark material
    flap.data.materials.append(mat_in)
    sol = flap.modifiers.new('Solidify', 'SOLIDIFY')
    sol.thickness = 0.025
    sol.offset = -1
    sol.use_rim = True
    sol.material_offset = 1
    sol.material_offset_rim = 1
    bpy.context.view_layer.objects.active = flap
    bpy.ops.object.modifier_apply(modifier='Solidify')
    return mesh_obj, flap


flap = None
if kind == 'backpack':
    obj, flap = cut_flap(obj)

# ---------------------------------------------------------------- scale + origin (feet / bottom centre at 0)
objs = [o for o in (obj, flap) if o]
pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
s = height / (hi.z - lo.z)
offset = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
for o in objs:
    o.data.transform(Matrix.Scale(s, 4) @ Matrix.Translation(-offset))
    o.data.update()
raw_to_final = lambda p: (Vector(p) - offset) * s

obj.name = obj.data.name = f'{"SK" if kind == "backpack" else "SM"}_{name}'

# ---------------------------------------------------------------- rig + animation (backpack)
arm = None
if kind == 'backpack':
    # hinge: top edge of the flap
    fv = [v.co for v in flap.data.vertices]
    top_z = max(v.z for v in fv)
    near_top = [v for v in fv if v.z > top_z - 0.01 * height]
    hinge = Vector((0, sum(v.y for v in near_top) / len(near_top), top_z))
    half_w = max(abs(v.x) for v in fv)

    # one mesh, two vertex groups
    bpy.ops.object.select_all(action='DESELECT')
    g_flap = flap.vertex_groups.new(name='Flap')
    g_flap.add(range(len(flap.data.vertices)), 1.0, 'REPLACE')
    g_root = obj.vertex_groups.new(name='Root')
    g_root.add(range(len(obj.data.vertices)), 1.0, 'REPLACE')
    obj.select_set(True); flap.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.join()

    arm_data = bpy.data.armatures.new('Armature')
    arm = bpy.data.objects.new('Armature', arm_data)   # 'Armature' is dropped by UE's FBX import
    bpy.context.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    root = arm_data.edit_bones.new('Root')
    root.head, root.tail = (0, 0, 0), (0, 0, 0.1 * height)
    fb = arm_data.edit_bones.new('Flap')
    fb.head = hinge
    fb.tail = hinge + Vector((half_w * 0.6, 0, 0))   # bone lies along the hinge axis
    fb.parent = root
    bpy.ops.object.mode_set(mode='OBJECT')

    obj.parent = arm
    mod = obj.modifiers.new('Armature', 'ARMATURE')
    mod.object = arm

    # Backpack_Open: frame 1 closed -> frame 12 open (0.5 s @ 24 fps)
    scn = bpy.context.scene
    scn.render.fps = 24
    scn.frame_start, scn.frame_end = 1, 12
    arm.animation_data_create()
    act = bpy.data.actions.new('Backpack_Open')
    arm.animation_data.action = act
    bpy.ops.object.mode_set(mode='POSE')
    pb = arm.pose.bones['Flap']
    pb.rotation_mode = 'QUATERNION'
    rest = pb.bone.matrix_local
    for frame, ang in ((1, 0.0), (12, -110.0)):
        rot = Matrix.Translation(hinge) @ Matrix.Rotation(math.radians(ang), 4, 'X') @ Matrix.Translation(-hinge)
        pb.matrix = rot @ rest
        bpy.context.view_layer.update()
        pb.keyframe_insert('rotation_quaternion', frame=frame)
        pb.keyframe_insert('location', frame=frame)
    bpy.ops.object.mode_set(mode='OBJECT')
    print(f'hinge at {tuple(round(c, 2) for c in hinge)} cm, flap half-width {half_w:.2f} cm')

# ---------------------------------------------------------------- humanoid rig (farmer)
# Joint positions in raw Hunyuan glTF units (x, y-up, z-front), measured from tools/front_probe.py images of
# farmer_tpose_textured.glb. Bone names follow the UE5 Mannequin so Manny animations retarget easily.
# Character's left (_l) is +X (he faces -Y in Blender / towards a front-view camera).
FARMER_JOINTS = {
    'pelvis': (0.02, -0.12, 0.02), 'spine_01': (0.02, 0.02, 0.02), 'spine_02': (0.02, 0.18, 0.02),
    'spine_03': (0.02, 0.33, 0.02), 'neck_01': (0.02, 0.53, 0.0), 'head': (0.02, 0.62, 0.02),
    'head_end': (0.02, 0.95, 0.02),
    'clavicle_l': (0.07, 0.47, 0.0), 'upperarm_l': (0.26, 0.42, 0.0), 'lowerarm_l': (0.42, 0.29, 0.0),
    'hand_l': (0.58, 0.14, 0.0), 'hand_end_l': (0.71, -0.02, 0.0),
    'clavicle_r': (-0.03, 0.47, 0.0), 'upperarm_r': (-0.23, 0.42, 0.0), 'lowerarm_r': (-0.40, 0.29, 0.0),
    'hand_r': (-0.56, 0.14, 0.0), 'hand_end_r': (-0.69, -0.02, 0.0),
    'thigh_l': (0.15, -0.15, 0.0), 'calf_l': (0.19, -0.56, 0.02), 'foot_l': (0.21, -0.86, -0.02),
    'ball_l': (0.21, -0.96, 0.13), 'ball_end_l': (0.21, -0.97, 0.23),
    'thigh_r': (-0.11, -0.15, 0.0), 'calf_r': (-0.16, -0.56, 0.02), 'foot_r': (-0.17, -0.86, -0.02),
    'ball_r': (-0.17, -0.96, 0.13), 'ball_end_r': (-0.17, -0.97, 0.23),
}
# bone: (parent, tail joint)
FARMER_BONES = {
    'pelvis': (None, 'spine_01'), 'spine_01': ('pelvis', 'spine_02'), 'spine_02': ('spine_01', 'spine_03'),
    'spine_03': ('spine_02', 'neck_01'), 'neck_01': ('spine_03', 'head'), 'head': ('neck_01', 'head_end'),
}
for sd in 'lr':
    FARMER_BONES.update({
        f'clavicle_{sd}': ('spine_03', f'upperarm_{sd}'), f'upperarm_{sd}': (f'clavicle_{sd}', f'lowerarm_{sd}'),
        f'lowerarm_{sd}': (f'upperarm_{sd}', f'hand_{sd}'), f'hand_{sd}': (f'lowerarm_{sd}', f'hand_end_{sd}'),
        f'thigh_{sd}': ('pelvis', f'calf_{sd}'), f'calf_{sd}': (f'thigh_{sd}', f'foot_{sd}'),
        f'foot_{sd}': (f'calf_{sd}', f'ball_{sd}'), f'ball_{sd}': (f'foot_{sd}', f'ball_end_{sd}'),
    })


def raw_joint(p):
    x, y, z = p
    return raw_to_final((x, -z, y))   # glTF -> Blender axes -> scaled/centred


def distance_weights(mesh_obj, arm_obj, verts=None):
    """Fallback skinning: inverse-distance to bone segments, limited to the 3 nearest bones.
    Arms/legs only take weights from bones on their own side of the body."""
    bones = [b for b in arm_obj.data.bones if b.use_deform]
    segs = [(b.name, b.head_local.copy(), b.tail_local.copy()) for b in bones]
    groups = {b.name: (mesh_obj.vertex_groups.get(b.name) or mesh_obj.vertex_groups.new(name=b.name)) for b in bones}
    vs = mesh_obj.data.vertices if verts is None else verts
    for v in vs:
        p = v.co
        ds = []
        for nm, h, t in segs:
            if nm.endswith('_l') and p.x < -0.02 or nm.endswith('_r') and p.x > 0.02:
                continue
            ht = t - h
            u = max(0.0, min(1.0, (p - h).dot(ht) / ht.length_squared))
            ds.append((max((h + ht * u - p).length, 1e-4), nm))
        ds.sort()
        ds = ds[:3]
        w = [1.0 / d ** 4 for d, _ in ds]
        tot = sum(w)
        for (d, nm), wi in zip(ds, w):
            groups[nm].add([v.index], wi / tot, 'REPLACE')


def rig_farmer(mesh_obj):
    arm_data = bpy.data.armatures.new('Armature')
    arm_obj = bpy.data.objects.new('Armature', arm_data)
    bpy.context.collection.objects.link(arm_obj)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode='EDIT')
    root = arm_data.edit_bones.new('root')
    root.head, root.tail = (0, 0, 0), (0, -0.08 * height, 0)   # UE-style root at the feet, pointing forward (-Y)
    root.use_deform = False
    eb = {}
    for nm, (par, tail) in FARMER_BONES.items():   # dict order = parents first
        b = arm_data.edit_bones.new(nm)
        b.head, b.tail = raw_joint(FARMER_JOINTS[nm]), raw_joint(FARMER_JOINTS[tail])
        b.parent = eb[par] if par else root
        b.use_connect = False
        eb[nm] = b
    bpy.ops.object.mode_set(mode='OBJECT')

    # try Blender's bone-heat weights first, then patch any vertex it left unweighted
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True); arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')
    unweighted = [v for v in mesh_obj.data.vertices if sum(g.weight for g in v.groups) < 1e-3]
    print(f'bone heat left {len(unweighted)} of {len(mesh_obj.data.vertices)} vertices unweighted')
    if len(unweighted) > 0.3 * len(mesh_obj.data.vertices):
        for g in list(mesh_obj.vertex_groups):
            mesh_obj.vertex_groups.remove(g)
        distance_weights(mesh_obj, arm_obj)
        print('used distance weights for the whole mesh')
    elif unweighted:
        distance_weights(mesh_obj, arm_obj, unweighted)
    return arm_obj


if kind == 'farmer':
    arm = rig_farmer(obj)
    obj.name = obj.data.name = 'SK_Farmer'

# ---------------------------------------------------------------- save, preview, export
blend_path = os.path.join(out_dir, f'{name}.blend')
fbx_path = os.path.join(out_dir, f'{"SK" if arm else "SM"}_{name}.fbx')
bpy.ops.file.pack_all()
bpy.context.preferences.filepaths.save_version = 0   # no .blend1 backups
bpy.ops.wm.save_as_mainfile(filepath=blend_path)

scn = bpy.context.scene
scn.render.engine = 'BLENDER_WORKBENCH'
scn.display.shading.light = 'STUDIO'
scn.display.shading.color_type = 'TEXTURE'
scn.display.shading.show_cavity = False
scn.render.resolution_x, scn.render.resolution_y = 640, 640
scn.render.film_transparent = False
world = bpy.data.worlds.new('W'); scn.world = world
cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
scn.collection.objects.link(cam); scn.camera = cam
target = bpy.data.objects.new('Target', None); scn.collection.objects.link(target)
target.location = (0, 0, height * 0.5)
tr = cam.constraints.new('TRACK_TO'); tr.target = target
cam.data.lens = 60
cam.data.clip_start, cam.data.clip_end = height * 0.01, height * 20


def shot(path, direction, frame=1):
    scn.frame_set(frame)
    cam.location = Vector(direction).normalized() * height * 3.2 + target.location
    scn.render.filepath = path
    bpy.ops.render.render(write_still=True)


views = [('front', (0, -1, 0.15)), ('front_right', (0.8, -1, 0.35)), ('back', (0, 1, 0.15)), ('right', (1, 0, 0.1))]
for vname, d in views:
    shot(os.path.join(out_dir, f'preview_{name}_{vname}.png'), d)
if kind == 'backpack':
    shot(os.path.join(out_dir, f'preview_{name}_open_front_right.png'), (0.8, -1, 0.35), frame=12)
    shot(os.path.join(out_dir, f'preview_{name}_open_right.png'), (1, 0, 0.1), frame=12)
    scn.frame_set(1)
if kind == 'farmer':
    # deformation test: arms raised/lowered, a stride, head turn (pose is cleared before export)
    def rot(bone, axis, deg):
        pb = arm.pose.bones[bone]
        pb.rotation_mode = 'XYZ'
        r = list(pb.rotation_euler); r['XYZ'.index(axis)] += math.radians(deg); pb.rotation_euler = r
    rot('upperarm_l', 'Z', -45); rot('upperarm_r', 'Z', 45)       # roll varies, so try both ways via renders
    rot('lowerarm_l', 'Z', -30); rot('lowerarm_r', 'Z', 30)
    rot('thigh_l', 'X', -35); rot('calf_l', 'X', 50); rot('thigh_r', 'X', 20)
    rot('head', 'Z', 30)
    bpy.context.view_layer.update()
    shot(os.path.join(out_dir, 'preview_Farmer_posed_front_right.png'), (0.8, -1, 0.35))
    shot(os.path.join(out_dir, 'preview_Farmer_posed_right.png'), (1, 0, 0.1))
    for pb in arm.pose.bones:
        pb.rotation_euler = (0, 0, 0); pb.rotation_quaternion = (1, 0, 0, 0); pb.location = (0, 0, 0)
    bpy.context.view_layer.update()

bpy.ops.object.select_all(action='DESELECT')
obj.select_set(True)
if arm:
    arm.select_set(True)
bpy.ops.export_scene.fbx(
    filepath=fbx_path, use_selection=True, object_types={'MESH', 'ARMATURE'},
    # Data is already in cm and the scene unit is 0.01, so no unit scaling happens anywhere (bones stay scale 1).
    apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
    mesh_smooth_type='FACE', add_leaf_bones=False, use_armature_deform_only=True,
    # use_all_actions names the take after the action ('Backpack_Open') instead of the scene
    bake_anim=kind == 'backpack', bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False,
    bake_anim_force_startend_keying=True, path_mode='COPY', embed_textures=True)
print('exported', fbx_path, 'and', blend_path)
