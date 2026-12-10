import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

OUT = Path(sys.argv[sys.argv.index('--') + 1]).resolve()
FARMERS = Path('W:/Dev/Hunyuan3D-2/outputs/ue')
# id, FBX stem, length, ceiling, measured axis, grip height, second and back anchors
TARGETS = (
    ('fishing_rod', 'FishingRod', 150, 3000, 2, 22, 40, 48),
    ('axe', 'Axe', 65, 3000, 2, 12, 20, 24),
    ('hoe', 'Hoe', 105, 3000, 2, 20, 33, 38),
    ('pickaxe', 'Pickaxe', 75, 3000, 2, 14, 24, 28),
    ('watering_can', 'WateringCan', 40, 4000, 2, None, None, None),
    ('harvest_basket', 'HarvestBasket', 40, 6000, 1, None, None, None),
    ('seed_bag', 'SeedBag', 22, 3000, 1, None, None, None),
)
GRIP = Vector((0, 0, 0))
ERRORS = []


def require(ok, message):
    if not ok:
        ERRORS.append(message)
        print('FAIL:', message)


def texture_images(obj):
    return [node.image for material in obj.data.materials if material and material.node_tree
            for node in material.node_tree.nodes if node.type == 'TEX_IMAGE' and node.image]


def grip_inside(tree):
    nearest = tree.find_nearest(GRIP)
    if nearest[0] is None:
        return False
    if nearest[3] <= .5:
        return True
    # A closed handle has an odd number of intersections from an interior point.
    votes = 0
    for direction in ((.391, .527, .754), (-.61, .38, .69), (.42, -.85, -.31)):
        ray = Vector(direction).normalized()
        start = GRIP
        count = 0
        for _ in range(100):
            point, _, _, _ = tree.ray_cast(start, ray)
            if point is None:
                break
            count += 1
            start = point + ray * .0001
        votes += count % 2
    return votes >= 2


def grip_diameter(tree):
    widths = []
    for ray in (Vector((1, 0, 0)), Vector((0, 1, 0))):
        hits = [tree.ray_cast(GRIP, direction) for direction in (ray, -ray)]
        if any(hit[0] is None for hit in hits):
            return 0
        widths.append(sum(hit[3] for hit in hits))
    return math.sqrt(math.prod(widths))


def check_placements(entry, ident, back):
    use = 'hand_l_tool' if ident in ('harvest_basket', 'seed_bag') else 'hand_r_tool'
    placement_files = ['front', 'side', use]
    expected = [(use, [0, 0, 0], [90, 0, 0] if ident == 'seed_bag' else [0, 0, 0])]
    if back:
        expected.append(('back_tool', [0, 0, back], [0, 0, 0]))
        placement_files.append('back_tool')
    if ident == 'seed_bag':
        expected.append(('hip_l_tool', [0, 0, 0], [180, 0, 0]))
        placement_files.append('hip_l_tool')
    actual = [(p['socket'], p['offset_cm'], p['rotation_deg']) for p in entry['placements']]
    require(actual == expected, f'{ident}: incorrect placement transforms')
    for suffix in placement_files:
        require((OUT / 'renders' / f'{ident}_{suffix}.png').is_file(),
                f'{ident}: missing {suffix} render')


