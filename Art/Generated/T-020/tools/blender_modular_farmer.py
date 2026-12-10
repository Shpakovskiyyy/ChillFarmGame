"""Turn a Hunyuan3D character into swappable skeletal parts on the existing farmer skeleton.

blender.exe -b --factory-startup --python-exit-code 1 -P blender_modular_farmer.py --
    <char_textured.glb> <Farmer.blend> <out_dir> [YoungFarmer|GirlFarmer|BeardedFarmer|Carpenter|Fisher|Beekeeper]

1. Skin the mesh to a skeleton with SK_Farmer's bone names and hierarchy, placed on this body's own joints.
2. Pose every bone onto SK_Farmer's rest direction, bake that as the new rest pose and copy the bone rolls,
   so each bone's rest rotation equals SK_Farmer's. Clips made for SK_Farmer then apply unchanged; only
   bone lengths differ (use "Skeleton" translation retargeting in Unreal).
3. Cover the painted eyes with two mirrored eye meshes. Where a character asks for it, repaint what a hanging
   hand hid from the texture painter.
4. Cut into Head, Torso, Legs and Feet, all on the one skeleton, with the original normals kept across cuts.
5. Fit the hat (own static mesh) and give the head an 'UnderHat' morph that keeps hair inside the crown.
6. Write sockets.json (tool and hat attach points, component space, Blender cm).

Each character's measurements are in CHARACTERS below.
Character's left (_l) is +X; he faces -Y in Blender.
"""
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform, delaunay_2d_cdt

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_straw_hat
import farmer_bridges
import farmer_hand_pass
import farmer_parts
import polish
import headwear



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


# Everything measured on one body. Joint, cut, eye and hat numbers are raw Hunyuan glTF units
# (x, y-up, z-front) of that character's textured GLB. 'arm' is the |x| beyond which a point at that height
# is forearm or hand. 'tassel' is hanging cloth below the waist that stays with the torso, rigid on the pelvis:
# (side sign, innermost |x|, lowest y, colour test).
# 'repaint' regions on the +X side take their colours from the mirror image of the -X side:
# (slot, innermost x, lowest y, highest y).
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
        hat=('felt', 0.50, 0.800, 14.0), hip_back={'r': 0.0, 'l': 0.0}, back_carry=(1.0, 17.0, -3.0, 75.0),
        # Loose underside of the hair above the collar: box in final cm and its triangle count in this GLB.
        collar_sliver=(((-11.0, 11.0), (5.0, 10.1), (96.65, 98.0)), 136)),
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
        hat=('straw', 0.48, 0.800, 12.0), hip_back={'r': 0.0, 'l': 7.0}, back_carry=(2.75, 17.0, -10.0, 20.0),
        repaint=(('Legs', 0.12, -0.52, -0.19), ('Torso', 0.24, -0.19, -0.07)),
        # The scan fused the inner turn-ups: bridge faces to remove and the arcs that replace them, in final cm.
        cuff_web=dict(
            cut_half=0.65, cut_z=(23.0, 40.0), face_count=(154, 158),
            patch_spacing=1.15, merge_epsilon=1e-5,
            blend_x=(2.25, 8.0), blend_height=(-4.0, -1.6, 8.2, 12.0),
            lower_blend_x=4.8, lower_blend_height=(0.7, 2.8),
            normal_sample=0.01, uv_area_min=1e-10,
            weight_x=(5.0, 8.0), weight_min=1e-4, weight_prune=1e-6,
            # Height above the lower lip and inset from the crown, measured
            # from an intact outer turn-up. Sweep across the inner arc.
            profile=((-4.0, 5.2), (-2.0, 4.8), (-1.0, 4.0), (0.0, 2.8), (0.7, 1.0), (1.6, 0.25), (2.8, 0.07),
                     (5.6, 0.0), (7.0, 0.03), (8.1, 0.19), (9.2, 0.68), (10.2, 0.96),
                     (12.0, 1.05), (14.0, 1.1)),
            arc={
                'r': dict(y=0.9, base_z=27.0, tilt=0.04, rise=0.018, clearance=0.82, curvature=0.018,
                          uv=(0.772, 0.904, 0.0040, -0.0038)),
                'l': dict(y=1.2, base_z=26.6, tilt=0.035, rise=0.019, clearance=0.72, curvature=0.015,
                          uv=(0.285, 0.550, 0.0037, 0.0038)),
            })),
}

