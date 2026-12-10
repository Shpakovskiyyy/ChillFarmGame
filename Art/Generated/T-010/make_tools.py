import argparse
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

SOURCE = Path('W:/Dev/Hunyuan3D-2/outputs')
CONCEPTS = Path(__file__).resolve().parents[1] / 'T-004'
FARMER = SOURCE / 'ue/YoungFarmer/YoungFarmer.blend'
# id, FBX stem, length, length axis, grip height, second grip, back carry, ceiling
TOOLS = (
    ('fishing_rod', 'FishingRod', 150, 2, 22, 40, 48, 3000),
    ('axe', 'Axe', 65, 2, 12, 20, 24, 3000),
    ('hoe', 'Hoe', 105, 2, 20, 33, 38, 3000),
    ('pickaxe', 'Pickaxe', 75, 2, 14, 24, 28, 3000),
    ('watering_can', 'WateringCan', 40, 2, None, None, None, 4000),
    ('harvest_basket', 'HarvestBasket', 40, 1, None, None, None, 6000),
    ('seed_bag', 'SeedBag', 22, 1, None, None, None, 3000),
)
TURNS = {'fishing_rod': -90, 'axe': 90, 'hoe': 0, 'pickaxe': 90}
SEED_YAW = 17
PLACEMENT_ROTATIONS = {
    ('seed_bag', 'hand_l_tool'): (90, 0, 0),
    ('seed_bag', 'hip_l_tool'): (180, 0, 0),
}
HANGING = {
    # Columns are imported X, Y, Z expressed in tool space.
    'watering_can': ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
    'harvest_basket': ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
    'seed_bag': ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
}
LUMA = np.array((0.2126, 0.7152, 0.0722))
WORLD = Vector((0, 0, 1))
VIEW_AXES = {
    'fishing_rod': ((-1, 0, 0), (0, -1, 0)),
    'axe': ((1, 0, 0), (0, -1, 0)),
    'hoe': ((1, 0, 0), (0, -1, 0)),
    'pickaxe': ((1, 0, 0), (0, -1, 0)),
    'watering_can': ((1, 0, 0), (0, 0, -1)),
    'harvest_basket': ((-1, 0, 0), (0, 0, 1)),
    'seed_bag': ((-1, 0, 0), (0, -1, 0)),
}


def activate(obj):
    for selected in bpy.context.selected_objects:
        selected.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def limits(coords):
    return coords.min(axis=0), coords.max(axis=0)


def vertices(mesh):
    coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get('co', coords)
    return coords.reshape(-1, 3).astype(float)


def clean(obj):
    mesh = obj.data
    coords = vertices(mesh)
    span = float(np.ptp(coords, axis=0).max())
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=span * 1e-6)
    bmesh.ops.dissolve_degenerate(bm, edges=list(bm.edges), dist=span * 1e-7)
    unvisited = set(bm.verts)
    specks = []
    while unvisited:
        stack = [unvisited.pop()]
        component = []
        while stack:
            vert = stack.pop()
            component.append(vert)
            for edge in vert.link_edges:
                neighbor = edge.other_vert(vert)
                if neighbor in unvisited:
                    unvisited.remove(neighbor)
                    stack.append(neighbor)
        if not any(v.link_faces for v in component) or (
            len(component) < 70
            and max(max(v.co[i] for v in component) - min(v.co[i] for v in component)
                    for i in range(3)) < span * .013
        ):
            specks.extend(component)
    bmesh.ops.delete(bm, geom=specks, context='VERTS')
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    return len(specks)


def sections(coords, faces, axis, level):
    """Return each connected cross-section as an array of edge intersections."""
    triangles = coords[faces]
    ds = triangles[:, :, axis] - level
    crossing = triangles[(ds.min(axis=1) < 0) & (ds.max(axis=1) >= 0)]
    points = {}
    neighbors = {}
    for tri in crossing:
        segment = []
        for a, b in ((tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0])):
            if (a[axis] < level) == (b[axis] < level):
                continue
            p = a + (b - a) * ((level - a[axis]) / (b[axis] - a[axis]))
            key = tuple(p.round(7))
            points[key] = p
            neighbors.setdefault(key, set())
            segment.append(key)
        if len(segment) == 2:
            a, b = segment
            neighbors[a].add(b)
            neighbors[b].add(a)
    groups = []
    while neighbors:
        stack = [next(iter(neighbors))]
        group = []
        while stack:
            key = stack.pop()
            if key in neighbors:
                group.append(points[key])
                stack.extend(neighbors.pop(key))
        if len(group) >= 4:
            groups.append(np.array(group))
    return groups


