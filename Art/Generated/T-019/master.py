"""Prepare the selected slim hand and exercise its fifteen-bone rig in Blender."""

from math import radians
from pathlib import Path
from shutil import copyfile
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/hand_a_12345_shape.glb")
MASTER = ROOT / "out" / "Hand_A.blend"
ORIGIN = np.array((-0.035, -0.75, 0.006))
SCALE = 11.6
PALM_JOIN = 4.10

# MCP, PIP, DIP and distal centre measured on sections of the unposed GLB.
# The thumb chain starts on the thenar pad.
DIGITS = {
    "pinky": (((-.422, .040, .000), (-.562, .245, -.004), (-.669, .389, -.003), (-.748, .476, .001)), -13, 22, .21),
    "ring": (((-.237, .178, -.001), (-.327, .433, -.001), (-.416, .646, -.001), (-.481, .838, .002)), -6, 17, .24),
    "middle": (((-.014, .228, -.001), (-.017, .525, -.002), (-.025, .753, -.002), (-.027, .979, .001)), 0, 15, .26),
    "index": (((.217, .179, .002), (.328, .447, .001), (.411, .654, .001), (.474, .841, .003)), 7, 13, .24),
    "thumb": (((.231, -.403, .021), (.438, -.238, .030), (.621, -.082, .017), (.798, .021, .015)), -5, 25, .26),
}
SKIN_CLAY = (0.50, 0.295, 0.185, 1)



def smoothstep(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def cartesian(point):
    return (np.asarray(point) - ORIGIN) * SCALE


def arc_bend(points, start, end, yaw, curl, travel):
    start, end = np.array(start), np.array(end)
    axis = end - start
    axis /= np.linalg.norm(axis)
    lateral = np.array((-axis[1], axis[0], 0.0))
    lateral /= np.linalg.norm(lateral)
    toward = np.cross(axis, lateral)
    turn = lateral * radians(yaw) + toward * radians(curl)
    angle = np.linalg.norm(turn)
    direction = turn / angle
    rel = points - start
    s = rel @ axis
    # Integrate curvature that rises smoothly from zero at the web. The
    # centreline keeps its length and each cross-section keeps its thickness.
    onset = 0.055

    def turn_at(t):
        return angle * smoothstep((t - onset) / travel)

    bend = turn_at(s)
    end_s = np.maximum(np.minimum(s, onset + travel) - onset, 0.0)
    centre = s[:, None] * axis
    for i in range(12):
        at = onset + end_s * ((i + 0.5) / 12)
        a = turn_at(at)
        centre += (end_s / 12)[:, None] * (
            (np.cos(a) - 1)[:, None] * axis + np.sin(a)[:, None] * direction)
    extra = np.maximum(s - onset - travel, 0.0)
    centre += extra[:, None] * (
        (np.cos(bend) - 1)[:, None] * axis + np.sin(bend)[:, None] * direction)
    transverse = rel @ direction
    offset = transverse[:, None] * (
        (np.cos(bend) - 1)[:, None] * direction - np.sin(bend)[:, None] * axis)
    return centre - s[:, None] * axis + offset


def smooth_surface(points, mesh):
    edges = np.empty(2 * len(mesh.edges), np.int32)
    mesh.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1, 2)
    a, b = np.concatenate((edges, edges[:, ::-1])).T
    count = np.bincount(a)[:, None]
    for strength in (0.48, -0.46) * 7:
        average = np.stack([np.bincount(a, weights=axis[b]) for axis in points.T], axis=1) / count
        points += strength * (average - points)
    return points


def line_distance(points, start, end):
    axis = end - start
    t = np.clip((points - start) @ axis / (axis @ axis), 0, 1)
    return np.sum((points - start - t[:, None] * axis) ** 2, axis=1)


