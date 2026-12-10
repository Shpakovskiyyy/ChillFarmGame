"""Separate scan surfaces that stretch when the arms swing or the legs stride.

Runs on the unsmoothed parts in the reference pose, before farmer_parts.smooth_sections.
"""
from collections import defaultdict
from dataclasses import dataclass
from heapq import heapify, heappop, heappush
from math import exp, sqrt

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform
from mathutils.kdtree import KDTree

from farmer_skin import CHEEK_SRGB, packed_texture, sample_texture, source_image


_SCAN_FACE = "UnderarmScanFace"


@dataclass(frozen=True)
class UnderarmFit:
    torso_y: float
    front_depth: float
    back_depth: float
    armpit_width: float
    hem_width: float
    sleeve_radius: float
    sleeve_depth: float
    sleeve_offset: float
    cut_end: float
    hem_z: float


# Measured on the scans in the baked reference pose, in centimetres.
ARM_FLANKS = {
    "BeardedFarmer": UnderarmFit(1., 23., 20., 20.25, 23.2, 10.0, 11., 2.0, 9.0, 80.),
    "YoungFarmer": UnderarmFit(-.3, 14., 12., 15.0, 16.2, 7.5, 7.5, 0., 7.5, 67.),
    "GirlFarmer": UnderarmFit(-.8, 15., 13., 15.7, 17.35, 7.25, 7.6, .3, 7.5, 68.),
}
# Median sRGB from the intact shirt/vest, sleeve and cuff piping on the scans.
ARM_CLOTH = {
    "BeardedFarmer": ((250, 246, 232), (253, 251, 242), (242, 230, 207), 5.2),
    "YoungFarmer": ((131, 81, 41), (248, 224, 192), (239, 204, 165), 4.2),
    "GirlFarmer": ((112, 93, 28), (249, 233, 206), (241, 216, 181), 2.8),
}


def _ease(value):
    value = min(1., max(0., value))
    return value * value * (3 - 2 * value)


def _soft_min(a, b, radius):
    overlap = max(radius - abs(a - b), 0.) / radius
    return min(a, b) - overlap * overlap * radius / 4.


def _underarm_profile(fit, shoulder, elbow, y):
    """Cross-section of the cut between the shirt side and the underside of the sleeve."""
    slope = abs(shoulder.x - elbow.x) / (shoulder.z - elbow.z)
    depth = (y - fit.torso_y) / (fit.front_depth if y < fit.torso_y else fit.back_depth)
    cross_section = max(0., 1 - abs(depth) ** 2.5) ** .42
    body = fit.armpit_width * cross_section
    radial = abs(y - elbow.y - fit.sleeve_offset) / fit.sleeve_depth
    guard = _ease((radial - 1.02) / .58)
    body += (fit.armpit_width + 8. - body) * guard
    radial_width = fit.sleeve_radius * sqrt(max(.12, 1 - radial * radial))
    arm_at_elbow = abs(elbow.x) - radial_width * sqrt(1 + slope * slope)
    bottom = fit.hem_z - 2.5
    meeting = elbow.z + (arm_at_elbow - body) / slope
    bend = 3.1 if fit.armpit_width > 18 else 2.8
    crown = max(bottom + 5., min(elbow.z + 3.2, meeting) - bend)
    hem_flare = (fit.hem_width - fit.armpit_width) * cross_section
    return body, arm_at_elbow, slope, bottom, crown, hem_flare, bend


def _sleeve_x(elbow, arm_at_elbow, slope, z, end_station, cuff_end, cuff_arc):
    """Keep the cut upstream of the forearm and give the cuff a round lower edge."""
    span = sqrt(1 + slope * slope)
    x = arm_at_elbow + slope * (elbow.z - z)
    station = ((x - abs(elbow.x)) * slope + elbow.z - z) / span
    # Round the rolled cuff into the sleeve and feather its distal edge into skin.
    roll = _ease((station + 4.6) / 2.8) * (1 - _ease((station - cuff_end + 1.6) / 2.4))
    lip = (1.05 + .55 * cuff_arc) * roll
    skin = .55 * _ease((station - cuff_end + .1) / 2.8)
    limit = abs(elbow.x) + ((end_station + 1.30 + .55 * cuff_arc) * span + z - elbow.z) / slope
    return _soft_min(x - lip + skin, limit, 3.4)


def _young_knot_depth(y):
    return _ease((2.3 - y) / 3.2) * _ease((y + 15.) / 4.)


def _young_knot_protection(point):
    x, y, z = point
    return _young_knot_depth(y) * _ease((69.6 - z) / 1.) * (1 - _ease((-x - 23.) / 1.5)) if x < 0 else 0.