def center_of(section):
    lo, hi = limits(section)
    return (lo + hi) / 2


def shaft_section(coords, faces, z):
    groups = sections(coords, faces, 2, z)
    if not groups:
        raise ValueError(f'No shaft section at Z={z:.4f}')
    return max(groups, key=len)


def camera_basis(direction, up):
    normal = Vector(direction).normalized()
    right = Vector(up).cross(normal).normalized()
    return Matrix((right, normal.cross(right), normal)).transposed()


def concept_axes(ident, rotation):
    directions = VIEW_AXES[ident]
    if ident == 'seed_bag':
        yaw = Matrix.Rotation(math.radians(SEED_YAW), 3, 'Z')
        directions = tuple(yaw @ Vector(direction) for direction in directions)
    if ident in HANGING:
        up = Euler([math.radians(angle) for angle in rotation]).to_matrix() @ WORLD
    else:
        up = WORLD
    return directions, up


def smoothstep(values):
    t = np.clip(values, 0, 1)
    return t * t * (3 - 2 * t)


def rod_centerline():
    # Centreline stations in centimetres, measured on the oriented GLB
    # between the guide rings. Extend through the rounded end caps.
    stations = np.array([
        (0, 0, -23), (0, 0, 0), (-.2, 0, 35), (-.3, -1.9, 56),
        (-.3, -4.3, 67.25), (-.3, -6.6, 74.75), (-.7, -13.6, 89.75),
        (-1.1, -21.6, 101), (-1.6, -40.5, 116), (-2.2, -59, 124),
        (-2.3, -64, 125.8),
    ], dtype=float)
    tangents = np.gradient(stations[:, :2], stations[:, 2], axis=0)
    curve = []
    for a, b, da, db in zip(stations[:-1], stations[1:], tangents[:-1], tangents[1:]):
        t = np.linspace(0, 1, 21, endpoint=False)[:, None]
        dz = b[2] - a[2]
        xy = ((2*t**3 - 3*t**2 + 1)*a[:2] + (t**3 - 2*t**2 + t)*dz*da
              + (-2*t**3 + 3*t**2)*b[:2] + (t**3 - t**2)*dz*db)
        curve.extend(np.c_[xy, a[2] + t * dz])
    curve.append(stations[-1])
    return np.array(curve)


def rod_radial_offsets(coords, curve):
    nearest = np.full(len(coords), np.inf)
    radial = np.zeros_like(coords)
    for a, b in zip(curve[:-1], curve[1:]):
        segment = b - a
        t = np.clip(((coords - a) @ segment) / (segment @ segment), 0, 1)
        offset = coords - (a + t[:, None] * segment)
        distance = np.einsum('ij,ij->i', offset, offset)
        closer = distance < nearest
        radial[closer] = offset[closer]
        nearest[closer] = distance[closer]
    return radial


def refine_rod_profile(coords, length, grip_height):
    """Refine the draft's radial thinning around the existing curved shaft."""
    curve = rod_centerline()
    radial = rod_radial_offsets(coords, curve)
    z = (coords - radial)[:, 2]
    # Additional radial scale on the previous draft. The local reductions at
    # the guides leave low rounded collars over the tapered shaft.
    stations, factors = np.array([
        (-23, .674), (-21, .674), (-19, .634), (-16, .606),
        (-14, .618), (-13, .635), (-12, .659), (-11, .679),
        (-10, .672), (-8, .676), (0, .694), (8, .717), (14, .737),
        (15, .726), (16, .694), (17, .641), (18, .633), (19, .600),
        (20, .570), (21, .475), (31, .487), (32, .502), (33, .594),
        (42, .566), (43, .549), (44, .496), (44.5, .466), (46, .441),
        (50, .444), (51, .446), (52, .474), (52.5, .510), (54, .555),
        (72, .541), (77, .510), (78, .434), (79, .402), (81, .393),
        (83, .397), (84, .405), (85, .499), (85.5, .519), (87, .518),
        (101, .500), (105, .480), (106, .395), (106.5, .359), (108, .340),
        (109.5, .359), (110, .425), (110.5, .461), (115, .462), (120, .462),
        (121.5, .460), (122, .398), (122.5, .388), (123, .430), (123.5, .445),
        (128, .445),
    ]).T
    interval = np.clip(np.searchsorted(stations, z) - 1, 0, len(stations) - 2)
    blend = smoothstep((z - stations[interval]) / (stations[interval + 1] - stations[interval]))
    factor = factors[interval] + blend * (factors[interval + 1] - factors[interval])
    shaft = coords + (factor - 1)[:, None] * radial

    # The source mesh has a welded reel seat. Keep the disk and crank under
    # one similarity transform and blend only across that existing weld.
    reel_scale = .43
    reel = (coords - (0, -17, 25.3)) * reel_scale + (0, -7.76, 25.3)
    front = -radial[:, 1]
    side = np.maximum(abs(radial[:, 0]) - 2.7, 0)
    weight = (smoothstep((front + side * .65 - 2.65) / 1.65)
              * smoothstep((coords[:, 2] - 8) / 2)
              * smoothstep((42 - coords[:, 2]) / 2))
    coords[:] = shaft + (reel - shaft) * weight[:, None]

    # Restore the specified length and butt-to-grip distance after thinning
    # the end caps. Keep the grip and the reel seat at their existing height.
    axial = coords[:, 2]
    axial += (-grip_height - axial.min()) * smoothstep((-axial - 12) / 8)
    tip_extension = length - grip_height - axial.max()
    axial += tip_extension * smoothstep((axial - 112) / 12)
    return reel_scale, tip_extension