CHARACTERS.update(farmer_parts.CHARACTERS)

argv = sys.argv[sys.argv.index('--') + 1:]
SRC, REFERENCE, OUT = (os.path.abspath(a) for a in argv[:3])
PREFIX = argv[3] if len(argv) > 3 else 'YoungFarmer'
C = CHARACTERS[PREFIX]
NEW_FARMER = PREFIX in farmer_parts.CHARACTERS
HEIGHT = C['height']                                             # cm, soles to top of hair

JOINTS = dict(C['spine'])
for _s, _sign in (('l', 1), ('r', -1)):
    JOINTS.update({'%s_%s' % (n, _s): (x * _sign, y, z) for n, (x, y, z) in C['side'].items()})
TAILS = {'pelvis': 'spine_01', 'spine_01': 'spine_02', 'spine_02': 'spine_03', 'spine_03': 'neck_01',
         'neck_01': 'head', 'head': 'head_end'}
for _s in 'lr':
    for _bone, _tail in (('clavicle', 'upperarm'), ('upperarm', 'lowerarm'), ('lowerarm', 'hand'),
                         ('hand', 'hand_end'), ('thigh', 'calf'), ('calf', 'foot'), ('foot', 'ball'),
                         ('ball', 'ball_end')):
        TAILS['%s_%s' % (_bone, _s)] = '%s_%s' % (_tail, _s)

ARM_BONES = ('clavicle', 'upperarm', 'lowerarm', 'hand')
ARM_TOP = C['arm'][0][0]
NECK_LOW, NECK_HIGH, NECK_HALF, NECK_TEST = C['neck']
WAIST, SHOE_CUT = C['waist'], C['shoe_cut']
EYES, EYE_HALF = C['eyes'], C['eye_half']
HAT_STYLE, HAT_RADIUS, HAT_SEAT, HAT_PITCH = C['hat']


# ---------------------------------------------------------------- scene + source mesh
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


def face_colours(obj):
    """sRGB colour of each polygon, sampled from the texture at its UV centre."""
    image = next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE')
    width, height = image.size
    pixels = list(image.pixels)
    uv = obj.data.uv_layers.active.data
    colours = []
    for poly in obj.data.polygons:
        u = sum(uv[i].uv.x for i in poly.loop_indices) / poly.loop_total
        v = sum(uv[i].uv.y for i in poly.loop_indices) / poly.loop_total
        k = (int(v % 1.0 * (height - 1)) * width + int(u % 1.0 * (width - 1))) * 4
        colours.append(tuple(c * 255 for c in pixels[k:k + 3]))
    return colours


# ---------------------------------------------------------------- repairs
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


