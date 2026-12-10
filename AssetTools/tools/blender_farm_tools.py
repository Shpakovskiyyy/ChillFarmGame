"""Blender: turn the seven textured Hunyuan3D tool meshes into game-ready static meshes.

    blender.exe -b --factory-startup --python-exit-code 1 -P blender_farm_tools.py -- <source dir> <out dir> [ids]

<source dir> holds tool_<id>_textured.glb. Writes SM_<Name>.fbx (texture embedded), SM_<Name>.blend,
<id>_basecolor.png and tools.json. Units are centimetres; the origin of every tool is its grip.
Long tools: +Z along the shaft towards the working end, -Y where the blade points. Hanging items use the hand
socket frame: the handle bar runs along Z and the item hangs towards -Y.
The numbers below were measured on these seven meshes; a regenerated mesh needs them measured again.
"""
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

# id, asset name, length cm, length axis, grip height above the butt, second grip, back carry, triangle ceiling,
# texture gamma (brightens the scan towards the concept), socket in use, socket when carried
TOOLS = (
    ('fishing_rod', 'FishingRod', 150, 2, 22, 40, 63.25, 3000, 1.0, 'hand_r_tool', 'back_tool'),
    ('axe', 'Axe', 65, 2, 12, 20, 24, 3000, 0.926894, 'hand_r_tool', 'back_tool'),
    ('hoe', 'Hoe', 105, 2, 20, 33, 38, 3000, 0.938301, 'hand_r_tool', 'back_tool'),
    ('pickaxe', 'Pickaxe', 75, 2, 14, 24, 28, 3000, 0.906933, 'hand_r_tool', 'back_tool'),
    ('watering_can', 'WateringCan', 40, 2, None, None, None, 4000, 0.942025, 'hand_r_tool', None),
    ('harvest_basket', 'HarvestBasket', 40, 1, None, None, None, 6000, 0.763652, 'hand_l_tool', None),
    ('seed_bag', 'SeedBag', 22, 1, None, None, None, 3000, 0.824597, 'hand_l_tool', 'hip_l_tool'),
)
# Extra rotation (degrees, in socket axes) a tool needs in a socket; everything else attaches as is.
PLACEMENT_ROTATIONS = {('seed_bag', 'hand_l_tool'): (90, 0, 0), ('seed_bag', 'hip_l_tool'): (180, 0, 0)}
TURNS = {'fishing_rod': -90, 'axe': 90, 'hoe': 0, 'pickaxe': 90}
SEED_YAW = 17
HANGING = {
    # Columns are imported X, Y, Z expressed in tool space.
    'watering_can': ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
    'harvest_basket': ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
    'seed_bag': ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
}
WORLD = Vector((0, 0, 1))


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


def rod_curve_coordinates(coords, curve):
    """Project onto the centerline and return offsets and arc-length stations."""
    nearest = np.full(len(coords), np.inf)
    radial = np.zeros_like(coords)
    arc = np.zeros(len(coords))
    lengths = np.linalg.norm(np.diff(curve, axis=0), axis=1)
    starts = np.r_[0, np.cumsum(lengths)[:-1]]
    for a, b, start, length in zip(curve[:-1], curve[1:], starts, lengths):
        segment = b - a
        t = np.clip(((coords - a) @ segment) / (segment @ segment), 0, 1)
        offset = coords - (a + t[:, None] * segment)
        distance = np.einsum('ij,ij->i', offset, offset)
        closer = distance < nearest
        radial[closer] = offset[closer]
        nearest[closer] = distance[closer]
        arc[closer] = start + length * t[closer]
    return radial, arc


def straighten_rod(coords, length, grip_height):
    """Unbend the working shaft in local cross-section frames above the reel."""
    curve = rod_centerline()
    radial, arc = rod_curve_coordinates(coords, curve)
    curve_arc = np.r_[0, np.cumsum(np.linalg.norm(np.diff(curve, axis=0), axis=1))]
    tangents = np.gradient(curve, curve_arc, axis=0)
    tangent = np.column_stack([np.interp(arc, curve_arc, t) for t in tangents.T])
    tangent /= np.linalg.norm(tangent, axis=1)[:, None]
    # Rotate each section's normal onto +Z without twisting around the shaft.
    axis = np.cross(tangent, (0, 0, 1))
    cross = np.cross(axis, radial)
    radial += cross + np.cross(axis, cross) / (1 + tangent[:, 2, None])

    start_z = 37
    start_arc = np.interp(start_z, curve[:, 2], curve_arc)
    axial = arc - start_arc + radial[:, 2]
    weight = smoothstep((arc - start_arc) / 5)
    # Keep the grip and reel fixed. Fit the unbent shaft's longitudinal
    # stations into the remaining envelope while keeping their radial sizes.
    axial_range = length - grip_height - start_z
    straight = np.column_stack((radial[:, :2], start_z + axial * axial_range / axial.max()))
    coords += weight[:, None] * (straight - coords)