def shaft_radius_adjust(coords, ident, length, grip_height, diameter):
    if ident == 'fishing_rod':
        ratio = 6.5 / diameter
        radial = rod_radial_offsets(coords, rod_centerline())
        # The reel is fused to the GLB shaft. Move the reel and crank as a
        # unit toward the narrower shaft and blend only across their mount.
        height = coords[:, 2] + grip_height
        reel = (smoothstep((-coords[:, 1] - 8) / 5)
                * smoothstep((height - 30) / 2)
                * smoothstep((63 - height) / 2))
        reel_offset = np.array((0, -8, 0))
        radial = radial * (1 - reel[:, None]) + reel_offset * reel[:, None]
        coords += (ratio - 1) * radial
        reel_scale, tip_extension = refine_rod_profile(coords, length, grip_height)
        return {'original_cm': round(diameter, 3), 'radial_factor': round(ratio * .694, 5),
                'reel_uniform_factor': reel_scale, 'tip_z_extension_cm': round(tip_extension, 4)}
    else:
        ratio = 6.0 / diameter
        # Blend into the existing socket at the top of the handle.
        # The radius mask excludes blade tips that descend alongside it.
        start, stop, radius = {
            'axe': (.674, .710, 5.0),
            'hoe': (.782, .809, 9.0),
            'pickaxe': (.752, .784, 6.0),
        }[ident]
        height = (coords[:, 2] + grip_height) / length
        weight = (1 - smoothstep((height - start) / (stop - start)))
        weight *= 1 - smoothstep((np.linalg.norm(coords[:, :2], axis=1) - radius) / 2)
        coords[:, :2] *= (1 + (ratio - 1) * weight)[:, None]
    return {'original_cm': round(diameter, 3), 'radial_factor': round(ratio, 5)}


def orient(obj, ident, length, axis, grip_height):
    mesh = obj.data
    coords = vertices(mesh)
    faces = np.array([tuple(p.vertices) for p in mesh.polygons])
    lo, hi = limits(coords)
    if grip_height is not None:
        # Fit the near-straight lower shaft without fitting the reel or curved tip.
        band = (.085, .20) if ident == 'fishing_rod' else (.30, .58)
        heights = np.linspace(*(lo[2] + np.array(band) * (hi[2] - lo[2])), 9)
        centers = np.array([center_of(shaft_section(coords, faces, z)) for z in heights])
        slope = np.linalg.lstsq(np.c_[heights, np.ones(len(heights))], centers[:, :2], rcond=None)[0][0]
        upright = Vector((*slope, 1)).rotation_difference(WORLD).to_matrix()
        rotation = Matrix.Rotation(math.radians(TURNS[ident]), 3, 'Z') @ upright
    else:
        rotation = Matrix(HANGING[ident]).transposed()
        if ident == 'seed_bag':
            # Keep the loop vertical and give the tapered pouch hip clearance.
            rotation = Matrix.Rotation(math.radians(SEED_YAW), 3, 'Z') @ rotation
    handle_center = None
    if ident == 'watering_can':
        # Fit the near-horizontal upper run of the outer loop, next to the
        # concept grip. Its tangent can align with Z while the spout faces +Z.
        stations = lo[0] + np.array((.87, .88, .89)) * (hi[0] - lo[0])
        centers = [center_of(max(sections(coords, faces, 0, x), key=lambda s: center_of(s)[2]))
                   for x in stations]
        tangent = rotation @ Vector(centers[0] - centers[-1])
        angle = math.atan2(tangent.y, tangent.z)
        rotation = Matrix.Rotation(angle, 3, 'X') @ rotation
        handle_center = np.asarray(rotation) @ centers[1]

    coords = coords @ np.asarray(rotation).T
    lo, hi = limits(coords)
    center = (lo + hi) / 2
    scale = length / (hi[axis] - lo[axis])
    coords = (coords - center) * scale
    lo, hi = limits(coords)
    if grip_height is not None:
        z = lo[2] + grip_height
        section = shaft_section(coords, faces, z)
    elif ident == 'watering_can':
        expected = (handle_center - center) * scale
        groups = sections(coords, faces, 2, expected[2])
        section = min(groups, key=lambda group: np.linalg.norm(center_of(group) - expected))
    elif ident == 'harvest_basket':
        # The intersection across the crown contains the handle and basket wall.
        groups = sections(coords, faces, 2, 0)
        section = max(groups, key=lambda group: center_of(group)[1])
    else:
        level = lo[2] + .31 * (hi[2] - lo[2])
        groups = sections(coords, faces, 2, level)
        section = max(groups, key=lambda group: center_of(group)[1])

    grip = center_of(section)
    widths = np.ptp(section[:, :2], axis=0)
    diameter = math.sqrt(float(np.prod(widths)))
    coords -= grip
    grip_adjust = None
    if grip_height is not None:
        grip_adjust = shaft_radius_adjust(coords, ident, length, grip_height, diameter)
    mesh.vertices.foreach_set('co', coords.ravel().astype(np.float32))
    mesh.update()
    return [round(math.degrees(angle), 4) for angle in rotation.to_euler()], grip.tolist(), grip_adjust