def repaint(obj, space, slots, regions):
    """The hanging left hand hid the hip from the texture painter. Give those texels the colour of the nearest
    point of the clean right hip's mirror image, fading in over the region's inner and lower borders."""
    image = next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE')
    width, height = image.size
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(height, width, 4)
    clean = pixels.copy()
    mesh = obj.data
    uv = mesh.uv_layers.active.data
    scale = np.array((width - 1, height - 1))
    centres = [space.raw_xy(p.center) for p in mesh.polygons]
    for slot, inner, low, high in regions:
        source = [p for p in mesh.polygons if slots[p.index] == slot and centres[p.index][0] < -(inner - 0.05)
                  and low - 0.03 < centres[p.index][1] < high + 0.03 and not is_forearm(*centres[p.index])]
        tree = BVHTree.FromPolygons([v.co for v in mesh.vertices], [list(p.vertices) for p in source])
        painted = 0
        for poly in mesh.polygons:
            x, y = centres[poly.index]
            if slots[poly.index] != slot or x < inner or not low < y < high or is_forearm(x, y):
                continue
            corners = np.array([uv[i].uv[:] for i in poly.loop_indices]) * scale
            points = [mesh.vertices[i].co for i in poly.vertices]
            a, b, c = corners
            area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
            if abs(area) < 1e-6:
                continue
            lo, hi = np.floor(corners.min(0) - 1).astype(int), np.ceil(corners.max(0) + 1).astype(int)
            for py in range(max(lo[1], 0), min(hi[1] + 1, height)):
                for px in range(max(lo[0], 0), min(hi[0] + 1, width)):
                    wb = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / area
                    wc = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / area
                    weights = np.array((1.0 - wb - wc, wb, wc))
                    slack = 1.2 / math.sqrt(abs(area))            # about a texel of bleed past the edges
                    if weights.min() < -slack:
                        continue
                    weights = np.clip(weights, 0.0, None)
                    weights /= weights.sum()
                    point = sum((p * float(w) for p, w in zip(points, weights)), Vector())
                    mirrored = Vector((-point.x, point.y, point.z))
                    hit, _, index, _ = tree.find_nearest(mirrored)
                    twin = source[index]
                    tri = [mesh.vertices[i].co for i in twin.vertices]
                    tri_uv = [Vector((*uv[i].uv, 0.0)) for i in twin.loop_indices]
                    at = barycentric_transform(hit, *tri, *tri_uv)
                    colour = clean[int(round(min(max(at.y, 0.0), 1.0) * (height - 1))),
                                   int(round(min(max(at.x, 0.0), 1.0) * (width - 1)))]
                    rx, ry = space.raw_xy(point)
                    fade = min(max((rx - inner) / 0.03, 0.0), 1.0) * min(max((ry - low) / 0.02, 0.0), 1.0)
                    pixels[py, px] = clean[py, px] * (1.0 - fade) + colour * fade
                    painted += 1
        print('REPAINT %s: %d texels from %d mirrored faces' % (slot, painted, len(source)))
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    image.pack()
    with open(os.path.join(OUT, '%s.png' % image.name), 'wb') as f:
        f.write(image.packed_file.data)


# ---------------------------------------------------------------- slots
def classify(obj, space):
    colours = face_colours(obj)
    slots, loose = [], []
    tassels, bun = C['tassel'], C['bun']

    def hanging(x, y):
        return tassels and tassels[2] < y <= WAIST and x * tassels[0] > tassels[1] and not is_forearm(x, y)

    for poly, rgb in zip(obj.data.polygons, colours):
        x, y = space.raw_xy(poly.center)
        free = False
        loose_cloth = hanging(x, y) and (len(tassels) < 5 or space.raw_back(poly.center) < tassels[4]
                                         or abs(x) > 0.305)
        if y > NECK_HIGH:
            slot = 'Head'
        elif bun and bun[0] < y <= bun[1] and abs(x) < bun[3] and space.raw_back(poly.center) > bun[2] and (
                is_hair(rgb) or space.raw_back(poly.center) > bun[2] + 0.05):
            slot, free = 'Head', True
        elif y > NECK_LOW and abs(x) < NECK_HALF:
            slot, free = ('Head' if NECK_TEST(rgb, y) else 'Torso'), True
        elif y > WAIST or is_forearm(x, y):
            slot = 'Torso'
        elif loose_cloth:
            slot, free = ('Torso' if tassels[3](rgb) else 'Legs'), True
        elif y > SHOE_CUT:
            slot = 'Legs'
        else:
            slot = 'Feet'
        slots.append(slot)
        loose.append(free)
    # Colour sampling leaves specks; let the colour-decided faces follow their neighbours.
    edges = {}
    for i, poly in enumerate(obj.data.polygons):
        for key in poly.edge_keys:
            edges.setdefault(key, []).append(i)
    near = [[] for _ in slots]
    for pair in edges.values():
        for a in pair:
            near[a].extend(b for b in pair if b != a)
    for _ in range(4):
        current = list(slots)
        for i, free in enumerate(loose):
            if free and near[i]:
                votes = [current[j] for j in near[i]]
                best = max(set(votes), key=votes.count)
                if votes.count(best) >= 2:
                    slots[i] = best
    rigid = {'pelvis': set(), 'head': set()}
    for poly, slot in zip(obj.data.polygons, slots):
        x, y = space.raw_xy(poly.center)
        if slot == 'Torso' and hanging(x, y) and (len(tassels) < 5 or space.raw_back(poly.center) < tassels[4]
                                                  or abs(x) > 0.305):
            rigid['pelvis'].update(poly.vertices)
        elif slot == 'Head' and bun and y <= NECK_HIGH + 0.03 and space.raw_back(poly.center) > bun[2]:
            rigid['head'].update(poly.vertices)
    return slots, rigid