def check_tool(spec, entry):
    ident, name, length, ceiling, axis, grip_height, second, back = spec
    stem = f'SM_{name}'
    fbx_file = OUT / 'fbx' / f'{stem}.fbx'
    blend_file = OUT / 'blend' / f'{stem}.blend'
    require(fbx_file.is_file() and blend_file.is_file(), f'{name}: missing FBX or blend')
    if not fbx_file.is_file() or not blend_file.is_file():
        return
    require(entry['file'] == f'fbx/{stem}.fbx' and entry['ceiling'] == ceiling
            and entry['length_axis'] == 'XYZ'[axis] and entry['length_cm'] == length,
            f'{name}: manifest does not match the brief')
    require(entry['grip'] == [0, 0, 0] and entry['bar_axis'] == 'Z'
            and entry['second_grip'] == ([0, 0, second] if second else None)
            and entry['back_carry'] == ([0, 0, back] if back else None),
            f'{name}: incorrect grip or carry anchor')
    texture = entry['texture_adjust']
    texture_path = OUT / texture['file']
    require(texture_path.is_file(), f'{name}: missing standalone texture')
    texture_bytes = texture_path.read_bytes() if texture_path.is_file() else b''
    if texture['source_luma'] < texture['concept_luma']:
        require(abs(texture['adjusted_luma'] - texture['concept_luma'])
                < abs(texture['source_luma'] - texture['concept_luma']),
                f'{name}: gamma did not bring luma closer')
    check_placements(entry, ident, back)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = .01
    bpy.ops.import_scene.fbx(filepath=str(fbx_file), use_image_search=False)
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == 'MESH']
    require(len(meshes) == 1, f'{name}: FBX must contain one mesh')
    if len(meshes) != 1:
        return
    obj, = meshes
    require(obj.matrix_world.translation.length < .001, f'{name}: FBX origin is displaced')
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.transform(obj.matrix_world)
    require(bool(bm.verts) and bool(bm.faces), f'{name}: empty mesh')
    if not bm.faces:
        bm.free()
        return
    low = [min(v.co[i] for v in bm.verts) for i in range(3)]
    high = [max(v.co[i] for v in bm.verts) for i in range(3)]
    measured = high[axis] - low[axis]
    require(abs(measured / length - 1) <= .05, f'{name}: length {measured:.2f} cm')
    if ident == 'fishing_rod':
        require(abs(measured - length) <= .1, f'{name}: target length is 150 cm, got {measured:.2f}')
    tree = BVHTree.FromBMesh(bm)
    require(grip_inside(tree), f'{name}: origin is outside the handle by more than 0.5 cm')
    diameter = grip_diameter(tree)
    require(abs(diameter - entry['grip_diameter_cm']) <= .05,
            f'{name}: measured grip diameter {diameter:.2f} differs from manifest')
    if grip_height is not None:
        require(abs(low[2] + grip_height) <= .5, f'{name}: grip height above butt is {-low[2]:.2f}')
        minimum, maximum = (4.3, 4.7) if ident == 'fishing_rod' else (5.5, 6.5)
        require(minimum <= diameter <= maximum, f'{name}: wrap diameter out of range')
        adjustment = entry.get('grip_radius_adjust') or {}
        factor = adjustment.get('radial_factor', 0)
        require(0 < factor <= 1 and abs(adjustment.get('original_cm', 0) * factor - diameter) <= .25,
                f'{name}: radial factor is missing or inconsistent with the measured grip')
    triangles = sum(len(f.verts) - 2 for f in bm.faces)
    require(triangles <= ceiling and triangles == entry['triangles'],
            f'{name}: incorrect triangle count {triangles}')
    require(bool(obj.data.uv_layers), f'{name}: missing UVs')
    require(any(image.packed_file and image.packed_file.data == texture_bytes and image.size[0] > 0
                for image in texture_images(obj)), f'{name}: FBX does not embed the adjusted PNG')
    require(all(v.link_faces for v in bm.verts), f'{name}: loose vertices')
    require(all(f.calc_area() > 1e-8 for f in bm.faces), f'{name}: zero-area faces')
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=.0001)
    actual_edges = sum(edge.is_boundary for edge in bm.edges)
    require(actual_edges == entry['boundary_after']['edges']
            and actual_edges <= entry['boundary_before']['edges']
            and entry['boundary_after']['components'] <= entry['boundary_before']['components'],
            f'{name}: added mesh boundaries after welding')
    bm.free()

    bpy.ops.wm.open_mainfile(filepath=str(blend_file))
    objects = list(bpy.context.scene.objects)
    require(len(objects) == 1 and objects[0].type == 'MESH', f'{name}: blend must contain one mesh')
    if len(objects) == 1 and objects[0].type == 'MESH':
        obj, = objects
        delta = obj.matrix_world - Matrix.Identity(4)
        units = bpy.context.scene.unit_settings
        require(max(abs(value) for row in delta for value in row) < 1e-5
                and units.system == 'METRIC' and abs(units.scale_length - .01) < 1e-6,
                f'{name}: blend transform or units')
        require(any(image.packed_file and image.packed_file.data == texture_bytes
                    for image in texture_images(obj)), f'{name}: blend does not pack the adjusted PNG')
    print(f'{name} {triangles} tris | {measured:.2f} cm | {actual_edges} boundary edges')