def boundary(mesh):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=.0001)
    edges = [edge for edge in bm.edges if edge.is_boundary]
    graph = {}
    for edge in edges:
        a, b = edge.verts
        graph.setdefault(a, set()).add(b)
        graph.setdefault(b, set()).add(a)
    components = 0
    while graph:
        components += 1
        stack = [next(iter(graph))]
        while stack:
            stack.extend(graph.pop(stack.pop(), ()))
    count = len(edges)
    bm.free()
    return {'edges': count, 'components': components}


def reduce(obj, ceiling):
    source = len(obj.data.polygons)
    before = boundary(obj.data)
    activate(obj)
    if source > ceiling:
        decimate = obj.modifiers.new('Preserve textured silhouette', 'DECIMATE')
        decimate.ratio = (ceiling - 2) / source
        decimate.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=decimate.name)
    after = boundary(obj.data)
    if after['edges'] > before['edges'] or after['components'] > before['components']:
        raise ValueError(f'Decimation opened boundaries: {before} -> {after}')
    return source, before, after


def silhouette_masks(obj, directions, up, viewports=None):
    coords = vertices(obj.data)
    faces = [tuple(face.vertices) for face in obj.data.polygons]
    tree = BVHTree.FromPolygons(coords, faces, all_triangles=True)
    masks = []
    bounds = []
    for i, direction in enumerate(directions):
        basis = np.asarray(camera_basis(direction, up))
        lo, hi = limits(coords @ basis) if viewports is None else viewports[i]
        bounds.append((lo, hi))
        ray = -Vector(direction).normalized()
        mask = []
        for u in np.linspace(lo[0], hi[0], 95):
            for v in np.linspace(lo[1], hi[1], 95):
                origin = Vector(basis @ np.array((u, v, hi[2] + 1)))
                mask.append(tree.ray_cast(origin, ray)[0] is not None)
        masks.append(mask)
    return np.array(masks), bounds


def pixels(image):
    w, h = image.size
    data = np.empty(w * h * 4, dtype=np.float32)
    image.pixels.foreach_get(data)
    return data.reshape(h, w, 4)


def front_texture_samples(obj, data):
    mesh = obj.data
    coords = [vert.co.copy() for vert in mesh.vertices]
    faces = [tuple(face.vertices) for face in mesh.polygons]
    tree = BVHTree.FromPolygons(coords, faces, all_triangles=True)
    lo, hi = limits(np.array(coords))
    uv_layer = mesh.uv_layers.active.data
    colors = []
    h, w = data.shape[:2]
    for x in np.linspace(lo[0], hi[0], 95):
        for z in np.linspace(lo[2], hi[2], 120):
            p, _, index, _ = tree.ray_cast(Vector((x, lo[1] - 1, z)), Vector((0, 1, 0)))
            if p is None:
                continue
            uv = [uv_layer[i].uv.to_3d() for i in mesh.polygons[index].loop_indices]
            t = barycentric_transform(p, *(coords[i] for i in faces[index]), *uv)
            colors.append(data[int(t.y % 1 * h), int(t.x % 1 * w), :3])
    return np.array(colors)