def reassign_collar_sliver(body, slots, bounds, expected):
    """A scrap of hair under the bun lands on the torso and floats above the collar when the head is off. Give it
    back to the head. The box and count belong to one scan, so a changed mesh fails here instead of moving others."""
    moved = 0
    for poly in body.data.polygons:
        if slots[poly.index] == 'Torso' and all(low < axis < high for i in poly.vertices
                                                for axis, (low, high) in zip(body.data.vertices[i].co, bounds)):
            slots[poly.index] = 'Head'
            moved += 1
    assert moved == expected, 'collar sliver: found %d triangles, expected %d' % (moved, expected)
    print('COLLAR moved %d triangles to Head' % moved)


# ---------------------------------------------------------------- cuffs
def repair_rim(bm, faces):
    """Capture each new rim edge in the direction required by the replacement face."""
    selected = set(faces)
    rim = {}
    for edge in {e for face in faces for e in face.edges}:
        inside = [loop for loop in edge.link_loops if loop.face in selected]
        if len(inside) == 1:
            assert edge.is_manifold, 'Repair touches an existing open or non-manifold seam'
            outer = next(loop for loop in edge.link_loops if loop.face not in selected)
            a, b = outer.link_loop_next, outer
            assert a.vert not in rim, 'Repair rim branches at a vertex'
            rim[a.vert] = b.vert
    assert len(rim) >= 3, 'Empty repair rim'
    return rim


def rim_cycles(rim):
    remaining = set(rim)
    cycles = []
    while remaining:
        start = min(remaining, key=lambda v: v.index)
        cycle, vert = [], start
        while vert in remaining:
            remaining.remove(vert)
            cycle.append(vert)
            vert = rim[vert]
        assert vert == start, 'Repair rim does not form a closed cycle'
        cycles.append(cycle)
    return cycles


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def cuff_profile(height, profile):
    if height <= profile[0][0]:
        return profile[0][1]
    for i, ((low, a), (high, b)) in enumerate(zip(profile, profile[1:])):
        if height <= high:
            before, after = profile[max(i - 1, 0)], profile[min(i + 2, len(profile) - 1)]
            width = high - low
            t = (height - low) / width
            start = (b - before[1]) / (high - before[0])
            end = (after[1] - a) / (after[0] - low)
            return (a + (b - a) * smoothstep(t)
                    + width * t * (1 - t) * (start * (1 - t) - end * t))
    return profile[-1][1]


def cuff_height(y, z, arc):
    offset = y - arc['y']
    return z - arc['base_z'] - arc['tilt'] * offset - arc['rise'] * offset ** 2


def blend_weights(v, deform, allowed, strength, measurements):
    weights = dict(v[deform])
    total = sum(weight for g, weight in weights.items() if g in allowed)
    if strength == 1.0:
        assert total >= measurements['weight_min'], f'Cuff rim vertex {v.index} has no own-leg weights'
    elif total < measurements['weight_min']:
        return
    for g, weight in weights.items():
        new = (1 - strength) * weight
        if g in allowed:
            new += strength * weight / total
        if new > measurements['weight_prune']:
            v[deform][g] = new
        else:
            del v[deform][g]