def pose(points):
    distances, offsets = [], []
    for joints, yaw, curl, travel in DIGITS.values():
        start, end = np.array(joints)[[0, -1]]
        distances.append(line_distance(points, start, end))
        offsets.append(arc_bend(points, start, end, yaw, curl, travel))
    distances = np.stack(distances, axis=1)
    weights = np.exp(-(distances - distances.min(axis=1, keepdims=True)) / .0042)
    weights /= weights.sum(axis=1, keepdims=True)
    return points + np.sum(np.stack(offsets, axis=1) * weights[..., None], axis=1)


def joint_points(name):
    joints, yaw, curl, travel = DIGITS[name]
    points = np.array(joints)
    return cartesian(points + arc_bend(points, points[0], points[-1], yaw, curl, travel))


def bone_name(digit, section, side):
    return f"{digit}_{section:02d}_{side}"


def finger_weights(points, edges=()):
    """Use one finger chain per vertex, with short crossfades at its joints."""
    sections = {digit: joint_points(digit) for digit in DIGITS}
    distances = []
    for joints in sections.values():
        distances.append(np.min([line_distance(points, a, b) for a, b in zip(joints, joints[1:])], axis=0))
    distances = np.array(distances).T
    owner = distances.argmin(axis=1)
    weights = np.zeros((len(points), 4))
    weights[:, 0] = 1.0
    for number, (digit, joints) in enumerate(sections.items()):
        indices = np.flatnonzero(owner == number)
        if not len(indices):
            continue
        coords = points[indices]
        directions = np.diff(joints, axis=0)
        directions /= np.linalg.norm(directions, axis=1, keepdims=True)
        directions = np.vstack((directions[0], directions[:2] + directions[1:]))
        directions /= np.linalg.norm(directions, axis=1, keepdims=True)
        signed = np.einsum("ijk,jk->ij", coords[:, None] - joints[:3], directions)
        # Web vertices remain attached to the palm. Free finger pads have
        # rigid distal weights so they keep their rounded silhouette.
        base_ramp = (-1.65, 1.75) if digit != "thumb" else (.1, 4.5)
        base = smoothstep((signed[:, 0] - base_ramp[0]) / (base_ramp[1] - base_ramp[0]))
        if digit != "thumb":
            second = np.partition(distances[indices], 1, axis=1)[:, 1]
            separation = np.sqrt(second) - np.sqrt(distances[indices, number])
            base *= 1 - (1 - smoothstep((signed[:, 0] - .2) / 2.0)) * (1 - smoothstep(separation / .8))
        else:
            lateral = np.sqrt(distances[indices, number])
            base *= 1 - (1 - smoothstep((signed[:, 0] - 1.0) / 3.2)) * smoothstep((lateral - 1.6) / 1.85)
        prox = smoothstep((signed[:, 1] + 1.32) / 2.64)
        distal = smoothstep((signed[:, 2] + 1.05) / 2.10)
        values = np.column_stack((1 - base, base * (1 - prox), base * prox * (1 - distal), base * prox * distal))
        weights[indices] = values
    if len(edges):
        edges = np.asarray(edges)
        adjacency = np.concatenate((edges, edges[:, ::-1])).T
        a, b = adjacency
        degree = np.bincount(a, minlength=len(points))
        same_digit = owner[a] == owner[b]
        for _ in range(4):
            adjacent = weights[b, 1:] * same_digit[:, None]
            average = np.column_stack([np.bincount(a, channel, minlength=len(points))
                                       for channel in adjacent.T]) / np.maximum(degree[:, None], 1)
            weights[:, 1:] = .57 * weights[:, 1:] + .43 * average
        weights[:, 0] = 1 - weights[:, 1:].sum(axis=1)
    weights[weights < 1e-5] = 0
    weights /= weights.sum(axis=1, keepdims=True)
    names = list(DIGITS)
    return [{((names[digit], slot) if slot else None): float(weight)
             for slot, weight in enumerate(row) if weight} for digit, row in zip(owner, weights)]