def check_farmer(name):
    source = FARMERS / name
    original = {s['name']: s for s in json.loads((source / 'sockets.json').read_text())['sockets']}
    corrected = OUT / 'sockets' / name / 'sockets.json'
    require(corrected.is_file(), f'{name}: missing sockets')
    if not corrected.is_file():
        return
    sockets = json.loads(corrected.read_text())['sockets']
    fixed = {s['name']: s for s in sockets}
    require(len(sockets) == 6 and set(original) == set(fixed), f'{name}: socket names differ')
    require(fixed.get('head_hat') == original.get('head_hat'), f'{name}: head_hat changed')
    if set(original) != set(fixed):
        return
    bpy.ops.wm.open_mainfile(filepath=str(source / f'{name}.blend'))
    arm = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE' and 'hand_r' in o.data.bones)
    parts = [obj for obj in bpy.context.scene.objects if obj.type == 'MESH'
             and obj.name.endswith(('_Torso', '_Legs'))]
    for sock_name, sock in fixed.items():
        check = f'{name}/{sock_name}'
        x, y, z = [Vector(sock['axes'][axis]) for axis in 'xyz']
        require(all(abs(v.length - 1) < .001 for v in (x, y, z))
                and max(abs(x.dot(y)), abs(y.dot(z)), abs(z.dot(x))) < .001
                and x.cross(y).dot(z) > .999, f'{check}: invalid frame')
        old = original[sock_name]
        require(sock['bone'] == old['bone'] and sock['bone_head'] == old['bone_head'],
                f'{check}: bone binding changed')
        if sock_name.startswith('hand_'):
            bone = arm.data.bones[sock['bone']]
            direction = bone.tail_local - bone.head_local
            direction = (direction - z * direction.dot(z)).normalized()
            require((-y).dot(direction) > .95 and z.dot(Vector(old['axes']['z'])) > .95,
                    f'{check}: hand direction')
        elif sock_name.startswith('hip_'):
            require(z.z > .95 and y.y > .95, f'{check}: hip direction')
            sign = -1 if sock_name == 'hip_r_tool' else 1
            position = Vector(sock['location'])
            require(sign * position.x > 0, f'{check}: wrong side of pelvis')
            distance = []
            for part in parts:
                local = part.matrix_world.inverted()
                hit, point, _, _ = part.ray_cast(local @ position,
                                                  local.to_3x3() @ Vector((-sign, 0, 0)), distance=3)
                if hit:
                    world = part.matrix_world @ point
                    if sign * world.x > 0:
                        distance.append(sign * (position.x - world.x))
            require(distance and abs(min(distance) - 2.5) <= .003, f'{check}: surface offset {distance}')
        elif sock_name == 'back_tool':
            vertical = Vector((-.5, 0, math.sqrt(3) / 2))
            perpendicular = Vector((-math.sqrt(3) / 2, 0, -.5))
            require(z.dot(vertical) > .95 and (-y).dot(perpendicular) > .95,
                    f'{check}: back direction')
    right, left = (fixed[f'hip_{side}_tool']['location'][0] for side in 'rl')
    require(right < 0 < left, f'{name}: hip_r X < 0 < hip_l X failed')
    print(f'{name} {len(sockets)} sockets | hip X {right:.3f}, {left:.3f} cm')


def main():
    entries = json.loads((OUT / 'manifest.json').read_text(encoding='utf-8'))['tools']
    by_id = {entry['id']: entry for entry in entries}
    require(len(entries) == len(TARGETS) and set(by_id) == {spec[0] for spec in TARGETS},
            'manifest must contain exactly seven tools')
    for spec in TARGETS:
        if spec[0] in by_id:
            check_tool(spec, by_id[spec[0]])
    for name in ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer'):
        check_farmer(name)
    if ERRORS:
        raise RuntimeError(f'{len(ERRORS)} asset checks failed')
    print('All checks passed')


if __name__ == '__main__':
    main()