def sweep_cuff_patch(bm, cycle, sign, arc, measurements, deform, groups):
    """Triangulate the medial arc in YZ, then sweep the rolled profile through it."""
    rim_points = [v.co.yz for v in cycle]
    points = rim_points.copy()
    spacing = measurements['patch_spacing']
    for row in range(math.floor(min(p.y for p in rim_points) / spacing),
                     math.ceil(max(p.y for p in rim_points) / spacing)):
        for column in range(math.floor(min(p.x for p in rim_points) / spacing),
                            math.ceil(max(p.x for p in rim_points) / spacing)):
            points.append(Vector(((column + 0.5 * (row % 2)) * spacing, row * spacing)))
    vertices, _, triangles, origins, _, _ = delaunay_2d_cdt(
        points, [], [list(range(len(cycle)))], 1, measurements['merge_epsilon'])
    used = {i for triangle in triangles for i in triangle}
    patch_vertices = {}
    for i in sorted(used):
        y, z = vertices[i]
        index, = origins[i]
        if index < len(cycle):
            patch_vertices[i] = cycle[index]
            continue
        v = bm.verts.new((sign * arc['clearance'], y, z))
        nearest = min(cycle, key=lambda source: (source.co.yz - vertices[i]).length_squared)
        for group in groups:
            weight = nearest[deform].get(group, 0.0)
            if weight:
                v[deform][group] = weight
        patch_vertices[i] = v

    # CDT is counterclockwise in YZ. The medial normal points toward the other cuff.
    uv = bm.loops.layers.uv.active
    u0, v0, along, across = arc['uv']
    material = cycle[0].link_faces[0].material_index
    for triangle in triangles:
        corners = [patch_vertices[i] for i in triangle[:: -sign]]
        face = bm.faces.new(corners)
        face.smooth = True
        face.material_index = material
        for loop in face.loops:
            y, z = loop.vert.co.yz
            horizontal = y - arc['y']
            height = cuff_height(y, z, arc)
            # Map onto one measured, continuous UV island of the outer roll.
            if sign > 0:
                loop[uv].uv = (u0 + along * height, v0 + across * horizontal)
            else:
                loop[uv].uv = (u0 + across * horizontal, v0 - along * height)
        a, b, c = (loop[uv].uv for loop in face.loops)
        assert abs((b - a).cross(c - a)) > measurements['uv_area_min'], 'Degenerate cuff UVs'
    for a, b in zip(cycle, cycle[1:] + cycle[:1]):
        edge = bm.edges.get((a, b))
        assert edge and edge.is_manifold and edge.is_contiguous, 'Cuff patch winding or weld failed'
    return set(patch_vertices.values()), len(triangles)


def repair_cuff_bridge(legs, measurements):
    """Separate the cuffs at rest and rebuild the missing inner arcs."""
    bm = bmesh.new()
    bm.from_mesh(legs.data)
    half = measurements['cut_half']
    low, high = measurements['cut_z']
    web = [f for f in bm.faces if all(low < v.co.z < high for v in f.verts)
           and min(v.co.x for v in f.verts) < half and max(v.co.x for v in f.verts) > -half]
    minimum, maximum = measurements['face_count']
    assert minimum <= len(web) <= maximum, f'Unexpected cuff bridge face count: {len(web)}'
    rim = repair_rim(bm, web)
    cycles = sorted(rim_cycles(rim), key=lambda cycle: cycle[0].co.x)
    assert len(cycles) == 2 and max(v.co.x for v in cycles[0]) < 0 < min(v.co.x for v in cycles[1]), (
        'Expected one cuff rim on each side of X=0')
    bmesh.ops.delete(bm, geom=web, context='FACES')
    deform = bm.verts.layers.deform.active
    affected = {}
    made = 0
    full_x, end_x = measurements['blend_x']
    bottom, full_bottom, full_top, top = measurements['blend_height']
    full_weight, end_weight = measurements['weight_x']
    sample = measurements['normal_sample']
    lower_full_x = measurements['lower_blend_x']
    lower, upper = measurements['lower_blend_height']
    profile = measurements['profile']
    for cycle, side, sign in zip(cycles, ('r', 'l'), (-1, 1)):
        arc = measurements['arc'][side]
        groups = {legs.vertex_groups[f'{bone}_{side}'].index for bone in ('thigh', 'calf')}
        for v in cycle:
            blend_weights(v, deform, groups, 1.0, measurements)
        patch, count = sweep_cuff_patch(bm, cycle, sign, arc, measurements, deform, groups)
        made += count
        for v in bm.verts:
            x, y, z = v.co
            medial_x = sign * x
            height = cuff_height(y, z, arc)
            if not (0 < medial_x < end_weight and bottom < height < top) and v not in patch:
                continue
            vertical = (smoothstep((height - bottom) / (full_bottom - bottom))
                        * smoothstep((top - height) / (top - full_top)))
            inner_x = full_x + (lower_full_x - full_x) * smoothstep((upper - height) / (upper - lower))
            strength = 1.0 if v in patch else vertical * smoothstep((end_x - medial_x) / (end_x - inner_x))
            if strength:
                offset = y - arc['y']
                target = arc['clearance'] + arc['curvature'] * offset ** 2 + cuff_profile(height, profile)
                v.co.x += strength * (sign * target - x)
                slope = (cuff_profile(height + sample, profile)
                         - cuff_profile(height - sample, profile)) / (2 * sample)
                across = 2 * arc['curvature'] * offset - slope * (arc['tilt'] + 2 * arc['rise'] * offset)
                affected[v] = (Vector((-sign, across, slope)).normalized(), strength)
            if v not in patch:
                strength = vertical * smoothstep((end_weight - medial_x) / (end_weight - full_weight))
                if strength:
                    blend_weights(v, deform, groups, strength, measurements)
        assert all(sign * v.co.x > 0 and set(v[deform].keys()).issubset(groups) for v in patch), (
            f'Cuff {side} crossed the midline or carries other-leg weights')

    # Smooth the rebuilt arc and its join. Transfer geometric normals only at
    # moved vertices so the surrounding scan keeps its authored normals.
    bm.normal_update()
    bm.verts.index_update()
    edited_normals = {v.index: v.normal.lerp(normal, strength).normalized()
                      for v, (normal, strength) in affected.items()}
    mesh = legs.data
    bm.to_mesh(mesh)
    bm.free()
    normals = [edited_normals.get(loop.vertex_index, normal.vector)
               for loop, normal in zip(mesh.loops, mesh.corner_normals)]
    for face in mesh.polygons:
        if any(index in edited_normals for index in face.vertices):
            face.use_smooth = True
    mesh.normals_split_custom_set(normals)
    print(f'CUFFS replaced {len(web)} bridge faces with {made} triangles')