def adjust_texture(obj, ident, out):
    material = obj.data.materials[0]
    nodes = material.node_tree.nodes
    surface = next(n for n in nodes if n.type == 'BSDF_PRINCIPLED')
    node = surface.inputs['Base Color'].links[0].from_node
    original = node.image
    data = pixels(original)
    reference = bpy.data.images.load(str(CONCEPTS / f'cutouts/tool_{ident}.png'))
    ref_pixels = pixels(reference)
    concept_median = float(np.median(ref_pixels[ref_pixels[:, :, 3] > .95, :3] @ LUMA))
    sample = front_texture_samples(obj, data)
    source_median = float(np.median(sample @ LUMA))
    gamma = 1.0
    if source_median < concept_median:
        lower, upper = .25, 1.0
        for _ in range(20):
            gamma = (lower + upper) / 2
            if np.median((sample ** gamma) @ LUMA) < concept_median:
                upper = gamma
            else:
                lower = gamma
    data[:, :, :3] **= gamma
    path = out / 'textures' / f'{ident}_basecolor.png'
    corrected = bpy.data.images.new(path.name, width=original.size[0], height=original.size[1], alpha=True)
    corrected.colorspace_settings.name = 'sRGB'
    corrected.pixels.foreach_set(data.ravel())
    corrected.update()
    corrected.save(filepath=str(path))
    bpy.data.images.remove(corrected)
    corrected = bpy.data.images.load(str(path))
    corrected.pack()
    adjusted_median = float(np.median(front_texture_samples(obj, pixels(corrected)) @ LUMA))
    node.image = corrected
    nodes.active = node
    material.diffuse_color = (.7, .7, .7, 1)
    rows, cols = np.nonzero(ref_pixels[:, :, 3] > .5)
    top = reference.size[1] - 1 - int(rows.max())
    bounds = (int(cols.min()), top, int(cols.max() - cols.min()), int(rows.max() - rows.min()))
    bpy.data.images.remove(reference)
    if not original.users:
        bpy.data.images.remove(original)
    return {
        'method': 'RGB output = input ^ gamma, fit to median unlit sRGB luma',
        'gamma': round(gamma, 6),
        'source_luma': round(source_median, 4),
        'adjusted_luma': round(adjusted_median, 4),
        'concept_luma': round(concept_median, 4),
        'file': f'textures/{path.name}',
    }, bounds


def render(path, direction, points, *, up=WORLD):
    scene = bpy.context.scene
    points = np.array(points)
    lo, hi = limits(points)
    target = Vector((lo + hi) / 2)
    bpy.ops.object.camera_add(location=target + Vector(direction).normalized() * 350)
    camera = bpy.context.object
    camera.rotation_euler = camera_basis(direction, up).to_euler()
    basis = np.asarray(camera.rotation_euler.to_matrix())
    projected = (points - np.array(target)) @ basis
    lo, hi = limits(projected)
    target += Vector(basis @ np.array(((hi[0] + lo[0]) / 2, (hi[1] + lo[1]) / 2, 0)))
    camera.location = target + Vector(direction).normalized() * 350
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = float(max(hi[:2] - lo[:2]) * 1.10)
    camera.data.clip_end = 2000
    scene.camera = camera
    scene.render.engine = 'BLENDER_WORKBENCH'
    shading = scene.display.shading
    shading.light = 'FLAT'
    shading.color_type = 'TEXTURE'
    shading.show_shadows = False
    shading.show_cavity = False
    shading.show_specular_highlight = False
    scene.view_settings.view_transform = 'Standard'
    scene.view_settings.look = 'None'
    scene.view_settings.exposure = 0
    scene.view_settings.gamma = 1
    scene.render.film_transparent = True
    scene.render.resolution_x = 600
    scene.render.resolution_y = 600
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)


def report_grip(obj):
    mesh = obj.data
    tree = BVHTree.FromPolygons([v.co.copy() for v in mesh.vertices],
                                [tuple(p.vertices) for p in mesh.polygons], all_triangles=True)
    widths = []
    for axis in (0, 1):
        ray = Vector((0, 0, 0))
        ray[axis] = 1
        pos = tree.ray_cast(Vector((0, 0, 0)), ray)
        neg = tree.ray_cast(Vector((0, 0, 0)), -ray)
        widths.append(pos[3] + neg[3] if pos[0] is not None and neg[0] is not None else 0)
    return round(math.sqrt(math.prod(widths)), 2)


