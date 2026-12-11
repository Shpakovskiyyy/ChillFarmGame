"""WorkBench turnarounds and orthographic diagnostic views in centimetres."""
import bmesh
import bpy
from mathutils import Vector


def setup():
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.render.image_settings.file_format = 'PNG'
    scene.render.resolution_percentage = 100
    scene.display.render_aa = '8'
    scene.view_settings.view_transform = 'Standard'
    shading = scene.display.shading
    shading.light = 'STUDIO'
    shading.studio_light = 'paint.sl'
    shading.color_type = 'TEXTURE'
    shading.background_type = 'WORLD'
    scene.world = scene.world or bpy.data.worlds.new('Preview Background')
    scene.world.color = (.055, .065, .080)
    shading.show_shadows = False
    shading.show_cavity = False
    shading.show_specular_highlight = False
    shading.show_xray = False
    camera = bpy.data.cameras.new('Preview Camera')
    camera.type = 'ORTHO'
    camera.clip_end = 2000
    eye = bpy.data.objects.new('Preview Camera', camera)
    scene.collection.objects.link(eye)
    scene.camera = eye
    return eye


def render(eye, path, center, direction, scale, size=(720, 800)):
    scene = bpy.context.scene
    offset = Vector(direction).normalized()
    eye.location = Vector(center) + offset * 450
    eye.rotation_euler = (-offset).to_track_quat('-Z', 'Y').to_euler()
    eye.data.ortho_scale = scale
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)


def joints(body, joints, folder, height):
    eye = setup()
    scene = bpy.context.scene
    shading = scene.display.shading
    shading.light, shading.color_type = 'FLAT', 'OBJECT'
    shading.show_xray, shading.xray_alpha = True, .28
    body.color = (.50, .58, .69, 1)
    dots = []
    for name, location in joints.items():
        if '_end' in name:
            continue
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=1.2, location=location)
        dot = bpy.context.object
        dot.color = (1, .19, .06, 1) if name.endswith('_l') else (.04, .8, 1, 1)
        dots.append(dot)
    for tag, direction in (('front', (0, -1, 0)), ('side', (1, 0, 0))):
        render(eye, folder / f'joints_{tag}.png', (0, 0, height / 2), direction, height * 1.10)
    for obj in dots + [eye]:
        bpy.data.objects.remove(obj, do_unlink=True)

def hand_frames(arm, torso):
    from farmer_palms import palm_direction
    from tripo_finger_rig import hand_region, welded_graph

    _, points, near = welded_graph(torso.data)
    frames = {}
    for side in 'lr':
        wrist = arm.data.bones[f'hand_{side}'].head_local
        elbow = arm.data.bones[f'lowerarm_{side}'].head_local
        along = (wrist - elbow).normalized()
        region = hand_region(points, near, wrist - along * 1.15, along)
        low = Vector(min(points[k][i] for k in region) for i in range(3))
        high = Vector(max(points[k][i] for k in region) for i in range(3))
        direction = -palm_direction(arm, side) + Vector((0, -.26, .07))
        frames[side] = ((low + high) / 2, direction, max((high - low).length * 1.18, 19.0), wrist, along)
    return frames


def hands(eye, folder, parts, frames, tag, views=None):
    torso = parts['Torso']
    depsgraph = bpy.context.evaluated_depsgraph_get()
    posed = bpy.data.meshes.new_from_object(torso.evaluated_get(depsgraph))
    rest = [v.co.copy() for v in torso.data.vertices]
    for part in parts.values():
        part.hide_render = True
    for side, (centre, direction, scale, wrist, along) in frames.items():
        mesh = posed.copy()
        copy = bpy.data.objects.new('Hand Preview', mesh)
        copy.matrix_world = torso.matrix_world
        bpy.context.scene.collection.objects.link(copy)
        bm = bmesh.new()
        bm.from_mesh(mesh)
        # Keep the connected skin shell containing this wrist. The spatial crop
        # alone can catch a piece of sash or apron next to the hand.
        seed = min(bm.verts, key=lambda v: (rest[v.index] - wrist).length_squared)
        kept, pending = {seed}, [seed]
        while pending:
            vertex = pending.pop()
            for edge in vertex.link_edges:
                other = edge.other_vert(vertex)
                offset = rest[other.index] - wrist
                if other not in kept and offset.dot(along) >= -7.5 and offset.length <= 27.:
                    kept.add(other)
                    pending.append(other)
        outside = [v for v in bm.verts if v not in kept]
        bmesh.ops.delete(bm, geom=outside, context='VERTS')
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        bpy.context.view_layer.update()
        if views is None:
            render(eye, folder / f'hands_{side}_{tag}.png', centre, direction, scale, (580, 580))
        else:
            for label, view in views[side].items():
                render(eye, folder / f'hand_{side}_{label}_{tag}.png', centre, view, scale, (580, 580))
        bpy.data.objects.remove(copy, do_unlink=True)
        bpy.data.meshes.remove(mesh)
    bpy.data.meshes.remove(posed)
    for part in parts.values():
        part.hide_render = False


