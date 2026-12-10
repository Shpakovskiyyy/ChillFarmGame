"""TRIAL: cut the Tripo HD Carpenter into Head, Torso, Legs and Feet on the farmer skeleton.

blender.exe -b --factory-startup --python-exit-code 1 -P tripo_modular_trial.py

Runs the plain steps of blender_modular_farmer.py (loaded, not modified) under the name TripoCarpenter. The mesh
is moved into the Hunyuan Carpenter's raw units so its measurements apply. Then: skin recoloured, eye shines and the
Carpenter's headband added. Deliberately left out: the Hunyuan scan repairs, the master-hand pass (Tripo's hands are
the point; tripo_fingers.py rigs them instead) and dark eye meshes (Tripo painted its own). Writes only to
outputs/tripo/TripoCarpenter; nothing the game uses is touched.
"""
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = r'W:\Dev\Hunyuan3D-2'
TOOLS = ROOT + r'\tools'
SRC = ROOT + r'\outputs\tripo\Carpenter.glb'
RAW_HUNYUAN = ROOT + r'\outputs\char_carpenter_nohat_textured.glb'
OUT = ROOT + r'\outputs\tripo\TripoCarpenter'    # folder name = character name for the importer
NAME = 'TripoCarpenter'

sys.dont_write_bytecode = True
sys.path.insert(0, TOOLS)
import farmer_grip
import farmer_palms
import farmer_parts
import headwear
import tripo_fingers

farmer_parts.CHARACTERS[NAME] = dict(farmer_parts.CHARACTERS['Carpenter'])
sys.argv = ['blender', '--', SRC, ROOT + r'\outputs\ue\Farmer.blend', OUT, NAME]
source = open(TOOLS + r'\blender_modular_farmer.py', encoding='utf-8').read().rstrip()
assert source.endswith('\nmain()')
M = {'__file__': TOOLS + r'\blender_modular_farmer.py', '__name__': 'modular'}
exec(compile(source[:-len('main()')], M['__file__'], 'exec'), M)


def bounds(points):
    points = list(points)
    return (Vector(min(p[i] for p in points) for i in range(3)), Vector(max(p[i] for p in points) for i in range(3)))


def hunyuan_bounds():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=RAW_HUNYUAN)
    return bounds(o.matrix_world @ v.co for o in bpy.context.scene.objects if o.type == 'MESH' for v in o.data.vertices)


def load_aligned(target):
    """Tripo's model is 1 m tall: give it the Hunyuan scan's size and place, arms along X, facing -Y."""
    body = M['load_mesh']()
    low, high = bounds(v.co for v in body.data.vertices)
    if high.y - low.y > high.x - low.x:
        body.data.transform(Matrix.Rotation(-math.pi / 2, 4, 'Z'))
        low, high = bounds(v.co for v in body.data.vertices)
    scale = (target[1].z - target[0].z) / (high.z - low.z)
    centre, wanted = (low + high) / 2, (target[0] + target[1]) / 2
    body.data.transform(Matrix.Translation(wanted) @ Matrix.Scale(scale, 4) @ Matrix.Translation(-centre))
    body.data.update()
    low, high = bounds(v.co for v in body.data.vertices)
    print('ALIGN scale=%.4f bounds=%s %s hunyuan=%s %s' % (scale, tuple(low), tuple(high), *map(tuple, target)))
    return body


def show_joints(body, space):
    """X-ray views with the borrowed joints on them, to see whether the measurements land."""
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light, shading.color_type = 'FLAT', 'OBJECT'
    shading.show_xray, shading.xray_alpha = True, 0.35
    scene.view_settings.view_transform = 'Standard'
    body.color = (0.55, 0.55, 0.55, 1)
    made = []
    for name, at in M['JOINTS'].items():
        bpy.ops.mesh.primitive_uv_sphere_add(radius=1.4, location=space.final(at))
        dot = bpy.context.active_object
        dot.color = (1, 0.1, 0.05, 1)
        made.append(dot)
    camera = bpy.data.cameras.new('c')
    camera.type, camera.ortho_scale = 'ORTHO', M['HEIGHT'] * 1.08
    eye = bpy.data.objects.new('c', camera)
    scene.collection.objects.link(eye)
    scene.camera = eye
    scene.render.resolution_x, scene.render.resolution_y = 800, 1000
    middle = M['HEIGHT'] / 2
    for tag, location, rotation in (('front', (0, -500, middle), (math.pi / 2, 0, 0)),
                                    ('side', (500, 0, middle), (math.pi / 2, 0, math.pi / 2))):
        eye.location, eye.rotation_euler = location, rotation
        scene.render.filepath = os.path.join(OUT, 'joints_%s.png' % tag)
        bpy.ops.render.render(write_still=True)
    for dot in made + [eye]:
        bpy.data.objects.remove(dot, do_unlink=True)