def add_finger_bones(arm, frames):
    """Install consistent world-space rolls while leaving the source rig intact."""
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    for side, frame in frames.items():
        arm_space = arm.matrix_world.inverted()
        parent_bone = arm.data.edit_bones[f"hand_{side}"]
        for digit in DIGITS:
            joints = [arm_space @ frame.world_point(*point) for point in joint_points(digit)]
            parent = parent_bone
            palmar = arm_space.to_3x3() @ frame.world_front
            for index in range(3):
                bone = arm.data.edit_bones.new(bone_name(digit, index + 1, side))
                bone.head, bone.tail = joints[index:index + 2]
                bone.align_roll(palmar)
                bone.parent = parent
                bone.use_connect = index > 0
                parent = bone
    bpy.ops.object.mode_set(mode="OBJECT")


def create_master_rig(obj):
    from types import SimpleNamespace

    arm = bpy.data.objects.new("Hand A rig", bpy.data.armatures.new("Hand A rig"))
    bpy.context.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    bone = arm.data.edit_bones.new("hand_l")
    bone.head, bone.tail = (0, 0, 0), (0, 7, 0)
    bpy.ops.object.mode_set(mode="OBJECT")
    add_finger_bones(arm, {"l": SimpleNamespace(world_point=lambda *p: Vector(p),
                                                world_front=Vector((0, 0, 1)))})
    modifier = obj.modifiers.new("Hand A fingers", "ARMATURE")
    modifier.object = arm
    modifier.use_deform_preserve_volume = True
    points = np.array([tuple(v.co) for v in obj.data.vertices])
    edges = [tuple(e.vertices) for e in obj.data.edges]
    for v, weights in zip(obj.data.vertices, finger_weights(points, edges)):
        for key, weight in weights.items():
            name = bone_name(*key, "l") if key else "hand_l"
            group = obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name)
            group.add([v.index], weight, "REPLACE")
    return arm


def simplify_boundary(bm, ring, minimum):
    """Collapse very short cut edges without propagating edits up the mesh."""
    vertices = set(ring)
    deform = bm.verts.layers.deform.active
    while True:
        candidates = [e for v in vertices if v.is_valid for e in v.link_edges
                      if e.is_boundary and all(w in vertices for w in e.verts) and e.calc_length() < minimum]
        if not candidates:
            break
        edge = min(candidates, key=lambda e: (e.calc_length(), tuple((e.verts[0].co + e.verts[1].co) * .5)))
        a, b = tuple(edge.verts)
        if deform:
            groups = {g for v in (a, b) for g in v[deform].keys()}
            weights = {g: .5 * (a[deform].get(g, 0.) + b[deform].get(g, 0.)) for g in groups}
        bmesh.ops.collapse(bm, edges=[edge], uvs=True)
        if deform:
            survivor = a if a.is_valid else b
            target = survivor[deform]
            for group in list(target.keys()):
                del target[group]
            top = sorted(weights, key=weights.get, reverse=True)[:4]
            total = sum(weights[g] for g in top)
            for group in top:
                target[group] = weights[group] / total
    return [e for e in bm.edges if e.is_boundary and all(v in vertices for v in e.verts)]


def altitude(coords):
    a, b, c = coords
    edges = (b - a, c - a, c - b)
    return edges[0].cross(edges[1]).length / max(edge.length for edge in edges)