def rod_reel_points(coords):
    # The disk and crank project in front of the shaft between these heights.
    return coords[(coords[:, 1] < -2.05) & (coords[:, 2] > 18) & (coords[:, 2] < 33)]


def report_rod_profile(obj, tip_extension):
    coords = vertices(obj.data)
    faces = np.array([tuple(face.vertices) for face in obj.data.polygons])
    curve = rod_centerline()

    def cross_section(z):
        center = np.array([np.interp(z, curve[:, 2], axis) for axis in curve.T])
        center[2] += tip_extension * smoothstep((z - 112) / 12)
        i = np.clip(np.searchsorted(curve[:, 2], z), 1, len(curve) - 1)
        tangent = curve[i] - curve[i - 1]
        tangent[2] += tip_extension * (
            smoothstep((curve[i, 2] - 112) / 12) - smoothstep((curve[i - 1, 2] - 112) / 12)
        )
        basis = np.asarray(camera_basis(tangent, (0, 1, 0)))
        groups = sections((coords - center) @ basis, faces, 2, .0001)
        section = min(groups, key=lambda group: np.linalg.norm(center_of(group)[:2]))
        return round(math.sqrt(float(np.prod(np.ptp(section[:, :2], axis=0)))), 2)

    reel = rod_reel_points(coords)
    reel_span = np.ptp(reel, axis=0)
    return {
        'butt_knob_cm': max(cross_section(z) for z in (-18, -17, -16, -15)),
        'shaft_above_grip_cm': cross_section(20),
        'shaft_above_reel_cm': cross_section(35),
        'shaft_near_tip_cm': cross_section(124),
        'guide_diameters_cm': [
            cross_section(z) for z in (31.7, 48, 81, 108, 122.4)
        ],
        'reel_diameter_cm': round(float(reel_span[2]), 2),
        'reel_span_with_crank_cm': round(float(reel_span[0]), 2),
    }


def posed_hand(arm, socket, ident):
    # Change only the preview pose. Map the rest socket by the hand bone's
    # rest-to-pose matrix, as an attached socket would move with the rig.
    side = socket['bone'][-1]
    upper, lower, hand = (arm.pose.bones[f'{part}_{side}']
                          for part in ('upperarm', 'lowerarm', 'hand'))
    # Give the vertically posed arm room outside the farmer's torso.
    shoulder = upper.parent
    sign = -1 if side == 'r' else 1
    shoulder.matrix = Matrix.Translation(Vector((sign * 7, 0, 0))) @ shoulder.matrix
    bpy.context.view_layer.update()
    desired = -WORLD
    wrist_turn = {'watering_can': -90, 'harvest_basket': 0, 'seed_bag': -30}[ident]
    target_thumb = Matrix.Rotation(math.radians(wrist_turn), 3, 'Z') @ Vector((0, -1, 0))
    for bone in (upper, lower, hand):
        rotation = (bone.tail - bone.head).rotation_difference(desired)
        pose = rotation.to_matrix().to_4x4() @ bone.matrix
        pose.translation = bone.head
        if bone == hand:
            rest_thumb = Vector(socket['axes']['z'])
            current_thumb = (pose @ hand.bone.matrix_local.inverted()).to_3x3() @ rest_thumb
            current_thumb = (current_thumb - desired * current_thumb.dot(desired)).normalized()
            thumb = (target_thumb - desired * target_thumb.dot(desired)).normalized()
            angle = math.atan2(desired.dot(current_thumb.cross(thumb)), current_thumb.dot(thumb))
            position = pose.translation.copy()
            pose = Matrix.Rotation(angle, 4, desired) @ pose
            pose.translation = position
        bone.matrix = pose
        bpy.context.view_layer.update()
    return hand.matrix @ hand.bone.matrix_local.inverted()


def mesh_points(obj, depsgraph):
    evaluated = obj.evaluated_get(depsgraph)
    coords = vertices(evaluated.data)
    basis = np.asarray(evaluated.matrix_world)
    return coords @ basis[:3, :3].T + basis[:3, 3]


def collision_counts(tool, parts, depsgraph, grip_bone=None):
    tool_points = mesh_points(tool, depsgraph)
    tool_tree = BVHTree.FromPolygons(tool_points.tolist(), [tuple(p.vertices) for p in tool.data.polygons])
    counts = {}
    for obj in parts:
        evaluated = obj.evaluated_get(depsgraph)
        tree = BVHTree.FromPolygons(mesh_points(obj, depsgraph).tolist(),
                                   [tuple(p.vertices) for p in evaluated.data.polygons])
        region = obj.name.rsplit('_', 1)[-1]
        group = obj.vertex_groups.get(grip_bone) if grip_bone else None
        hand_index = group.index if group is not None else -1
        intersections = {}
        for tool_face, body_face in tool_tree.overlap(tree):
            ids = evaluated.data.polygons[body_face].vertices
            weight = sum(g.weight for vertex in ids for g in evaluated.data.vertices[vertex].groups
                         if g.group == hand_index) / len(ids)
            label = 'Grip hand' if weight >= .5 else region
            intersections.setdefault(label, set()).add(tool_face)
        counts.update({label: len(faces) for label, faces in intersections.items()})
    return counts