def _underarm_cutter(name, torso, arm, side, material):
    """Make a rounded cutting volume with a lofted shirt wall and arm wall."""
    fit = ARM_FLANKS[name]
    sign = 1 if side == "l" else -1
    shoulder = arm.matrix_world @ arm.data.bones[f"upperarm_{side}"].head_local
    elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
    depth = fit.front_depth + 4
    rows = 65
    steps = 20
    bend_steps = 16
    to_local = torso.matrix_world.inverted()
    axis = (elbow - shoulder).normalized()
    cuff_end = ARM_CLOTH[name][3]
    vertices, uv_rows, chart = [], [], []
    for row in range(rows):
        y = elbow.y + depth * (-1 + 2 * row / (rows - 1))
        body, arm_at_elbow, slope, bottom, crown, hem_flare, bend = _underarm_profile(fit, shoulder, elbow, y)
        radial = (y - elbow.y - fit.sleeve_offset) / fit.sleeve_depth
        cuff_arc = max(0., 1 - radial * radial)
        arm_edge = _sleeve_x(elbow, arm_at_elbow, slope, crown, fit.cut_end, cuff_end, cuff_arc)
        body = min(body, arm_edge - 1.0)
        control = (
            Vector((body, crown)),
            Vector((body, crown + bend)),
            Vector((arm_edge - bend * slope, crown + bend)),
            Vector((arm_edge, crown)),
        )
        curve = []
        for step in range(steps):
            alpha = step / steps
            z = bottom + alpha * (crown - bottom)
            wall = body + hem_flare * _ease((crown - z) / max(crown - fit.hem_z, 2.))
            if name == "BeardedFarmer":
                wall = body + hem_flare * (1 - _ease((z - fit.hem_z) / 4.8))
            wall += 2.8 * _ease((fit.hem_z - z) / 2.5)
            if name == "YoungFarmer" and side == "r":
                # The sash knot projects past the body ring on this side.
                wall += 5.5 * _young_knot_depth(y) * _ease((fit.hem_z + 4. - z) / 4.)
            arm_x = _sleeve_x(elbow, arm_at_elbow, slope, z, fit.cut_end, cuff_end, cuff_arc)
            curve.append((min(wall, arm_x - 1.), z))
        for step in range(bend_steps + 1):
            t = step / bend_steps
            a, b, c = (p.lerp(q, t) for p, q in zip(control, control[1:]))
            curve.append(a.lerp(b, t).lerp(b.lerp(c, t), t))
        for step in range(1, steps + 1):
            z = crown + step / steps * (bottom - crown)
            curve.append((_sleeve_x(elbow, arm_at_elbow, slope, z, fit.cut_end, cuff_end, cuff_arc), z))
        vertices.extend(to_local @ Vector((x * sign, y, z)) for x, z in curve)
        arc = [0.]
        for a, b in zip(curve, curve[1:]):
            arc.append(arc[-1] + (Vector(a) - Vector(b)).length)
        u = .02 + .46 * row / (rows - 1) + (.5 if side == "r" else 0)
        vs = [.02 + .96 * distance / arc[-1] for distance in arc]
        uv_rows.extend((u, v) for v in vs)
        levels = [(Vector((x * sign, y, z)) - elbow).dot(axis) for x, z in curve]
        sleeve = [_ease(((i - steps) / bend_steps - .18) / .56) for i in range(len(curve))]
        chart.append((u, vs, levels, sleeve, [z for _, z in curve]))
    columns = len(curve)
    faces = []
    for row in range(rows - 1):
        for i in range(columns):
            a = row * columns + i
            b = row * columns + (i + 1) % columns
            faces.extend(((a, b, a + columns), (b, b + columns, a + columns)))
    faces.extend((tuple(range(columns)), tuple(range((rows - 1) * columns, rows * columns))))
    mesh = bpy.data.meshes.new("Underarm cutter")
    mesh.from_pydata(vertices, [], faces)
    mesh.materials.append(material)
    uv = mesh.uv_layers.new(name=torso.data.uv_layers.active.name)
    for face in mesh.polygons:
        closes_bottom = face.index < len(faces) - 2 and (face.index // 2) % columns == columns - 1
        for loop_index in face.loop_indices:
            vertex = mesh.loops[loop_index].vertex_index
            u, v = uv_rows[vertex]
            if closes_bottom:
                # The closing strip must not sample across the flank and sleeve charts.
                v = .004 if vertex % columns == 0 else .015
            uv.data[loop_index].uv = (u, v)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    cutter = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.collection.objects.link(cutter)
    cutter.matrix_world = torso.matrix_world.copy()
    return cutter, chart


def _seal_torso(torso, material):
    """Temporarily seal the modular neck and waist seams for the boolean volume test."""
    mesh = torso.data
    mesh.materials.append(material)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    caps = bmesh.ops.holes_fill(bm, edges=[edge for edge in bm.edges if edge.is_boundary], sides=0)["faces"]
    for face in caps:
        face.material_index = len(mesh.materials) - 1
    bmesh.ops.triangulate(bm, faces=caps)
    bm.to_mesh(mesh)
    bm.free()


def _keep_local_cut(mesh, original, patch_index, seal_index):
    """Keep cut-connected edits and restore original scan faces elsewhere."""
    def key(vertex):
        return tuple(round(c, 5) for c in vertex.co)

    scan = bmesh.new()
    scan.from_mesh(original)
    scan.faces.ensure_lookup_table()
    scan.faces.index_update()
    result = bmesh.new()
    result.from_mesh(mesh)
    layer = result.faces.layers.int[_SCAN_FACE]

    fragments = defaultdict(list)
    touched = set()
    for face in result.faces:
        if face.material_index == patch_index:
            for edge in face.edges:
                touched.update(f[layer] - 1 for f in edge.link_faces if f[layer] > 0)
        elif face[layer] > 0 and face.material_index != seal_index:
            fragments[face[layer] - 1].append(face)
    assert touched, "No tagged scan boundary around the loft"

    changed = set()
    for face in scan.faces:
        pieces = fragments[face.index]
        if len(pieces) != 1 or {key(v) for v in face.verts} != {key(v) for v in pieces[0].verts}:
            changed.add(face.index)
    # Self-intersections can make Exact split faces remotely, for instance at a neckline.
    # Propagate only through the changed component connected to this cut.
    kept = touched & changed
    pending = list(kept)
    while pending:
        face = scan.faces[pending.pop()]
        for neighbour in {f.index for edge in face.edges for f in edge.link_faces} & (changed - kept):
            kept.add(neighbour)
            pending.append(neighbour)
    bmesh.ops.delete(scan, geom=[f for f in scan.faces if f.index in kept], context="FACES")
    bmesh.ops.delete(result, geom=[f for f in result.faces
                                  if f.material_index != patch_index and
                                  (f.material_index == seal_index or f[layer] - 1 not in kept)], context="FACES")
    result.faces.layers.int.remove(layer)
    boundary = {key(v): v for e in scan.edges if e.is_boundary for v in e.verts}
    existing = set(scan.verts)
    local = bpy.data.meshes.new("Local underarm cut")
    result.to_mesh(local)
    scan.from_mesh(local)
    seam = {v: boundary[key(v)] for v in scan.verts if v not in existing and key(v) in boundary}
    bmesh.ops.weld_verts(scan, targetmap=seam)
    bmesh.ops.triangulate(scan, faces=[f for f in scan.faces if len(f.verts) > 3])
    _weld_cut_slivers(scan, patch_index, {key(v) for v in original.vertices}, key)
    scan.to_mesh(mesh)
    result.free()
    scan.free()
    bpy.data.meshes.remove(local)
    print(f"Underarm cut replaced {len(kept)} scan faces, restored {len(changed - kept)} remote faces")


def _weld_cut_slivers(bm, patch_index, original_positions, key):
    """Remove tiny edges introduced along the boolean intersection without moving scan vertices."""
    for _ in range(2):
        rim = {v for e in bm.edges if _underarm_rim(e, patch_index) for v in e.verts}
        edges = {e for v in rim for e in v.link_edges if e.is_manifold and e.calc_length() < .14
                 and (e.other_vert(v) in rim or e.calc_length() < .085)}
        coincident = defaultdict(int)
        for vertex in bm.verts:
            coincident[key(vertex)] += 1
        unused = {v for e in edges for v in e.verts if coincident[key(v)] == 1}
        targets = {}
        for edge in sorted(edges, key=lambda e: (e.calc_length(), tuple(e.verts[0].co))):
            a, b = edge.verts
            if a not in unused or b not in unused or (key(a) in original_positions and key(b) in original_positions):
                continue
            if any(not e.is_manifold for v in (a, b) for e in v.link_edges):
                continue
            a_neighbours = {e.other_vert(a) for e in a.link_edges}
            b_neighbours = {e.other_vert(b) for e in b.link_edges}
            if len(a_neighbours & b_neighbours) != 2:
                continue
            if key(a) in original_positions or (a in rim and b not in rim and key(b) not in original_positions):
                a, b = b, a
            targets[a] = b
            unused.difference_update((a, b))
        if not targets:
            break
        bmesh.ops.weld_verts(bm, targetmap=targets)


def _weight_source(mesh):
    """Keep the original skinning for scan vertices the boolean has to split."""
    coords = [vertex.co.copy() for vertex in mesh.vertices]
    weights = [{g.group: g.weight for g in vertex.groups} for vertex in mesh.vertices]
    mesh.calc_loop_triangles()
    faces = [tuple(triangle.vertices) for triangle in mesh.loop_triangles]
    tree = BVHTree.FromPolygons(coords, faces, all_triangles=True)
    return coords, weights, faces, tree


def _scan_weights(point, source):
    coords, weights, faces, tree = source
    hit, _, face, _ = tree.find_nearest(point)
    vertices = faces[face]
    axes = (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
    bary = barycentric_transform(hit, *(coords[i] for i in vertices), *axes)
    blended = {}
    for i, alpha in zip(vertices, bary):
        for group, w in weights[i].items():
            blended[group] = blended.get(group, 0.) + max(0., alpha) * w
    return blended


def _arm_weights(name, torso, arm, patch_index, source):
    """Continue the torso and arm influences across the loft, with the blend at the axilla."""
    mesh = torso.data
    patched = {i for face in mesh.polygons if face.material_index == patch_index for i in face.vertices}
    fit = ARM_FLANKS[name]
    mesh.calc_loop_triangles()
    proximity = BVHTree.FromPolygons(
        [torso.matrix_world @ v.co for v in mesh.vertices],
        [tuple(t.vertices) for t in mesh.loop_triangles if mesh.polygons[t.polygon_index].material_index == patch_index],
        all_triangles=True,
    )
    joints = [
        (torso.vertex_groups[bone].index, (arm.matrix_world @ arm.data.bones[bone].head_local).z)
        for bone in ("pelvis", "spine_01", "spine_02", "spine_03")
    ]
    inner_reach, outer_reach = (3.4, 8.5) if name == "BeardedFarmer" else (5.4, 7.8)
    for side, sign in (("l", 1), ("r", -1)):
        upper, lower, hand = (torso.vertex_groups[f"{bone}_{side}"].index for bone in ("upperarm", "lowerarm", "hand"))
        arm_ids = {upper, lower, hand}
        shoulder = arm.matrix_world @ arm.data.bones[f"upperarm_{side}"].head_local
        elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
        axis = (elbow - shoulder).normalized()
        for vertex in mesh.vertices:
            x, y, z = world = torso.matrix_world @ vertex.co
            x *= sign
            if x <= 0 or (x > abs(elbow.x) + 10 and vertex.index not in patched):
                continue
            generated = vertex.index in patched
            station = (world - elbow).dot(axis)
            inner, outer = inner_reach, outer_reach
            if name == "BeardedFarmer":
                # The wider shirt carries scan arm weights farther onto its low front and back.
                flank = (1 - _ease((x - 17.8) / 3.)) * (1 - _ease((z - fit.hem_z - 7.) / 3.))
                inner += 5.7 * flank
                outer += 4.3 * flank
            distance = 0. if generated else proximity.find_nearest(world, outer)[3]
            if distance is None:
                continue
            crown_fade = _ease((z - elbow.z - .8) / 5.) * _ease((distance - 1.6) / 5.)
            near = (1 - crown_fade) * (1 - _ease((z - elbow.z - 6.) / 7.))
            near *= _ease(z - fit.hem_z + 1.) * (1 - _ease((station - 5.2) / 5.8))
            near *= 1 - _ease((distance - inner) / (outer - inner))
            original = {g.group: g.weight for g in vertex.groups if g.weight > 0}
            old = original
            if not generated and abs(sum(old.values()) - 1.) >= .002:
                old = _scan_weights(vertex.co, source)
            total = sum(old.values())
            on_arm = sum(old.get(i, 0.) for i in arm_ids)
            if generated:
                near = 1.
            elif name == "YoungFarmer" and side == "r":
                # Preserve the knot's original body weights, and correct the fused scan just above it.
                near *= 1 - _young_knot_protection(world) * (1 - _ease(on_arm / .065))
            if near <= 0:
                continue
            body, arm_at_elbow, slope, _, crown, flare, _ = _underarm_profile(fit, shoulder, elbow, y)
            body += flare * _ease((crown - z) / max(crown - fit.hem_z, 2.))
            body = min(body, fit.armpit_width + .5)
            if name == "YoungFarmer" and side == "r":
                body += 4.4 * _young_knot_depth(y) * (1 - _ease((z - fit.hem_z - 1.7) / 7.))
            arm_x = arm_at_elbow + slope * (elbow.z - z)
            gap = max(1.0, arm_x - body)
            span = max(8., fit.armpit_width * .57, gap + 1.)
            centre = body + gap * .5
            target = _ease(.5 + (x - centre) / span)
            if station < 12. and z <= fit.hem_z and x <= abs(elbow.x):
                target *= _ease((z - fit.hem_z + .4) / 1.7)
            desired = target if generated or not total else (1 - near) * on_arm / total + near * target
            if not generated and old is original and total and abs(desired - on_arm / total) < .001:
                continue
            # Keep the distribution between bones inside each region at the retained scan.
            arm_split = {i: old[i] / on_arm for i in arm_ids if i in old} if on_arm > .1 and not generated else {}
            if not arm_split:
                forearm = _ease((station + 4.) / 8.)
                arm_split = {upper: 1 - forearm, lower: forearm}
            trunk_split = {i: w / (total - on_arm) for i, w in old.items()
                           if i not in arm_ids and total - on_arm > .1 and not generated}
            if generated:
                # All loft faces use the same four groups. Forearm subdivision can
                # then interpolate across any of their edges without adding groups.
                pelvis = .38 * (1 - _ease((z - fit.hem_z) / ((elbow.z - fit.hem_z) * .60)))
                trunk_split = {joints[0][0]: pelvis, joints[2][0]: 1 - pelvis}
            elif not trunk_split:
                a, b = next(((a, b) for a, b in zip(joints, joints[1:]) if z < b[1]), (joints[-2], joints[-1]))
                alpha = _ease((z - a[1]) / (b[1] - a[1]))
                trunk_split = {a[0]: 1 - alpha, b[0]: alpha}
            weights = {i: split * desired for i, split in arm_split.items()}
            weights.update({i: split * (1 - desired) for i, split in trunk_split.items()})
            keep = sorted(((i, w) for i, w in weights.items() if w > 1e-5), key=lambda item: -item[1])[:4]
            weight_sum = sum(w for _, w in keep)
            for i in original:
                torso.vertex_groups[i].remove([vertex.index])
            for i, w in keep:
                torso.vertex_groups[i].add([vertex.index], w / weight_sum, "REPLACE")


def _underarm_palette(name, charts, size):
    """Assign the vest, sleeve and cuff palette along each loft's unwrapped arc."""
    cloth, sleeve, piping = (np.array(rgb, dtype=np.float32) / 255 for rgb in ARM_CLOTH[name][:3])
    cuff_end = ARM_CLOTH[name][3]
    skin = np.array(CHEEK_SRGB[name], dtype=np.float32) / 255
    axis = (np.arange(size) + .5) / size
    palette = np.empty((size, size, 3), dtype=np.float32)
    hem = np.empty((size, size), dtype=np.float32)
    for chart, columns in zip(charts, (slice(0, size // 2), slice(size // 2, size))):
        us, vs, levels, sleeves, heights = zip(*chart)

        def chart_values(rows):
            strips = np.array([np.interp(axis, v, values) for v, values in zip(vs, rows)])
            return np.array([np.interp(axis[columns], us, strip) for strip in strips.T])

        levels, sleeves, heights = map(chart_values, (levels, sleeves, heights))
        hem[:, columns] = (1 - sleeves) * np.clip((ARM_FLANKS[name].hem_z + 4. - heights) / 3., 0, 1)
        stripe = .70 * np.exp(-((levels + 3.8) / .7) ** 2)
        skin_blend = np.clip((levels - cuff_end + .35) / .7, 0, 1)
        arm = sleeve + stripe[..., None] * (piping - sleeve)
        arm += skin_blend[..., None] * (skin - arm)
        palette[:, columns, :] = cloth + sleeves[..., None] * (arm - cloth)
    return palette, hem


def _underarm_rim(edge, patch_index):
    return edge.is_manifold and sum(face.material_index == patch_index for face in edge.link_faces) == 1


def _paint_underarms(name, torso, patch_index, charts):
    """Continue the scan colours across the new UV charts, sampling the cloth along the cut."""
    mesh = torso.data
    material = mesh.materials[patch_index]
    cache = {}
    bm = bmesh.new()
    bm.from_mesh(mesh)
    uv = bm.loops.layers.uv.active
    samples = []
    for edge in bm.edges:
        if not _underarm_rim(edge, patch_index):
            continue
        inside, outside = sorted(edge.link_loops, key=lambda loop: loop.face.material_index == patch_index, reverse=True)
        atlas = source_image(mesh.materials[outside.face.material_index], cache)
        a = outside[uv].uv
        b = outside.link_loop_next[uv].uv
        inset = sum((loop[uv].uv for loop in outside.face.loops), Vector((0, 0))) / len(outside.face.loops)
        p = inside[uv].uv
        q = inside.link_loop_next[uv].uv
        if inside.vert != outside.vert:
            p, q = q, p
        count = max(2, round(edge.calc_length() / .15))
        for i in range(count):
            alpha = i / (count - 1)
            chart = p.lerp(q, alpha)
            texel = a.lerp(b, alpha)
            colour = np.median([sample_texture(atlas, texel.lerp(inset, amount))
                                for amount in (.03, .12, .23)], axis=0)
            samples.append((Vector((2.7 * chart.x, chart.y, 0.)), colour))
    bm.free()
    assert samples, f"{torso.name}: no scan texture along the underarm rim"

    tree = KDTree(len(samples))
    for i, (point, _) in enumerate(samples):
        tree.insert(point, i)
    tree.balance()
    colours = np.array([colour for _, colour in samples], dtype=np.float32)
    size = 256
    palette, hem = _underarm_palette(name, charts, size)
    pixels = np.ones((size, size, 4), dtype=np.float32)
    for y in range(size):
        for x in range(size):
            neighbours = tree.find_n((2.7 * (x + .5) / size, (y + .5) / size, 0.), 24)
            distance = np.array([d for _, _, d in neighbours], dtype=np.float32)
            guide = palette[y, x]
            samples_rgb = colours[[i for _, i, _ in neighbours]]
            contrast = np.linalg.norm(samples_rgb - guide, axis=1)
            spatial = np.exp(-(distance / .037) ** 2)
            colour_band = .24 - .16 * hem[y, x] if name == "GirlFarmer" else .24
            compatible = np.exp(-(np.maximum(contrast - .11, 0) / colour_band) ** 2)
            # Estimate the local cloth colour while rejecting single discoloured scan faces.
            weights = spatial * compatible
            if weights.sum() < 1e-5:
                pixels[y, x, :3] = guide
                continue
            edge = weights @ samples_rgb / weights.sum()
            deviation = np.linalg.norm(samples_rgb - edge, axis=1)
            weights *= np.exp(-(deviation / .16) ** 2)
            edge = weights @ samples_rgb / max(weights.sum(), 1e-6)
            mix = exp(-(distance[0] / .074) ** 2) * min(1., weights.sum() / 2.4)
            pixels[y, x, :3] = guide + mix * (edge - guide)

    material.use_nodes = True
    nodes = material.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = .7
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = packed_texture(material.name + "_BaseColor", pixels)
    nodes.active = texture
    material.node_tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])


def _rim_distances(graph, seeds, reach):
    distance = {i: 0. for i in seeds}
    frontier = [(0., i) for i in seeds]
    heapify(frontier)
    while frontier:
        d, i = heappop(frontier)
        if d > distance[i]:
            continue
        for other, length in graph[i]:
            candidate = d + length
            if candidate < distance.get(other, reach):
                distance[other] = candidate
                heappush(frontier, (candidate, other))
    return distance


def _rim_tangents(bm, rim, patch_index):
    normals = {}
    for vertex in rim:
        normal = sum((face.normal * loop.calc_angle()
                      for loop in vertex.link_loops for face in (loop.face,)
                      if face.material_index != patch_index), Vector())
        if normal.length_squared > 1e-8:
            normals[vertex.index] = normal.normalized()
    return normals


def _round_cuff_surface(name, torso, arm, bm, rim_distance, reach):
    """Fair the cuff in radial sections so the roll keeps its volume."""
    fit = ARM_FLANKS[name]
    mesh_to_world = torso.matrix_world
    to_local = mesh_to_world.inverted()
    tree = BVHTree.FromBMesh(bm)
    for side, sign in (("l", 1), ("r", -1)):
        elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
        wrist = arm.matrix_world @ arm.data.bones[f"hand_{side}"].head_local
        axis = (wrist - elbow).normalized()
        inward = Vector((-sign, 0., 0.))
        inward = (inward - axis * inward.dot(axis)).normalized()
        moved = {}
        for i, distance in rim_distance.items():
            vertex = bm.verts[i]
            world = mesh_to_world @ vertex.co
            offset = world - elbow
            station = offset.dot(axis)
            if not -6. < station < 11. or any(not edge.is_manifold for edge in vertex.link_edges):
                continue
            radial = offset - axis * station
            radius = radial.length
            if not fit.sleeve_radius * .6 < radius < fit.sleeve_radius * 1.45:
                continue
            unit = radial / radius
            if unit.dot(inward) < .24 or world.x * sign < abs(elbow.x) * .55:
                continue
            samples = []
            for shift in (-1.25, -.6, 0., .6, 1.25):
                origin = to_local @ (elbow + axis * (station + shift))
                for turn in (-.32, -.16, 0., .16, .32):
                    along_ring = (unit + axis.cross(unit) * turn).normalized()
                    hit, normal, _, _ = tree.ray_cast(origin, to_local.to_3x3() @ along_ring, fit.sleeve_radius * 1.55)
                    if hit is None or normal.dot(to_local.to_3x3() @ along_ring) < .28:
                        continue
                    length = (mesh_to_world @ hit - (elbow + axis * (station + shift))).length
                    if abs(length - radius) < 2.1:
                        samples.append(length)
            if len(samples) >= 9:
                mean = float(np.median(samples))
                taper = (1 - _ease(distance / reach)) * _ease((station + 6.) / 2.) * (1 - _ease((station - 7.) / 4.))
                pull = .84 * taper * max(-1., min(1., mean - radius))
                moved[vertex] = to_local @ (elbow + offset + unit * pull)
        for vertex, position in moved.items():
            vertex.co = position


def _fair_underarm_rim(name, torso, arm, patch_index):
    """Round the cut joins without relaxing the original mesh beyond a narrow fringe."""
    mesh = torso.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    rim = {vert for edge in bm.edges if _underarm_rim(edge, patch_index) for vert in edge.verts}
    assert rim, f"{name}: the underarm loft has no rim with the scan"
    bm.verts.ensure_lookup_table()
    bm.verts.index_update()
    bm.normal_update()
    patch = {v for f in bm.faces if f.material_index == patch_index for v in f.verts}
    normals = _rim_tangents(bm, rim, patch_index)
    reach = 5.8 if name == "BeardedFarmer" else 4.8
    hem = ARM_FLANKS[name].hem_z
    original = [v.co.copy() for v in bm.verts]
    graph = [[(e.other_vert(v).index, e.calc_length()) for e in v.link_edges] for v in bm.verts]
    area = [sum(face.calc_area() / len(face.verts) for face in v.link_faces) for v in bm.verts]
    fringe = {}
    rim_distance = _rim_distances(graph, {v.index for v in rim}, reach)
    for i, distance in rim_distance.items():
        vertex = bm.verts[i]
        height_fade = _ease((vertex.co.z - hem + .15) / 1.2)
        if name == "YoungFarmer":
            height_fade *= 1 - _young_knot_protection(torso.matrix_world @ vertex.co)
        amount = .58 * (1 - _ease(distance / reach)) * height_fade
        if amount > 0:
            local = _rim_distances(graph, {i}, reach)
            neighbours = [(bm.verts[j], exp(-2.3 * (d / reach) ** 2) * area[j]) for j, d in local.items()]
            tangent = Vector()
            if vertex in patch and vertex not in rim:
                anchors = [(j, n, exp(-2. * (local[j] / reach) ** 2) * max(0., .45 + n.dot(vertex.normal)) ** 2)
                           for j in local if (n := normals.get(j)) is not None]
                strength = sum(w for _, _, w in anchors)
                if strength:
                    tangent = sum((n * (n.dot(original[j] - original[i]) * w)
                                   for j, n, w in anchors), Vector()) / strength
                    if tangent.length > .95:
                        tangent.length = .95
                    tangent *= 1.05 * height_fade * (1 - _ease(distance / reach))
            fringe[vertex] = (amount, neighbours, tangent)
    for _ in range(8):
        bm.normal_update()
        displaced = {}
        for vertex, (amount, neighbours, tangent) in fringe.items():
            weighted = sum(((other.co - vertex.co) * w for other, w in neighbours), Vector())
            weight = sum(w for _, w in neighbours)
            if weight:
                smooth = weighted / weight
                normal = vertex.normal
                toward = smooth.lerp(normal * smooth.dot(normal), .42)
                offset = vertex.co - original[vertex.index] + toward * amount + tangent / 8.
                limit = 1.55 if vertex in patch else .9
                if offset.length > limit:
                    offset.length = limit
                displaced[vertex] = original[vertex.index] + offset
        for vertex, position in displaced.items():
            vertex.co = position
    bm.normal_update()
    _round_cuff_surface(name, torso, arm, bm, rim_distance, reach)
    bm.to_mesh(mesh)
    bm.free()


def smooth_underarm_normals(torso):
    """Smooth the normal field across the scan and loft, using distances along the surface."""
    mesh = torso.data
    slots = {i for i, material in enumerate(mesh.materials) if "_Underarm" in material.name}
    if not slots:
        return
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    bm.verts.index_update()
    rim = {v.index for e in bm.edges if e.is_manifold and sum(f.material_index in slots for f in e.link_faces) == 1
           for v in e.verts}
    assert rim, f"{torso.name}: no underarm normal join"
    patch = {v.index for f in bm.faces if f.material_index in slots for v in f.verts}
    reach = 7.
    graph = [[(e.other_vert(v).index, e.calc_length()) for e in v.link_edges] for v in bm.verts]
    areas = [sum(f.calc_area() / len(f.verts) for f in v.link_faces) for v in bm.verts]
    vertices = [v for v in bm.verts]
    distance = _rim_distances(graph, rim, reach)
    corner_normals = [n.vector.copy() for n in mesh.corner_normals]
    norms = [Vector() for _ in vertices]
    for loop, n in zip(mesh.loops, corner_normals):
        norms[loop.vertex_index] += n
    norms = [n.normalized() for n in norms]
    smoothed = {}
    for i, d in distance.items():
        if any(e.is_boundary for e in vertices[i].link_edges):
            continue
        band = reach if i in patch else reach * .69
        strength = .94 * (1 - _ease(d / band))
        if torso.name.startswith("SK_YoungFarmer_"):
            strength *= 1 - _young_knot_protection(torso.matrix_world @ vertices[i].co)
        if strength <= 0:
            continue
        local = _rim_distances(graph, {i}, band * .85)
        normal = sum((norms[j] * areas[j] * exp(-4. * (span / band) ** 2)
                      for j, span in local.items()), Vector())
        if normal.length_squared > 1e-10:
            smoothed[i] = norms[i].lerp(normal.normalized(), strength).normalized()
    bm.free()
    unchanged_edges = [(e.index, e.use_edge_sharp) for e in mesh.edges if not any(i in smoothed for i in e.vertices)]
    packed = mesh.attributes.get("custom_normal")
    unchanged_corners = [(loop.index, tuple(packed.data[loop.index].value)) for loop in mesh.loops
                         if packed and loop.vertex_index not in smoothed]
    mesh.normals_split_custom_set([smoothed.get(loop.vertex_index, n) for loop, n in zip(mesh.loops, corner_normals)])
    packed = mesh.attributes["custom_normal"].data
    for index, value in unchanged_corners:
        packed[index].value = value
    for index, sharp in unchanged_edges:
        if mesh.edges[index].use_edge_sharp != sharp:
            mesh.edges[index].use_edge_sharp = sharp


def rebuild_underarms(name, torso):
    arm = torso.find_armature()
    view_layer = bpy.context.view_layer
    active = view_layer.objects.active
    source = _weight_source(torso.data)
    original = torso.data.copy()
    tag = torso.data.attributes.new(_SCAN_FACE, "INT", "FACE")
    tag.data.foreach_set("value", np.arange(1, len(tag.data) + 1, dtype=np.int32))
    material = bpy.data.materials.new(f"M_{name}_Underarm")
    material.diffuse_color = (.53, .47, .32, 1)
    seal = bpy.data.materials.new("Temporary torso seal")
    _seal_torso(torso, seal)
    charts = []
    for side in "lr":
        cutter, chart = _underarm_cutter(name, torso, arm, side, material)
        charts.append(chart)
        modifier = torso.modifiers.new("Underarm repair", "BOOLEAN")
        modifier.object = cutter
        modifier.operation = "DIFFERENCE"
        modifier.solver = "EXACT"
        modifier.use_self = True
        modifier.material_mode = "TRANSFER"
        view_layer.objects.active = torso
        bpy.ops.object.modifier_move_up(modifier=modifier.name)
        bpy.ops.object.modifier_apply(modifier=modifier.name)
        mesh = cutter.data
        bpy.data.objects.remove(cutter, do_unlink=True)
        bpy.data.meshes.remove(mesh)
    view_layer.objects.active = active
    mesh = torso.data
    seal_index = list(mesh.materials).index(seal)
    _keep_local_cut(mesh, original, list(mesh.materials).index(material), seal_index)
    bpy.data.meshes.remove(original)
    mesh.materials.pop(index=seal_index)
    bpy.data.materials.remove(seal)
    slot = list(torso.data.materials).index(material)
    _arm_weights(name, torso, arm, slot, source)
    _fair_underarm_rim(name, torso, arm, slot)
    _paint_underarms(name, torso, slot, charts)
    print(f"{torso.name}: new underarm faces {sum(p.material_index == slot for p in torso.data.polygons)}")


# Trouser turn-ups that touch: the height range in cm that holds the whole web, and half the gap to open.
# The bearded farmer's are rebuilt by repair_cuff_bridge in blender_modular_farmer.py.
CUFF_WEBS = {
    "YoungFarmer": dict(z=(15., 31.), half=.25),
    "GirlFarmer": dict(z=(15., 27.5), half=.25),
}


def group_ids(obj, names):
    return {obj.vertex_groups[name].index for name in names if name in obj.vertex_groups}


def keep_groups(vertex, deform, remove, fallback):
    """Drop the weights of one side; a vertex left with nothing goes to the fallback group."""
    weights = {g: w for g, w in vertex[deform].items() if g not in remove and w > 0}
    total = sum(weights.values())
    vertex[deform].clear()
    if total < 1e-4:
        vertex[deform][fallback] = 1.
        return
    for group, weight in weights.items():
        vertex[deform][group] = weight / total


def loops_of(edges):
    """Connected sets of boundary edges."""
    pending = set(edges)
    while pending:
        edge = pending.pop()
        found = [edge]
        stack = list(edge.verts)
        while stack:
            for other in stack.pop().link_edges:
                if other in pending:
                    pending.remove(other)
                    found.append(other)
                    stack.extend(other.verts)
        yield found


def median_texel(bm, edges, image):
    """The UV and material of the rim face whose colour is the middle one of the rim, so a stray dark texel
    does not paint the whole cap."""
    uv = bm.loops.layers.uv.active
    width, height = image.size
    pixels = image.pixels[:]
    samples = []
    for face in {f for e in edges for f in e.link_faces}:
        texel = sum((loop[uv].uv for loop in face.loops), Vector((0., 0.))) / len(face.loops)
        at = 4 * (int(texel.y * height) % height * width + int(texel.x * width) % width)
        samples.append((sum(pixels[at:at + 3]), len(samples), texel, face.material_index))
    return sorted(samples)[len(samples) // 2][2:]


def cap(bm, edges, texel, material):
    """Close a hole, painted with a single texel."""
    uv = bm.loops.layers.uv.active
    result = bmesh.ops.triangle_fill(bm, edges=edges, use_beauty=True, use_dissolve=False)
    faces = [item for item in result["geom"] if isinstance(item, bmesh.types.BMFace)]
    if not faces:
        faces = bmesh.ops.holes_fill(bm, edges=[e for e in edges if e.is_valid and e.is_boundary], sides=0)["faces"]
    for face in faces:
        face.material_index = material
        face.smooth = True
        for loop in face.loops:
            loop[uv].uv = texel
    bmesh.ops.recalc_face_normals(bm, faces=list({f for face in faces for e in face.edges for f in e.link_faces}))
    return len(faces)


def weld_rim(bm, edges):
    """Join the vertices a texture seam split, so a rim reads as a loop."""
    vertices = list({v for e in edges for v in e.verts})
    bmesh.ops.remove_doubles(bm, verts=vertices, dist=2e-3)


def new_rim(bm, before):
    return [e for e in bm.edges if e.is_boundary and midpoint_key(e) not in before]


def midpoint_key(edge):
    return tuple(round(c, 3) for c in (edge.verts[0].co + edge.verts[1].co) / 2)


def cut_cuff_web(legs, z, half):
    nodes = legs.data.materials[0].node_tree.nodes
    image = next(node.image for node in nodes if node.type == "TEX_IMAGE" and node.image)
    bm = bmesh.new()
    bm.from_mesh(legs.data)
    low, high = z
    before = {midpoint_key(e) for e in bm.edges if e.is_boundary}
    for x in (-half, half):
        faces = [f for f in bm.faces if all(low < v.co.z < high for v in f.verts)
                 and min(v.co.x for v in f.verts) < x < max(v.co.x for v in f.verts)]
        geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges}) + faces
        bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-5, plane_co=(x, 0, 0), plane_no=(1, 0, 0))
    web = [f for f in bm.faces if low < f.calc_center_median().z < high and abs(f.calc_center_median().x) < half]
    assert web, f"{legs.name}: no cuff web found"
    bmesh.ops.delete(bm, geom=web, context="FACES")
    made = 0
    for sign in (-1, 1):
        rim = [e for e in new_rim(bm, before)
               if all(abs(v.co.x - sign * half) < 2e-3 and low - 1 < v.co.z < high + 1 for v in e.verts)]
        weld_rim(bm, rim)
        rim = [e for e in new_rim(bm, before) if all(abs(v.co.x - sign * half) < 3e-3 for v in e.verts)]
        texel, material = median_texel(bm, rim, image)
        for loop in loops_of(rim):
            if len(loop) > 2:
                made += cap(bm, [e for e in loop if e.is_valid and e.is_boundary], texel, material)
    # Neither turn-up may follow the other leg.
    deform = bm.verts.layers.deform.active
    for side, other, sign in (("l", "r", 1), ("r", "l", -1)):
        remove = group_ids(legs, [f"{bone}_{other}" for bone in ("thigh", "calf", "foot", "ball")])
        calf = legs.vertex_groups[f"calf_{side}"].index
        for vertex in bm.verts:
            if low < vertex.co.z < high and vertex.co.x * sign > 0 and remove & set(vertex[deform].keys()):
                keep_groups(vertex, deform, remove, calf)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(legs.data)
    bm.free()
    legs.data.update()
    print(f"{legs.name} cuff web: cut {len(web)} faces, capped with {made}", flush=True)


def apply(name, parts):
    if name in CUFF_WEBS:
        cut_cuff_web(parts["Legs"], **CUFF_WEBS[name])
    if name in ARM_FLANKS:
        rebuild_underarms(name, parts["Torso"])