def improve_master_triangles(bm, minimum, tree):
    """Repair slivers introduced by the reduction or the palm cut."""
    for _ in range(8):
        thin = [face for face in bm.faces if altitude([v.co for v in face.verts]) < minimum]
        if not thin:
            return
        for face in thin:
            if not face.is_valid:
                continue
            original_alt = altitude([v.co for v in face.verts])
            if original_alt >= minimum:
                continue
            best_edge = None
            best_alt = original_alt + 1e-5
            for edge in face.edges:
                if not edge.is_manifold:
                    continue
                other = next(f for f in edge.link_faces if f != face)
                a, b = tuple(edge.verts)
                c = next(v for v in face.verts if v not in (a, b))
                d = next(v for v in other.verts if v not in (a, b))
                if c == d or bm.edges.get((c, d)):
                    continue
                n = face.normal + other.normal
                if n.length_squared < 1:
                    continue
                n.normalize()
                new = ((d.co - c.co).cross(a.co - c.co), (c.co - d.co).cross(b.co - d.co))
                if any(cross.length_squared < 1e-10 for cross in new) or new[0].dot(new[1]) <= 0:
                    continue
                if any(abs(cross.normalized().dot(n)) < .83 for cross in new):
                    continue
                quality = min(altitude((c.co, d.co, a.co)), altitude((d.co, c.co, b.co)))
                if quality > max(best_alt, min(original_alt, altitude([v.co for v in other.verts]))):
                    best_edge, best_alt = edge, quality
            if best_edge is not None:
                bmesh.utils.edge_rotate(best_edge, False)
                continue
            edge = min(face.edges, key=lambda e: e.calc_length())
            a, b = tuple(edge.verts)
            neighbours_a = {other.other_vert(a) for other in a.link_edges}
            neighbours_b = {other.other_vert(b) for other in b.link_edges}
            if (edge.calc_length() <= .15 and edge.is_manifold and not (a.is_boundary and b.is_boundary)
                    and len(neighbours_a & neighbours_b) == 2):
                point = a.co.copy() if a.is_boundary else b.co.copy() if b.is_boundary else (a.co + b.co) * .5
                bmesh.ops.pointmerge(bm, verts=[a, b], merge_co=point)
                continue
            for v in face.verts:
                if v.is_boundary:
                    continue
                a, b = (w.co for w in face.verts if w != v)
                axis = (b - a).normalized()
                off = v.co - a
                away = off - axis * off.dot(axis)
                if away.length < 1e-6:
                    continue
                old = v.co.copy()
                before = [f.normal.copy() for f in v.link_faces]
                v.co = tree.find_nearest(old + away.normalized() * min(.1, minimum - original_alt + .025))[0]
                now = [altitude([w.co for w in f.verts]) for f in v.link_faces]
                for f in v.link_faces:
                    f.normal_update()
                if min(now) > original_alt and all(f.normal.dot(n) > .6 for f, n in zip(v.link_faces, before)):
                    break
                v.co = old
                for f in v.link_faces:
                    f.normal_update()
        bm.normal_update()


def trim_stub(mesh, tree):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.bisect_plane(
        bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
        dist=1e-6, plane_co=(0, PALM_JOIN, 0), plane_no=(0, 1, 0), clear_inner=True,
    )
    border = [e for e in bm.edges if e.is_boundary]
    border = simplify_boundary(bm, {v for e in border for v in e.verts}, .14)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) != 3])
    bm.normal_update()
    improve_master_triangles(bm, .085, tree)
    border = [e for e in bm.edges if e.is_boundary]
    cap = bmesh.ops.holes_fill(bm, edges=border, sides=0)["faces"]
    for face in cap:
        face.material_index = 1
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) != 3])
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges)
    bm.to_mesh(mesh)
    bm.free()