def placement_renders(entry, out):
    ident = entry['id']
    stem = Path(entry['file']).stem
    sockets_file = out / 'sockets/YoungFarmer/sockets.json'
    sockets = {s['name']: s for s in json.loads(sockets_file.read_text())['sockets']}
    for placement in entry['placements']:
        bpy.ops.wm.open_mainfile(filepath=str(FARMER))
        farmer = [obj for obj in bpy.context.scene.objects if obj.type == 'MESH']
        arm = next(obj for obj in bpy.context.scene.objects if obj.type == 'ARMATURE')
        with bpy.data.libraries.load(str(out / 'blend' / f'{stem}.blend')) as (_, dst):
            dst.objects = [stem]
        tool, = dst.objects
        bpy.context.collection.objects.link(tool)
        socket_name = placement['socket']
        socket = sockets[socket_name]
        basis = Matrix(tuple(socket['axes'][axis] for axis in 'xyz')).transposed().to_4x4()
        frame = Matrix.Translation(Vector(socket['location'])) @ basis
        if ident in HANGING and socket_name.startswith('hand_'):
            frame = posed_hand(arm, socket, ident) @ frame
        orientation = Euler([math.radians(angle) for angle in placement['rotation_deg']]).to_matrix()
        tool.matrix_world = (frame @ orientation.to_4x4()
                             @ Matrix.Translation(-Vector(placement['offset_cm'])))
        depsgraph = bpy.context.evaluated_depsgraph_get()
        bone = socket['bone'] if socket_name.startswith('hand_') else None
        placement['preview_intersection_faces'] = collision_counts(tool, farmer, depsgraph, bone)
        if ident == 'fishing_rod' and bone:
            reel = rod_reel_points(vertices(tool.data))
            to_rod = np.asarray(tool.matrix_world.inverted())
            hand_z = []
            for part in farmer:
                group = part.vertex_groups.get(bone)
                if group is None:
                    continue
                indices = [
                    vert.index for vert in part.data.vertices
                    if any(g.group == group.index and g.weight >= .5 for g in vert.groups)
                ]
                if indices:
                    points = mesh_points(part, depsgraph)[indices]
                    hand_z.append(points @ to_rod[2, :3] + to_rod[2, 3])
            placement['preview_reel_hand_axial_clearance_cm'] = round(
                float(reel[:, 2].min() - max(z.max() for z in hand_z)), 2
            )
        points = np.concatenate([mesh_points(obj, depsgraph) for obj in (*farmer, tool)])
        direction = {
            'hand_r_tool': (-.61, -1, .14),
            'hand_l_tool': (.55, -1, .14),
            'back_tool': (-.50, 1, .17),
            'hip_l_tool': (1, .32, .12),
        }[socket_name]
        if ident == 'seed_bag' and socket_name == 'hand_l_tool':
            direction = (1, -.33, .16)
        render(out / 'renders' / f'{ident}_{socket_name}.png', direction, points)
        print(ident, socket_name, placement['preview_intersection_faces'], flush=True)