# ---------------------------------------------------------------- rig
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


# ---------------------------------------------------------------- eyes
def flat_material(name, rgb, roughness):
    mat = make_straw_hat.material(name, rgb)
    mat.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = roughness
    return mat


def ellipsoid(name, centre, frame, half, material, space):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=24, v_segments=12, radius=1.0)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.transform(Matrix.Translation(centre) @ frame.to_4x4() @ Matrix.Diagonal((*half, 1.0)))
    mesh.materials.append(material)
    for poly in mesh.polygons:
        poly.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def make_eyes(body, space):
    dark = flat_material('M_%s_Eye' % PREFIX, (0.016, 0.007, 0.005), 0.25)
    shine = flat_material('M_%s_EyeShine' % PREFIX, (0.95, 0.95, 0.92), 0.2)
    hits = []
    for x, y in EYES:
        start = space.final((x, y, 1.0))
        normals, points = [], []
        for dx, dz in ((0, 0), (-1, 0), (1, 0), (0, -1), (0, 1)):
            offset = Vector((dx * EYE_HALF[0], 0, dz * EYE_HALF[1])) * space.scale * 0.8
            ok, point, normal, _ = body.ray_cast(start + offset, Vector((0, 1, 0)))
            assert ok, 'eye ray missed the face'
            points.append(point)
            normals.append(normal)
        hits.append((points[0], sum(normals, Vector()).normalized()))
    # Mirror the two measurements into each other so the pair cannot look cross-eyed.
    mid_x = (hits[0][0].x + hits[1][0].x) / 2
    half_gap = (hits[1][0].x - hits[0][0].x) / 2
    depth = (hits[0][0].y + hits[1][0].y) / 2
    height = (hits[0][0].z + hits[1][0].z) / 2
    tilt = Vector(((hits[1][1].x - hits[0][1].x) / 2, (hits[0][1].y + hits[1][1].y) / 2,
                   (hits[0][1].z + hits[1][1].z) / 2))
    eyes = []
    for sign in (-1, 1):
        normal = Vector((tilt.x * sign, tilt.y, tilt.z)).normalized()
        right = normal.cross(Vector((0, 0, 1))).normalized()
        if right.x < 0:
            right.negate()
        up = right.cross(normal).normalized()
        if up.z < 0:
            up.negate()
        frame = Matrix((right, up, right.cross(up))).transposed()
        outward = frame.col[2] if frame.col[2].dot(normal) > 0 else -frame.col[2]
        centre = Vector((mid_x + half_gap * sign, depth, height)) + outward * 0.15
        w, h = EYE_HALF[0] * space.scale, EYE_HALF[1] * space.scale
        thick = 0.011 * space.scale
        eyes.append(ellipsoid('Eye', centre, frame, (w, h, thick), dark, space))
        glint = centre + right * (-0.34 * w) + up * (0.40 * h) + outward * (thick * 0.86)
        eyes.append(ellipsoid('Shine', glint, frame, (w * 0.27, h * 0.20, thick * 0.3), shine, space))
    return eyes