def repair_views(eye, folder, arm, parts, name, tag, height):
    if name in ('YoungFarmer', 'Beekeeper'):
        from farmer_palms import palm_direction

        frames = hand_frames(arm, parts['Torso'])
        views = {side: {'front': (0, -1, 0), 'back': (0, 1, 0)} for side in 'lr'}
        for side in 'lr':
            palm = palm_direction(arm, side)
            views[side].update(palm=palm, dorsum=-palm)
        hands(eye, folder, parts, frames, f'repair_{tag}', views)
    render(eye, folder / f'skin_close_{tag}.png', (0, 0, height * .832),
           (.24, -1, .02), height * .41, (650, 575))
    if name == 'Fisher':
        for label, direction in (('front', (.17, -1, .02)), ('back', (.17, 1, .02))):
            render(eye, folder / f'ankles_{label}_{tag}.png', (0, 0, height * .108),
                   direction, height * .35, (650, 500))


def walk_pose(arm, enabled):
    from math import radians
    from mathutils import Euler, Quaternion

    angles = {'thigh_l': (-26, 0, 0), 'thigh_r': (18, 0, 0), 'calf_l': (11, 0, 0),
              'calf_r': (35, 0, 0), 'foot_l': (8, 0, 0), 'foot_r': (-37, 0, 0),
              'ball_r': (-14, 0, 0), 'upperarm_l': (22, 16, -3), 'upperarm_r': (-21, -16, 3),
              'lowerarm_l': (-12, 0, 0), 'lowerarm_r': (-18, 0, 0), 'spine_02': (-4, 0, 0), 'head': (3, 0, 0)}
    for name, rotation in angles.items():
        bone = arm.pose.bones[name]
        bone.rotation_mode = 'QUATERNION'
        basis = bone.bone.matrix_local.to_quaternion()
        bone.rotation_quaternion = basis.inverted() @ Euler(tuple(map(radians, rotation))).to_quaternion() @ basis if enabled else Quaternion()
    bpy.context.view_layer.update()


def character(eye, folder, arm, parts, accessories, node, base, debug, height):
    centre = (0, 0, height / 2)
    for name, direction in (('front', (0, -1, 0)), ('back', (0, 1, 0)), ('side', (1, 0, 0))):
        render(eye, folder / f'{name}.png', centre, direction, height * 1.10)
    node.image = debug
    for name, direction in (('front', (0, -1, 0)), ('back', (0, 1, 0))):
        render(eye, folder / f'skin_mask_{name}.png', centre, direction, height * 1.10, (600, 660))
    node.image = base
    walk_pose(arm, True)
    render(eye, folder / 'walk.png', centre, (.64, -1, .08), height * 1.15)
    render(eye, folder / 'walk_side.png', centre, (1, -.10, .05), height * 1.15)
    walk_pose(arm, False)
    key = parts['Head'].data.shape_keys.key_blocks['UnderHat']
    key.value = 1.
    for obj in accessories:
        obj.hide_render = False
    for name, direction in (('front', (0, -1, .06)), ('side', (1, -.28, .10)), ('back', (-.25, 1, .10))):
        render(eye, folder / f'hat_{name}.png', (0, 0, height * .895), direction, height * .56, (650, 575))
    key.value = 0.
    for obj in accessories:
        obj.hide_render = True
        obj.hide_set(True)
    bpy.data.images.remove(debug)
    eye.location = (0, -450, height / 2)
    eye.rotation_euler = (-Vector((0, -1, 0))).to_track_quat('-Z', 'Y').to_euler()
    eye.data.ortho_scale = height * 1.10
    scene = bpy.context.scene
    scene.render.resolution_x, scene.render.resolution_y = 720, 800
    scene.render.filepath = str(folder / 'front.png')