def refine_rod_profile(coords, grip_height):
    """Refine the draft's radial thinning around the existing curved shaft."""
    curve = rod_centerline()
    radial, _ = rod_curve_coordinates(coords, curve)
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

    # Restore the butt-to-grip distance after thinning the end cap.
    axial = coords[:, 2]
    axial += (-grip_height - axial.min()) * smoothstep((-axial - 12) / 8)
    return reel_scale


def shaft_radius_adjust(coords, ident, length, grip_height, diameter):
    if ident == 'fishing_rod':
        ratio = 6.5 / diameter
        radial, _ = rod_curve_coordinates(coords, rod_centerline())
        # The reel is fused to the GLB shaft. Move the reel and crank as a
        # unit toward the narrower shaft and blend only across their mount.
        height = coords[:, 2] + grip_height
        reel = (smoothstep((-coords[:, 1] - 8) / 5)
                * smoothstep((height - 30) / 2)
                * smoothstep((63 - height) / 2))
        reel_offset = np.array((0, -8, 0))
        radial = radial * (1 - reel[:, None]) + reel_offset * reel[:, None]
        coords += (ratio - 1) * radial
        reel_scale = refine_rod_profile(coords, grip_height)
        straighten_rod(coords, length, grip_height)
        return {'original_cm': round(diameter, 3), 'radial_factor': round(ratio * .694, 5),
                'reel_uniform_factor': reel_scale}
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


def brighten_texture(obj, ident, gamma, out):
    """Save the base colour, gamma applied, under a stable name and pack it so the FBX embeds it."""
    nodes = obj.data.materials[0].node_tree.nodes
    surface = next(n for n in nodes if n.type == 'BSDF_PRINCIPLED')
    node = surface.inputs['Base Color'].links[0].from_node
    original = node.image
    data = np.empty(len(original.pixels), dtype=np.float32)
    original.pixels.foreach_get(data)
    data = data.reshape(-1, 4)
    data[:, :3] **= gamma
    path = out / ('%s_basecolor.png' % ident)
    corrected = bpy.data.images.new(path.name, width=original.size[0], height=original.size[1], alpha=True)
    corrected.pixels.foreach_set(data.ravel())
    corrected.update()
    corrected.save(filepath=str(path))
    bpy.data.images.remove(corrected)
    corrected = bpy.data.images.load(str(path))
    corrected.pack()
    node.image = corrected
    nodes.active = node
    if not original.users:
        bpy.data.images.remove(original)


def make_tool(spec, source, out):
    ident, name, length, axis, grip_height, second, back, ceiling, gamma, use, carry = spec
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = .01
    bpy.ops.import_scene.gltf(filepath=str(source / ('tool_%s_textured.glb' % ident)))
    obj, = [o for o in scene.objects if o.type == 'MESH']
    activate(obj)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if obj.data.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    obj.name = obj.data.name = 'SM_%s' % name
    obj.data.materials[0].name = 'M_%s' % name
    clean(obj)
    brighten_texture(obj, ident, gamma, out)
    orient(obj, ident, length, axis, grip_height)
    reduce(obj, ceiling)
    size = np.ptp(vertices(obj.data), axis=0)
    triangles = len(obj.data.polygons)
    assert abs(size[axis] - length) <= length * .05, '%s: length %.2f, wanted %s' % (ident, size[axis], length)
    assert triangles <= ceiling, '%s: %d triangles over %d' % (ident, triangles, ceiling)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(out / ('SM_%s.blend' % name)))
    bpy.ops.export_scene.fbx(
        filepath=str(out / ('SM_%s.fbx' % name)), use_selection=True, object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE', global_scale=1, axis_forward='-Z', axis_up='Y',
        mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False,
        path_mode='COPY', embed_textures=True,
    )
    placements = [{'socket': use, 'offset_cm': [0, 0, 0]}]
    if carry:
        placements.append({'socket': carry, 'offset_cm': [0, 0, back or 0]})
    for placement in placements:
        placement['rotation_deg'] = list(PLACEMENT_ROTATIONS.get((ident, placement['socket']), (0, 0, 0)))
    print('TOOL %s triangles=%d size=%s' % (name, triangles, size.round(2).tolist()))
    return {'id': ident, 'asset': 'SM_%s' % name, 'triangles': triangles, 'size_cm': size.round(3).tolist(),
            'second_grip': [0, 0, second] if second else None, 'placements': placements}


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    source, out = (Path(a).resolve() for a in arguments[:2])
    ids = arguments[2:]
    unknown = set(ids) - {spec[0] for spec in TOOLS}
    assert not unknown, 'unknown tool ids: %s' % ', '.join(sorted(unknown))
    out.mkdir(parents=True, exist_ok=True)
    table = out / 'tools.json'
    entries = {e['id']: e for e in json.loads(table.read_text())['tools']} if ids and table.exists() else {}
    for spec in TOOLS:
        if not ids or spec[0] in ids:
            entries[spec[0]] = make_tool(spec, source, out)
    table.write_text(json.dumps({'space': 'Blender tool space, cm, origin at the grip',
                                 'tools': [entries[s[0]] for s in TOOLS if s[0] in entries]}, indent=2) + '\n')
    print('DONE', out)


if __name__ == '__main__':
    main()