def classify(body, space, colours):
    """Height and forearm decide, except between waist and apron hem, where apron-coloured faces stay with Torso."""
    config = M['C']
    neck, waist, shoe = config['neck'][0], config['waist'], config['shoe_cut']
    slots, loose, apron_zone = [], [], []
    for poly, (r, g, b) in zip(body.data.polygons, colours):
        x, y = space.raw_xy(poly.center)
        front = -space.raw_back(poly.center)
        free = False
        if y + config.get('neck_tilt', 0.) * (front - .06) >= neck:
            slot = 'Head'
        elif y >= waist or M['is_forearm'](x, y):
            slot = 'Torso'
        elif y < shoe:
            slot = 'Feet'
        elif y > APRON_HEM and abs(x) < .30:
            slot = 'Torso' if r > APRON_RED else 'Legs'
            free = True
            apron_zone.append((r, g, b))
        else:
            slot = 'Legs'
        slots.append(slot)
        loose.append(free)
    reds = sorted(c[0] for c in apron_zone)
    print('APRON zone %d faces, red deciles %s' % (len(reds), [round(reds[len(reds) * i // 10]) for i in range(10)]))
    edges = {}
    for poly in body.data.polygons:
        for key in poly.edge_keys:
            edges.setdefault(key, []).append(poly.index)
    near = [[] for _ in slots]
    for pair in edges.values():
        for a in pair:
            near[a].extend(b for b in pair if b != a)
    for _ in range(5):
        current = list(slots)
        for i, free in enumerate(loose):
            if free and near[i]:
                votes = [current[j] for j in near[i]]
                best = max(set(votes), key=votes.count)
                if votes.count(best) >= 2:
                    slots[i] = best
    # Specks of one label inside another would be exported as floating triangles.
    left = set(range(len(slots)))
    while left:
        start = left.pop()
        region, border = [start], {}
        for i in region:
            for j in near[i]:
                if slots[j] != slots[start]:
                    border[slots[j]] = border.get(slots[j], 0) + 1
                elif j in left:
                    left.remove(j)
                    region.append(j)
        if border and len(region) < 120:
            best = max(border, key=border.get)
            for i in region:
                slots[i] = best
    return slots


APRON_RED = 130
APRON_HEM = -.325  # raw height: below the apron, above the knee patches (same colour)


def main():
    os.makedirs(OUT, exist_ok=True)
    target = hunyuan_bounds()
    reference = M['reference_bones'](M['REFERENCE'])
    body = load_aligned(target)
    space = M['Space'](body.data)
    body.data.transform(Matrix.Scale(space.scale, 4) @ Matrix.Translation(-space.offset))
    body.data.update()
    show_joints(body, space)
    M['cut_level'](body, space, M['SHOE_CUT'])
    M['cut_level'](body, space, M['WAIST'])
    M['cut_level'](body, space, M['NECK_LOW'], front_tilt=M['C'].get('neck_tilt', 0.))
    body.data.update()
    slots = classify(body, space, M['face_colours'](body))
    body_material = body.data.materials[0]
    body_material.name = 'M_%s' % NAME

    arm = M['build_armature'](space, reference)
    M['skin'](body, arm, space, {'head': set(), 'pelvis': set()})
    # The Carpenter's weight field: pure geometry, and the proportions are the same concept's.
    farmer_parts.weights('Carpenter', body, space, slots, M['C'], M['arm_edge'])
    parts = M['split'](body, slots)
    farmer_parts.cap_parts(NAME, parts, space)
    face_outward(parts)
    paint_trouser_top(parts['Legs'])
    drop = M['match_reference_pose'](list(parts.values()), arm, reference)
    drop = M['normalize_height'](arm, parts, space, drop)
    farmer_parts.smooth_sections(parts)
    recolour_skin(body_material)
    add_eye_shines(parts['Head'], arm, space, drop)
    seat = space.final((0, M['HAT_SEAT'], 0)).z - drop + HAT_RAISE
    accessories, frame = headwear.build('Carpenter', parts['Head'], space.scale, seat, M['HAT_PITCH'],
                                        M['HAT_RADIUS'] * space.scale, arm)
    hat, = accessories
    hat.name = hat.data.name = 'SM_%s_Hat' % NAME
    points = M['sockets'](arm, parts, frame)
    manifest = {'space': 'Blender component space, cm, Z up, character faces -Y, _l is +X',
                'height_cm': M['HEIGHT'], 'sockets': points}
    # Same palms-to-body roll as the other farmers, or the walk clips turn Tripo's palms up.
    farmer_palms.RELAX_FROM[NAME] = farmer_palms.RELAX_FROM['Carpenter']
    farmer_palms.apply(arm, parts['Torso'], manifest, NAME)
    grips = tripo_fingers.apply(arm, parts['Torso'], manifest, ROOT + r'\outputs\ue\Carpenter\Carpenter.blend')
    # The blend keeps the grip rotations for inspection; the FBX is exported with the fingers at rest.
    arm['farmer_grip'] = json.dumps(grips)
    farmer_grip.apply_grip(arm, {side: {d: [(0, 0, 0)] * 3 for d in digits} for side, digits in grips.items()})
    with open(os.path.join(OUT, 'sockets.json'), 'w') as f:
        json.dump(manifest, f, indent=2)

    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, '%s.blend' % NAME))
    for part in parts.values():
        M['export_fbx'](os.path.join(OUT, part.name + '.fbx'), [part, arm], {'MESH', 'ARMATURE'})
    hat.parent = None
    hat.matrix_world = Matrix.Identity(4)                          # accessory files use head_hat socket space
    M['export_fbx'](os.path.join(OUT, hat.name + '.fbx'), [hat], {'MESH'})
    print('DONE', OUT)


def face_outward(parts):
    """cap_parts' normal recalculation can turn a whole shell inside out (the Tripo legs). Blender draws both
    sides, Unreal does not. Every closed island must enclose a positive volume."""
    for part in parts.values():
        bm = bmesh.new()
        bm.from_mesh(part.data)
        left = set(bm.faces)
        while left:
            region = [left.pop()]
            for face in region:
                for edge in face.edges:
                    for other in edge.link_faces:
                        if other in left:
                            left.remove(other)
                            region.append(other)
            volume = sum(a.co.dot(b.co.cross(c.co)) for a, b, c in
                         ((f.verts[0], f.verts[i], f.verts[i + 1]) for f in region for i in range(1, len(f.verts) - 1)))
            if volume < 0:
                bmesh.ops.reverse_faces(bm, faces=region)
                print('OUTWARD %s: flipped %d faces' % (part.name, len(region)))
        bm.to_mesh(part.data)
        bm.free()


def paint_trouser_top(legs):
    """The apron-coloured faces left with the torso, so the legs' top is a cap. Paint it trouser brown."""
    slot = len(legs.data.materials)
    legs.data.materials.append(headwear.paint('M_%s_Trousers' % NAME, TROUSER_RGB))
    closure = legs.data.attributes['ModuleClosure'].data
    top = [f for f in legs.data.polygons if closure[f.index].value and f.center.z > 45]
    for face in top:
        face.material_index = slot
    print('TROUSERS painted %d cap faces' % len(top))


def recolour_skin(material):
    """Tripo paints skin a saturated orange. Move those texels to the other farmers' skin, keeping their shading."""
    node = next(n for n in material.node_tree.nodes
                if n.type == 'TEX_IMAGE' and n.image.colorspace_settings.name == 'sRGB')
    width, height = node.image.size
    pixels = np.empty(width * height * 4, dtype=np.float32)
    node.image.pixels.foreach_get(pixels)
    rgb = pixels.reshape(height, width, 4)[..., :3] * 255
    weight = (np.clip((rgb[..., 0] - 182) / 36, 0, 1) * np.clip((rgb[..., 1] - 100) / 32, 0, 1))[..., None]
    skin = np.array(SKIN_RGB) + (rgb - np.array(TRIPO_SKIN_RGB)) * .8
    pixels.reshape(height, width, 4)[..., :3] = np.clip(rgb + (skin - rgb) * weight, 0, 255) / 255
    image = bpy.data.images.new('%s_BaseColor' % NAME, width, height, alpha=True)
    image.pixels.foreach_set(pixels)
    image.filepath_raw = os.path.join(OUT, '%s_BaseColor.png' % NAME)
    image.file_format = 'PNG'
    image.save()
    image.pack()
    node.image = image
    print('SKIN recoloured %d texels' % int((weight > .5).sum()))


def add_eye_shines(head, arm, space, drop):
    """One white glint on each painted eye, placed from the dark texels that are the eye."""
    colours = M['face_colours'](head)
    level = space.final((0, M['EYES'][0][1], 0)).z - drop
    shine = headwear.paint('M_%s_EyeShine' % NAME, (244, 244, 236))
    made = []
    for sign in (-1, 1):
        eye = [f for f, c in zip(head.data.polygons, colours)
               if M['lum'](c) < 40 and f.normal.y < -.5 and abs(f.center.z - level) < 8 and 1 < f.center.x * sign < 16]
        assert eye, 'no painted eye on side %+d' % sign
        low, high = bounds(f.center for f in eye)
        w, h = (high.x - low.x) / 2, (high.z - low.z) / 2
        x, z = (low.x + high.x) / 2 - .34 * w, (low.z + high.z) / 2 + .40 * h
        hit, point, normal, _ = head.ray_cast(Vector((x, -200, z)), Vector((0, 1, 0)))
        assert hit, 'eye shine ray missed'
        frame = normal.to_track_quat('Z', 'Y').to_matrix()
        made.append(M['ellipsoid']('Shine', point + normal * .1, frame, (w * .27, h * .20, .3), shine, space))
        print('EYE %+d centre x=%.2f z=%.2f half %.2f x %.2f cm' % (sign, (low.x + high.x) / 2, (low.z + high.z) / 2, w, h))
    for obj in made:
        obj.vertex_groups.new(name='head').add(range(len(obj.data.vertices)), 1.0, 'REPLACE')
    M['activate'](head, *made)
    bpy.ops.object.join()


HAT_RAISE = 2.5    # cm: Tripo's brows sit higher than the scan's
TROUSER_RGB = (112, 62, 12)
TRIPO_SKIN_RGB = (252, 163, 44)
SKIN_RGB = (240, 190, 146)

main()
