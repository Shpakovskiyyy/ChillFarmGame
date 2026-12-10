"""Pose and reduce the selected Hunyuan hand in cross-palm / length / palmar coordinates."""

from math import radians
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform
import numpy as np

ROOT = Path(__file__).resolve().parent
SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/hand_b_12345_shape.glb")
MASTER = ROOT / "out" / "Hand_B.blend"
PALM_JOIN = 4.19
ORIGIN = np.array((-0.053, -0.675, -0.005))
SCALE = np.array((10.45, 12.30, 12.30))

# Measured centre lines, in the unposed GLB. The sweep of each digit begins
# inside the web and increases toward the tip. Cross-sections rotate in place.
DIGITS = {
    "pinky": ((-0.60, 0.175, 0.0), (-0.829, 0.345, -0.002), -10, 25, 0.16),
    "ring": ((-0.346, 0.255, -0.005), (-0.546, 0.729, -0.004), -12, 21, 0.23),
    "middle": ((-0.076, 0.245, -0.002), (-0.076, 0.871, -0.002), 0, 17, 0.25),
    "index": ((0.212, 0.235, 0.0), (0.413, 0.727, 0.003), 12, 15, 0.23),
    "thumb": ((0.38, -0.216, 0.004), (0.770, 0.078, 0.012), 12, 20, 0.24),
}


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


def pose(points):
    distances = []
    offsets = []
    for start, end, yaw, curl, travel in DIGITS.values():
        start, end = np.array(start), np.array(end)
        axis = end - start
        t = np.clip((points - start) @ axis / (axis @ axis), 0, 1.25)
        distances.append(np.sum((points - start - t[:, None] * axis) ** 2, axis=1))
        offsets.append(arc_bend(points, start, end, yaw, curl, travel))
    distances = np.stack(distances, axis=1)
    weights = np.exp(-(distances - distances.min(axis=1, keepdims=True)) / 0.0065)
    weights /= weights.sum(axis=1, keepdims=True)
    return points + np.sum(np.stack(offsets, axis=1) * weights[..., None], axis=1)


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


def prepare():
    from shutil import copyfile

    bpy.ops.wm.read_factory_settings(use_empty=True)
    MASTER.parent.mkdir(exist_ok=True)
    staged = MASTER.with_name(SOURCE.name)
    copyfile(SOURCE, staged)
    try:
        bpy.ops.import_scene.gltf(filepath=str(staged))
    finally:
        staged.unlink()
    obj, = [item for item in bpy.context.selected_objects if item.type == "MESH"]
    obj.name = "Hand B"
    mesh = obj.data
    matrix = obj.matrix_world.copy()
    raw = np.array([tuple(matrix @ v.co) for v in mesh.vertices])
    points = raw[:, (0, 2, 1)] * (1, 1, -1)
    points = cartesian(pose(smooth_surface(points, mesh)))
    obj.matrix_world = Matrix.Identity(4)
    mesh.vertices.foreach_set("co", points.ravel())
    mesh.update()
    triangles = [tuple(f.vertices) for f in mesh.polygons]
    assert len(triangles) == 40000
    positions = [Vector(p) for p in points]
    normals = [v.vector.copy() for v in mesh.vertex_normals]
    tree = BVHTree.FromPolygons(positions, triangles, all_triangles=True)

    bpy.context.view_layer.objects.active = obj
    modifier = obj.modifiers.new("Reduce posed Hunyuan surface", "DECIMATE")
    modifier.ratio = 2600 / len(triangles)
    modifier.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    mesh = obj.data
    transferred = mesh.attributes.new("source_normal", "FLOAT_VECTOR", "POINT")
    for v in mesh.vertices:
        point, _, index, _ = tree.find_nearest(v.co)
        a, b, c = triangles[index]
        transferred.data[v.index].vector = barycentric_transform(
            point, positions[a], positions[b], positions[c], normals[a], normals[b], normals[c]).normalized()
    for face in mesh.polygons:
        face.use_smooth = True
    mesh.normals_split_custom_set_from_vertices([v.vector for v in transferred.data])
    mesh.materials.clear()
    material = bpy.data.materials.new("Hand B clay")
    material.diffuse_color = (0.64, 0.35, 0.17, 1.0)
    mesh.materials.append(material)
    obj.matrix_world = Matrix.Rotation(radians(90), 4, "X")
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(MASTER))
    print(f"Hand B: {len(triangles)} -> {len(mesh.polygons)} triangles")
    return obj


def render_master(obj):
    scene = bpy.context.scene
    bpy.ops.object.camera_add()
    camera = bpy.context.object
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 27.5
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
    points = np.array([tuple(obj.matrix_world @ v.co) for v in obj.data.vertices])
    focus = Vector((points.min(0) + points.max(0)) / 2)
    out = ROOT / "renders"
    out.mkdir(exist_ok=True)
    orientation = obj.matrix_world.to_3x3()
    up = orientation @ Vector((0, 1, 0))
    for label, direction in (("front", (0, 0, 1)), ("back", (0, 0, -1)),
                             ("thumb", (1, 0.11, 0.32)), ("quarter", (-0.65, 0.10, 0.80))):
        view = (orientation @ Vector(direction)).normalized()
        right = up.cross(view).normalized()
        camera.matrix_world = Matrix((right, view.cross(right), view)).transposed().to_4x4()
        camera.location = focus + 75 * view
        scene.render.filepath = str(out / f"Hand_B_{label}.png")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    render_master(prepare())