# ---------------------------------------------------------------- split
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


def plug_bun_contact(parts, space):
    """The bun rests on the back, so cutting it off leaves a hole in both the torso and the bun. Close each with
    a fan in the plain colour of its rim, or they show when the head tilts or is swapped."""
    low, high, behind, half = C['bun']
    for slot in ('Head', 'Torso'):
        mesh = parts[slot].data
        bm = bmesh.new()
        bm.from_mesh(mesh)
        uv = bm.loops.layers.uv.active
        colours = face_colours(parts[slot])
        bm.faces.ensure_lookup_table()
        left = set()
        for e in bm.edges:
            mid = (e.verts[0].co + e.verts[1].co) / 2
            x, y = space.raw_xy(mid)
            if e.is_boundary and low - 0.03 < y < high and abs(x) < half and space.raw_back(mid) > behind - 0.05:
                left.add(e)
        filled = made = 0
        while left:
            chain, queue = [], [left.pop()]
            while queue:
                e = queue.pop()
                chain.append(e)
                for v in e.verts:
                    for other in v.link_edges:
                        if other in left:
                            left.remove(other)
                            queue.append(other)
            # The contact is the large loop reaching down the back; the neck cut and specks stay open.
            if len(chain) < 12 or min(space.raw_xy(v.co)[1] for e in chain for v in e.verts) > NECK_LOW:
                continue
            rim = sorted((e.link_faces[0] for e in chain), key=lambda f: lum(colours[f.index]))
            middle = rim[len(rim) // 2]
            colour = sum((l[uv].uv for l in middle.loops), Vector((0.0, 0.0))) / len(middle.loops)
            centre = bm.verts.new(sum((v.co for e in chain for v in e.verts), Vector()) / (2 * len(chain)))
            for e in chain:
                loop = e.link_loops[0]
                corners = (loop.link_loop_next.vert, loop.vert, centre)
                face = bm.faces.new(corners, loop.face)
                face.smooth = True
                for corner in face.loops:
                    corner[uv].uv = colour
                made += 1
            deform = bm.verts.layers.deform.active
            centre[deform].clear()
            centre[deform][parts[slot].vertex_groups['head' if slot == 'Head' else 'spine_03'].index] = 1.0
            filled += 1
        bm.to_mesh(mesh)
        bm.free()
        print('PLUG %s: %d loop(s) closed with %d faces' % (slot, filled, made))
        assert filled, 'no bun contact found on the %s' % slot


# ---------------------------------------------------------------- hat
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


# ---------------------------------------------------------------- sockets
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


# ---------------------------------------------------------------- export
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


def main():
    os.makedirs(OUT, exist_ok=True)
    reference = reference_bones(REFERENCE)
    body = load_mesh()
    space = Space(body.data)
    body.data.transform(Matrix.Scale(space.scale, 4) @ Matrix.Translation(-space.offset))
    body.data.update()
    sash = None
    if PREFIX == "Fisher":
        cut_level(body, space, -.076)
        sash = farmer_parts.fisher_sash_source(body, space, is_forearm)
        farmer_parts.repair_fisher_trousers(body, space)
    if "trouser_join" in C:
        cut_level(body, space, C["trouser_join"])
    cut_level(body, space, SHOE_CUT)
    if C['waist_cut']:
        cut_level(body, space, WAIST, back_only=PREFIX == "Carpenter")
    seat_scan = farmer_parts.carpenter_seat_scan(body, space) if PREFIX == "Carpenter" else None
    if NEW_FARMER:
        cut_level(body, space, NECK_LOW, front_tilt=C.get('neck_tilt', 0.))
        body.data.update()
        slots, rigid = farmer_parts.classify(PREFIX, body, space, face_colours(body), C, is_forearm)
    else:
        slots, rigid = classify(body, space)
    if 'collar_sliver' in C:
        reassign_collar_sliver(body, slots, *C['collar_sliver'])
    if 'repaint' in C:
        os.makedirs(OUT, exist_ok=True)
        repaint(body, space, slots, C['repaint'])
    body.data.materials[0].name = 'M_%s' % PREFIX

    arm = build_armature(space, reference)
    skin(body, arm, space, rigid)
    if NEW_FARMER:
        farmer_parts.weights(PREFIX, body, space, slots, C, arm_edge)
    eyes = make_eyes(body, space)
    parts = split(body, slots)
    if NEW_FARMER:
        farmer_parts.cap_parts(PREFIX, parts, space, fisher_sash=sash, carpenter_seat=seat_scan)
    for eye in eyes:
        eye.parent = arm
        eye.vertex_groups.new(name='head').add(range(len(eye.data.vertices)), 1.0, 'REPLACE')
        eye.modifiers.new('Armature', 'ARMATURE').object = arm
    activate(parts['Head'], *eyes)
    bpy.ops.object.join()

    if C.get('bun'):
        plug_bun_contact(parts, space)
    drop = match_reference_pose(list(parts.values()), arm, reference)
    if 'cuff_web' in C:                                          # measured in the reference pose
        repair_cuff_bridge(parts['Legs'], C['cuff_web'])
    if NEW_FARMER:
        drop = normalize_height(arm, parts, space, drop)
        polish.apply(PREFIX, parts)
        farmer_parts.smooth_sections(parts)
        seat = space.final((0, HAT_SEAT, 0)).z - drop
        accessories, hat_frame = headwear.build(PREFIX, parts['Head'], space.scale, seat, HAT_PITCH,
                                               HAT_RADIUS * space.scale, arm)
    else:
        farmer_bridges.apply(PREFIX, parts)
        farmer_parts.smooth_sections(parts)
        hat, hat_frame = fit_hat(parts['Head'], space, drop)
        accessories = [hat]
    points = sockets(arm, parts, hat_frame)
    if NEW_FARMER:
        offset, roll = C['rod_carry']
        rod_placement = {'offset_cm': [0., 0., offset], 'rotation_deg': [0., 0., roll]}
        x, y, z, roll = C['axe_carry']
        axe_placement = {'offset_cm': [x, y, z], 'rotation_deg': [0., 0., roll]}
    if NEW_FARMER and '--fit-back' in argv:
        from fit_back import fit_existing

        back = next(point for point in points if point['name'] == 'back_tool')
        fitted, rod_placement = fit_existing(back, C['back_carry'][0], parts, accessories, axe_placement=axe_placement)
        back['location'] = [round(c, 3) for c in fitted['location']]
        back['axes'] = {axis: [round(c, 4) for c in values] for axis, values in fitted['axes'].items()}

    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, '%s.blend' % PREFIX))
    for part in parts.values():
        export_fbx(os.path.join(OUT, part.name + '.fbx'), [part, arm], {'MESH', 'ARMATURE'})
    for accessory in accessories:
        if NEW_FARMER:
            accessory.parent = None
        accessory.matrix_world = Matrix.Identity(4)             # accessory files use head_hat socket space
        export_fbx(os.path.join(OUT, accessory.name + '.fbx'), [accessory], {'MESH'})
    socket_data = {'space': 'Blender component space, cm, Z up, character faces -Y, _l is +X',
                   'height_cm': HEIGHT, 'sockets': points}
    if NEW_FARMER:
        socket_data['back_tool_placements'] = {'fishing_rod': rod_placement, 'axe': axe_placement}
    with open(os.path.join(OUT, 'sockets.json'), 'w') as f:
        json.dump(socket_data, f, indent=2)
    farmer_hand_pass.apply(OUT, PREFIX)
    print('DONE', OUT)


main()