def make_tool(spec, out, assignments, concept_data, skip_render=False):
    ident, name, length, axis, grip_height, second, back, ceiling = spec
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = .01
    bpy.ops.import_scene.gltf(filepath=str(SOURCE / f'tool_{ident}_textured.glb'))
    meshes = [obj for obj in scene.objects if obj.type == 'MESH']
    obj, = meshes
    activate(obj)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if obj.data.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    obj.name = obj.data.name = f'SM_{name}'
    removed = clean(obj)
    texture, concept_bounds = adjust_texture(obj, ident, out)
    rotation, grip_source, grip_adjust = orient(obj, ident, length, axis, grip_height)
    directions, up = concept_axes(ident, rotation)
    source_masks, viewports = silhouette_masks(obj, directions, up)
    source_tris, before, after = reduce(obj, ceiling)
    masks, _ = silhouette_masks(obj, directions, up, viewports)
    silhouette = ((masks & source_masks).sum(axis=1) / (masks | source_masks).sum(axis=1))
    size = np.ptp(vertices(obj.data), axis=0)
    lo, hi = viewports[0]
    projected_grip = [-lo[0] / (hi[0] - lo[0]), hi[1] / (hi[1] - lo[1])]
    pixel = concept_data[ident]['grip']
    left, top, width, height = concept_bounds
    concept_grip = [(pixel[0] - left) / width, (pixel[1] - top) / height]
    use = assignments[ident]['use']
    carry = assignments[ident]['carry']
    placements = [{'socket': use, 'offset_cm': [0, 0, 0]}]
    if carry:
        placements.append({
            'socket': carry, 'offset_cm': [0, 0, back or 0],
        })
    for placement in placements:
        placement['rotation_deg'] = PLACEMENT_ROTATIONS.get((ident, placement['socket']), (0, 0, 0))
    fbx_file = f'fbx/SM_{name}.fbx'
    entry = {
        'id': ident, 'file': fbx_file, 'length_cm': length, 'length_axis': 'XYZ'[axis],
        'triangles': len(obj.data.polygons), 'ceiling': ceiling,
        'size_cm': size.round(3).tolist(), 'bar_axis': 'Z',
        'grip_diameter_cm': report_grip(obj), 'grip': [0, 0, 0],
        'second_grip': [0, 0, second] if second else None,
        'back_carry': [0, 0, back] if back else None,
        'placements': placements, 'source_rotation_deg': rotation, 'texture_adjust': texture,
        'source_triangles': source_tris, 'speck_vertices_removed': removed,
        'boundary_before': before, 'boundary_after': after,
        'geometry_grip_cm_before_recenter': [round(p, 3) for p in grip_source],
        'concept_grip_px': pixel, 'grip_radius_adjust': grip_adjust,
        'grip_comparison_fraction_from_top_left': {
            'mesh_front': [round(p, 3) for p in projected_grip],
            'concept': [round(p, 3) for p in concept_grip],
        },
        'reduction_silhouette_iou': dict(zip(('front', 'side'), silhouette.round(4).tolist())),
    }
    if ident == 'fishing_rod':
        entry['rod_profile'] = report_rod_profile(obj, grip_adjust['tip_z_extension_cm'])
    bpy.context.preferences.filepaths.save_version = 0
    center = vertices(obj.data).mean(axis=0)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == 'VIEW_3D':
                space = area.spaces.active
                space.region_3d.view_distance = float(max(size) * 1.65)
                space.region_3d.view_location = center
                space.region_3d.view_rotation = camera_basis(directions[0], up).to_quaternion()
                space.shading.color_type = 'TEXTURE'
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(out / 'blend' / f'SM_{name}.blend'))
    bpy.ops.export_scene.fbx(
        filepath=str(out / fbx_file), use_selection=True, object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE', global_scale=1, axis_forward='-Z', axis_up='Y',
        mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False,
        path_mode='COPY', embed_textures=True,
    )
    print(json.dumps(entry), flush=True)
    if not skip_render:
        for label, direction in zip(('front', 'side'), directions):
            render(out / 'renders' / f'{ident}_{label}.png', direction, vertices(obj.data),
                   up=up)
    return entry


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('out', type=Path)
    parser.add_argument('ids', nargs='*')
    parser.add_argument('--skip-render', action='store_true')
    parser.add_argument('--placements-only', action='store_true')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    out = args.out.resolve()
    for name in ('fbx', 'blend', 'textures', 'renders', 'sheets'):
        (out / name).mkdir(exist_ok=True)
    assignments = json.loads((CONCEPTS / 'sockets.json').read_text())['assignments']
    concepts = {e['id']: e for e in json.loads((CONCEPTS / 'tools.json').read_text())['tools']}
    specs = [spec for spec in TOOLS if not args.ids or spec[0] in args.ids]
    if args.ids and set(args.ids) != {spec[0] for spec in specs}:
        parser.error('Unknown tool id')
    path = out / 'manifest.json'
    entries = {}
    if (args.ids or args.placements_only) and path.exists():
        entries = {item['id']: item for item in json.loads(path.read_text())['tools']}
    for spec in specs:
        ident = spec[0]
        if not args.placements_only:
            entries[ident] = make_tool(spec, out, assignments, concepts, args.skip_render)
        else:
            for placement in entries[ident]['placements']:
                rotation = PLACEMENT_ROTATIONS.get((ident, placement['socket']))
                if rotation is not None:
                    placement['rotation_deg'] = rotation
        if not args.skip_render:
            placement_renders(entries[ident], out)
        path.write_text(json.dumps({'tools': [entries[t[0]] for t in TOOLS if t[0] in entries]},
                                   indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
