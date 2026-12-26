"""Cuts the repainted wild animals into the parts the game moves, at the size and facing the game wants.

blender -b -P blender_cut_animals.py -- <painted_dir> <out_dir> [Name ...]

Reads SM_<Name>.blend (blender_repaint_animal.py) and writes for each animal
  SM_<Name>_<Part>.fbx   Body, Head, Leg0..3 (front left, front right, back left, back right), Wing0, Wing1
  T_<Name>.png           the paint
  animals.json           where each part turns, in centimetres and Unreal's axes (X ahead, Y right, Z up)
A part's origin is its joint. Where a part comes off, both sides are closed and the body keeps a ball in the joint, so
turning a leg or a head opens no hole. The normals are the ones of the whole animal, or the cuts would show.

Shares in MODELS are tenths of the animal's height, ahead of the middle and up, as read from a side view.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

# height: centimetres. origin: what stands at the actor's own point. legs: where they come off.
# head: the line the head comes off along, from the back of the neck to the throat.
MODELS = {
    'Fox': dict(height=75, origin=(1.1, 0), legs=2.45, head=((2.0, 6.1), (4.9, 4.9))),
    'Stag': dict(height=190, origin=(-.9, 0), legs=2.8, head=((0.2, 5.7), (2.7, 3.9))),
    'Doe': dict(height=145, origin=(-.8, 0), legs=3.5, head=((0.4, 6.5), (2.9, 4.7))),
    'Fawn': dict(height=85, origin=(-.7, 0), legs=3.2, head=((0.2, 6.1), (2.3, 4.6))),
    'Rabbit': dict(height=65, origin=(0, 0), head=((0.9, 4.35), (3.4, 3.6))),
    # The waterline is at the origin; nobody ever sees a duck's feet.
    'DuckHen': dict(height=48, origin=(0, 3.1), drop=1.95, head=((0.5, 6.55), (2.6, 6.55)), wings='SongbirdFlying', wing_scale=1.75, shoulder=(-.2, 5.2, 1.2), wing_colour='brown'),
    'Drake': dict(height=50, origin=(0, 3.1), drop=1.95, head=((0.5, 6.55), (2.6, 6.55)), wings='SongbirdFlying', wing_scale=1.8, shoulder=(-.2, 5.2, 1.2), wing_colour='back'),
    # A small bird has no neck to speak of: it tips over from the hips.
    'Songbird': dict(height=25, origin=(1.3, 0), head=((0.0, 2.4), (2.6, 2.4)), plug=False, behind=1),
    'SongbirdFlying': dict(height=22, origin=(3.0, 0), wing_cut=3.15),
    'Frog': dict(height=20, origin=(0, 0)),
}
BALL = 0.9
INSIDE = 0.08


def nearest_texel(places, spec, name):
    """The UV of a texel well inside the biggest patch of a colour."""
    import numpy as np
    data = np.load(places)
    mask = (data['labels'] == list(spec['colours']).index(name)) & data['covered']
    deep = mask.copy()
    while True:
        smaller = deep & np.roll(deep, 1, 0) & np.roll(deep, -1, 0) & np.roll(deep, 1, 1) & np.roll(deep, -1, 1)
        if not smaller.any():
            break
        deep = smaller
    y, x = np.argwhere(deep)[0]
    size = mask.shape[0]
    return ((x + .5) / size, (y + .5) / size)


class Animal:
    def __init__(self, name, painted):
        self.name, self.spec = name, MODELS[name]
        bpy.ops.wm.open_mainfile(filepath=os.path.join(painted, f'SM_{name}.blend'))
        obj = next(o for o in bpy.data.objects if o.type == 'MESH' and o.name.startswith('SM_'))
        self.image = next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE')
        self.material = obj.data.materials[0]
        mesh = obj.data
        mesh.transform(obj.matrix_world)
        low, high = min(v.co.z for v in mesh.vertices), max(v.co.z for v in mesh.vertices)
        # The models look along -Y; the game's animals look along X.
        scale = self.spec['height'] / (high - low)
        ahead, up = self.spec['origin']
        self.tenth = self.spec['height'] / 10
        mesh.transform(Matrix.Translation((-ahead * self.tenth, 0, -up * self.tenth)) @ Matrix.Rotation(math.pi / 2, 4, 'Z')
                       @ Matrix.Scale(scale, 4) @ Matrix.Translation((0, 0, -low)))
        self.whole = mesh
        self.normals = [v.normal.copy() for v in mesh.vertices]
        self.tree = BVHTree.FromPolygons([v.co for v in mesh.vertices], [p.vertices for p in mesh.polygons])
        self.bm = bmesh.new()
        self.bm.from_mesh(mesh)
        self.close([e for e in self.bm.edges if e.is_boundary])
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        self.part = self.bm.faces.layers.int.new('part')
        self.names = ['Body']
        self.joints = {'Body': Vector()}
        self.balls = []

    def at(self, ahead, up):
        origin = self.spec['origin']
        return Vector(((ahead - origin[0]) * self.tenth, 0, (up - origin[1]) * self.tenth))

    def close(self, rim):
        """Fills open edges in the colour next to them."""
        layer = self.bm.loops.layers.uv.active
        for face in bmesh.ops.holes_fill(self.bm, edges=rim, sides=0)['faces'] if rim else []:
            other = next(f for e in face.edges for f in e.link_faces if f is not face)
            for loop in face.loops:
                loop[layer].uv = other.loops[0][layer].uv

    def cut(self, name, point, normal, belongs, ball=True, always=lambda c: False):
        """Everything of the body beyond the plane that belongs(centre) becomes a part, turning where it came off."""
        bm = self.bm
        faces = [f for f in bm.faces if f[self.part] == 0 and belongs(f.calc_center_median())]
        geom = set(faces) | {e for f in faces for e in f.edges} | {v for f in faces for v in f.verts}
        bmesh.ops.bisect_plane(bm, geom=list(geom), plane_co=point, plane_no=normal, dist=1e-4)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        index = len(self.names)
        self.names.append(name)
        for face in bm.faces:
            centre = face.calc_center_median()
            if face[self.part] == 0 and belongs(centre) and ((centre - point).dot(normal) > 0 or always(centre)):
                face[self.part] = index
        ring = [e for e in bm.edges if len({f[self.part] for f in e.link_faces}) == 2 and any(f[self.part] == index for f in e.link_faces)]
        spots = [v.co for e in ring for v in e.verts]
        if not spots:
            raise RuntimeError(f'{self.name}: nothing came off for {name}')
        low = Vector([min(s[i] for s in spots) for i in range(3)])
        high = Vector([max(s[i] for s in spots) for i in range(3)])
        centre = (low + high) / 2
        self.joints[name] = centre
        if ball:
            along = Vector((high.x - low.x, 0, high.z - low.z)).length / 2
            uv = self.uv_at(ring)
            self.balls.append((centre, along * BALL, (high.y - low.y) / 2 * BALL, uv))
        print(f'[cut] {self.name} {name}: ring of {len(ring)} edges, joint {[round(c, 1) for c in centre]}, size {[round(c, 1) for c in high - low]}')

    def uv_at(self, ring):
        layer = self.bm.loops.layers.uv.active
        top = max(ring, key=lambda e: (e.verts[0].co.z + e.verts[1].co.z, e.calc_length()))
        face = top.link_faces[0]
        return sum((l[layer].uv for l in face.loops), Vector((0, 0))) / len(face.loops)

    def normal_at(self, point):
        place, _, index, _ = self.tree.find_nearest(point)
        corners = list(self.whole.polygons[index].vertices)[:3]
        a, b, c = (self.whole.vertices[i].co for i in corners)
        return barycentric_transform(place, a, b, c, *(self.normals[i] for i in corners)).normalized()

    def build(self, name):
        """The part as an object with its joint at the origin."""
        index = self.names.index(name)
        bm = self.bm.copy()
        layer = bm.loops.layers.uv.active
        part = bm.faces.layers.int['part']
        fresh = bm.faces.layers.int.new('fresh')
        shared = {tuple(sorted((tuple(e.verts[0].co), tuple(e.verts[1].co)))) for e in bm.edges
                  if len({f[part] for f in e.link_faces}) == 2}
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f[part] != index], context='FACES')
        rim = [e for e in bm.edges if e.is_boundary and tuple(sorted((tuple(e.verts[0].co), tuple(e.verts[1].co)))) in shared]
        colour = {v: l[layer].uv.copy() for e in rim for f in e.link_faces for l in f.loops for v in [l.vert]}
        filled = bmesh.ops.holes_fill(bm, edges=rim, sides=0)['faces'] if rim else []
        filled = bmesh.ops.triangulate(bm, faces=filled)['faces'] if filled else []
        for face in filled:
            face[fresh] = 1
            shade = colour.get(face.verts[0], Vector((0, 0)))
            for loop in face.loops:
                loop[layer].uv = shade
        if name == 'Body':
            for centre, along, aside, uv in self.balls:
                made = bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=8, radius=1,
                                                 matrix=Matrix.Translation(centre) @ Matrix.Diagonal((along, aside, along, 1)))
                # It may not show while the animal stands as it was made.
                for vert in made['verts']:
                    place, normal, _, _ = self.tree.find_nearest(vert.co)
                    if (vert.co - place).dot(normal) > -INSIDE * self.tenth:
                        vert.co = place - normal * INSIDE * self.tenth
                for face in {f for v in made['verts'] for f in v.link_faces}:
                    face[fresh] = 1
                    for loop in face.loops:
                        loop[layer].uv = uv
        bmesh.ops.recalc_face_normals(bm, faces=[f for f in bm.faces if f[fresh]])
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        for face in bm.faces:
            face.smooth = True
        bm.normal_update()
        bm.faces.index_update()
        bm.verts.index_update()
        normals = [v.normal.copy() if f[fresh] else self.normal_at(v.co) for f in bm.faces for v in (l.vert for l in f.loops)]
        mesh = bpy.data.meshes.new(f'SM_{self.name}_{name}')
        bm.to_mesh(mesh)
        bm.free()
        mesh.transform(Matrix.Translation(-self.joints[name]))
        mesh.normals_split_custom_set(normals)
        return self.add(mesh)

    def add(self, mesh):
        mesh.materials.clear()
        mesh.materials.append(self.material)
        obj = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


def borrow_wings(animal, painted, out):
    """A duck's folded wings are part of its body; in the air it gets the small bird's, in its own colour."""
    spec = animal.spec
    with open(os.path.join(os.path.dirname(painted.rstrip('/\\')), 'wild_animals_rules', f'{animal.name}.json')) as file:
        uv = nearest_texel(os.path.join(painted, f'SM_{animal.name}_places.npz'), json.load(file), spec['wing_colour'])
    made = []
    for side in (0, 1):
        with bpy.data.libraries.load(os.path.join(out, 'SongbirdFlying_parts.blend')) as (source, target):
            target.meshes = [f'SM_SongbirdFlying_Wing{side}']
        mesh = target.meshes[0]
        mesh.name = f'SM_{animal.name}_Wing{side}'
        mesh.transform(Matrix.Scale(spec['wing_scale'], 4))
        for loop in mesh.uv_layers.active.data:
            loop.uv = uv
        ahead, up, aside = spec['shoulder']
        joint = animal.at(ahead, up)
        joint.y = aside * animal.tenth * (1 if side == 0 else -1)
        animal.joints[f'Wing{side}'] = joint
        made.append(animal.add(mesh))
    return made


def mirror_wing(animal, objects):
    """The left wing came with a hole through it, so it is the right one turned over."""
    left, right = (next(o for o in objects if o.data.name.endswith(f'Wing{side}')) for side in (0, 1))
    name = left.data.name
    mesh = right.data.copy()
    normals = [n.vector.copy() for n in mesh.corner_normals]
    mesh.transform(Matrix.Scale(-1, 4, (0, 1, 0)))
    mesh.flip_normals()
    old = {(p.index, mesh.loops[i].vertex_index): Vector((1, -1, 1)) * normals[j]
           for p, q in zip(mesh.polygons, right.data.polygons) for i in p.loop_indices
           for j in q.loop_indices if right.data.loops[j].vertex_index == mesh.loops[i].vertex_index}
    mesh.normals_split_custom_set([old[(p.index, mesh.loops[i].vertex_index)] for p in mesh.polygons for i in p.loop_indices])
    worn = left.data
    worn.name = 'worn'
    mesh.name = left.name = name
    left.data = mesh
    joint = animal.joints['Wing1']
    animal.joints['Wing0'] = Vector((joint.x, -joint.y, joint.z))


def process(name, painted, out):
    animal = Animal(name, painted)
    spec = animal.spec
    bm = animal.bm
    if 'drop' in spec:
        level = animal.at(0, spec['drop'])
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=level, plane_no=(0, 0, -1), clear_outer=True)
        animal.close([e for e in bm.edges if e.is_boundary])
    if 'legs' in spec:
        point = animal.at(0, spec['legs'])
        # Left is +Y here and -Y in Unreal.
        for index, (ahead, left) in enumerate(((True, True), (True, False), (False, True), (False, False))):
            animal.cut(f'Leg{index}', point, Vector((0, 0, -1)), lambda c, a=ahead, l=left: (c.x > 0) == a and (c.y > 0) == l)
    if 'head' in spec:
        back, throat = (animal.at(*p) for p in spec['head'])
        line = (throat - back).normalized()
        animal.cut('Head', (back + throat) / 2, Vector((-line.z, 0, line.x)), lambda c: True, spec.get('plug', True),
                   always=lambda c: c.x < back.x - spec.get('behind', 99) * animal.tenth)
    if 'wing_cut' in spec:
        for index, side in enumerate((1, -1)):
            reach = spec['wing_cut'] * animal.tenth
            animal.cut(f'Wing{index}', Vector((0, side * reach, 0)), Vector((0, side, 0)), lambda c, s=side: c.y * s > 0, ball=False)
    objects = [animal.build(part) for part in animal.names]
    if 'wing_cut' in spec:
        mirror_wing(animal, objects)
    if 'wings' in spec:
        objects += borrow_wings(animal, painted, out)

    animal.image.filepath_raw = os.path.join(out, f'T_{name}.png')
    animal.image.file_format = 'PNG'
    animal.image.save()
    report = {}
    for obj in objects:
        part = obj.name.split('_')[-1].split('.')[0]
        joint = animal.joints[part]
        report[part] = dict(joint=[round(joint.x, 2), round(-joint.y, 2), round(joint.z, 2)], triangles=len(obj.data.polygons),
                            low=[round(min(v.co[i] for v in obj.data.vertices), 1) for i in range(3)],
                            high=[round(max(v.co[i] for v in obj.data.vertices), 1) for i in range(3)])
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(filepath=os.path.join(out, f'SM_{name}_{part}.fbx'), use_selection=True, object_types={'MESH'},
                                 apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
                                 mesh_smooth_type='OFF', path_mode='STRIP', embed_textures=False)
    for obj in list(bpy.data.objects):
        if obj not in objects:
            bpy.data.objects.remove(obj)
    for obj in objects:
        joint = animal.joints[obj.name.split('_')[-1].split('.')[0]]
        obj['joint'] = list(joint)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, f'{name}_parts.blend'))
    return report


def main():
    painted, out, *names = sys.argv[sys.argv.index('--') + 1:]
    painted, out = os.path.abspath(painted), os.path.abspath(out)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, 'animals.json')
    reports = {}
    if os.path.exists(path):
        with open(path) as file:
            reports = json.load(file)
    # The flying bird first: the ducks borrow its wings.
    for name in sorted(names or MODELS, key=lambda n: n != 'SongbirdFlying'):
        reports[name] = process(name, painted, out)
        print('[cut] done', name, {p: r['triangles'] for p, r in reports[name].items()})
    with open(path, 'w') as file:
        json.dump(reports, file, indent=1)


main()