def prepare():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MASTER.parent.mkdir(exist_ok=True)
    staged = MASTER.with_name(SOURCE.name)
    copyfile(SOURCE, staged)
    try:
        bpy.ops.import_scene.gltf(filepath=str(staged))
    finally:
        staged.unlink()
    obj, = [item for item in bpy.context.selected_objects if item.type == "MESH"]
    obj.name = "Hand A"
    obj.data.name = "Hand A surface"
    mesh = obj.data
    matrix = obj.matrix_world.copy()
    raw = np.array([tuple(matrix @ v.co) for v in mesh.vertices])[:, (0, 2, 1)] * (1, 1, -1)
    material = bpy.data.materials.new("Hand A clay")
    material.diffuse_color = SKIN_CLAY
    mesh.materials.clear()
    mesh.materials.append(material)
    mesh.materials.append(material)
    obj.matrix_world = Matrix.Identity(4)
    reference = bpy.data.objects.new("Source A", mesh.copy())
    bpy.context.collection.objects.link(reference)
    reference.data.vertices.foreach_set("co", cartesian(raw).ravel())
    reference.data.update()
    for face in reference.data.polygons:
        face.use_smooth = True
    points = cartesian(pose(smooth_surface(raw.copy(), mesh)))
    mesh.vertices.foreach_set("co", points.ravel())
    mesh.update()
    triangles = [tuple(f.vertices) for f in mesh.polygons]
    assert len(triangles) == 40000
    positions = [Vector(p) for p in points]
    normals = [v.vector.copy() for v in mesh.vertex_normals]
    tree = BVHTree.FromPolygons(positions, triangles, all_triangles=True)

    bpy.context.view_layer.objects.active = obj
    mesh.remesh_voxel_size = .25
    bpy.ops.object.voxel_remesh()
    mesh = obj.data
    remeshed = smooth_surface(np.array([tuple(v.co) for v in mesh.vertices]), mesh)
    for index, point in enumerate(remeshed):
        remeshed[index] = tree.find_nearest(Vector(point))[0]
    mesh.vertices.foreach_set("co", remeshed.ravel())
    mesh.update()
    mesh.materials.clear()
    mesh.materials.append(material)
    mesh.materials.append(material)
    mesh.calc_loop_triangles()
    modifier = obj.modifiers.new("Reduce posed Hunyuan surface", "DECIMATE")
    modifier.ratio = min(.999, 3400 / len(mesh.loop_triangles))
    modifier.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    mesh = obj.data
    trim_stub(mesh, tree)
    transferred = mesh.attributes.new("source_normal", "FLOAT_VECTOR", "POINT")
    for v in mesh.vertices:
        point, _, index, _ = tree.find_nearest(v.co)
        a, b, c = triangles[index]
        # Degenerate source faces are excluded by the BVH.
        transferred.data[v.index].vector = barycentric_transform(
            point, positions[a], positions[b], positions[c], normals[a], normals[b], normals[c]).normalized()
    for face in mesh.polygons:
        face.use_smooth = face.material_index == 0
    arm = create_master_rig(obj)
    reference.hide_render = True
    reference.hide_set(True)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(MASTER))
    print(f"Hand A: {len(triangles)} source triangles, {len(mesh.polygons)} reduced and capped", flush=True)
    return obj, arm, reference


def pose_master(arm, active):
    for digit in DIGITS:
        for i, angle in enumerate((48, 60, 38), 1):
            bone = arm.pose.bones[bone_name(digit, i, "l")]
            if digit == "thumb":
                angle = (24, 35, 31)[i - 1]
            bone.rotation_mode = "XYZ"
            bone.rotation_euler.x = radians(angle if digit in active else 0)


def render_master(obj, arm, reference):
    scene = bpy.context.scene
    bpy.ops.object.camera_add()
    camera = bpy.context.object
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 26
    scene.camera = camera
    scene.render.engine = "BLENDER_WORKBENCH"
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.studio_light = "paint.sl"
    shading.color_type = "MATERIAL"
    shading.show_shadows = False
    shading.show_specular_highlight = False
    scene.display.render_aa = "16"
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 760
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    out = ROOT / "renders"
    out.mkdir(exist_ok=True)

    def render(label, direction, focus):
        view = Vector(direction).normalized()
        right = Vector((0, 1, 0)).cross(view).normalized()
        camera.matrix_world = Matrix((right, view.cross(right), view)).transposed().to_4x4()
        camera.location = Vector(focus) + 60 * view
        scene.render.filepath = str(out / f"Hand_A_{label}.png")
        bpy.ops.render.render(write_still=True)

    obj.hide_render = True
    reference.hide_render = False
    render("source", (0, 0, 1), (0, 8.5, 1))
    obj.hide_render = False
    reference.hide_render = True
    render("rest", (0, 0, 1), (0, 8.5, 1))
    render("rest_side", (1, .10, .16), (0, 8.5, 1))
    pose_master(arm, DIGITS)
    render("fist", (-.52, -.34, .78), (0, 7, 2.2))
    for digit in DIGITS:
        pose_master(arm, (digit,))
        render(digit, (-.55, .27, .79), (0, 8, 2.2))


if __name__ == "__main__":
    render_master(*prepare())
