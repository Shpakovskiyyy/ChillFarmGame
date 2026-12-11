"""Splice the YoungFarmer's reflected -X hand into the +X wrist."""
from types import SimpleNamespace

import bmesh
import numpy as np
from mathutils import Matrix, Vector

from farmer_hands import cut_wrist, orient_new_faces, periodic, remove_hand, ring_angles, zipper
from tripo_rig import blend


def wrist_frame(positions, side, collar_offset):
    along = (positions[f'hand_{side}'] - positions[f'lowerarm_{side}']).normalized()
    front = Vector((0, -1, 0))
    front = (front - along * front.dot(along)).normalized()
    across = front.cross(along) * (1 if side == 'l' else -1)
    wrist = SimpleNamespace(along=along, origin=positions[f'hand_{side}'] + along * (-1.65 + collar_offset))

    def anchor(points):
        lengths = [(p - points[i - 1]).length for i, p in enumerate(points)]
        wrist.centre = sum(((p + points[i - 1]) * length for i, (p, length) in
                            enumerate(zip(points, lengths))), Vector()) / (2 * sum(lengths))

    def xyz(point):
        delta = point - wrist.centre
        return Vector((delta.dot(across), delta.dot(along), delta.dot(front)))

    wrist.anchor, wrist.xyz = anchor, xyz
    return wrist, Matrix((across, along, front)).transposed()


def mirror_hand(body, positions):
    mesh = body.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    uv = bm.loops.layers.uv.active
    # Offset the corresponding wrist cuts by half a collar width on each arm.
    donor, donor_basis = wrist_frame(positions, 'r', .45)
    target, target_basis = wrist_frame(positions, 'l', -.45)
    original_bad_edges = sum(not edge.is_manifold for edge in bm.edges)
    donor_ring, _, donor_faces = cut_wrist(bm, donor, set())
    target_ring, target_edges, target_faces = cut_wrist(bm, target, set())
    remove_hand(bm, target_edges, target_faces)
    donor_ring, donor_angles = ring_angles(donor_ring, donor)
    target_ring, target_angles = ring_angles(target_ring, target)
    target_profile = periodic([tuple(v.co) for v in target_ring], target_angles, donor_angles)
    mirror = target_basis @ donor_basis.transposed()
    seat = target.centre + target.along * .9
    donor_points = [seat + mirror @ (v.co - donor.centre) for v in donor_ring]
    offsets = [Vector(p) + target.along * .9 - q for p, q in zip(target_profile, donor_points)]

    vertices = sorted({v for f in donor_faces for v in f.verts}, key=lambda v: (v.index, tuple(v.co)))
    local = np.asarray([tuple(donor.xyz(v.co)) for v in vertices])
    angles = np.arctan2(local[:, 2], local[:, 0])
    shifts = periodic([tuple(d) for d in offsets], donor_angles, angles)
    copies = {}
    for v, shift, distance in zip(vertices, shifts, local[:, 1]):
        point = seat + mirror @ (v.co - donor.centre)
        copies[v] = bm.verts.new(point + Vector(shift) * (1 - blend(distance / 4.0)))
    for v, point, offset in zip(donor_ring, donor_points, offsets):
        copies[v].co = point + offset

    faces = []
    for original in sorted(donor_faces, key=lambda f: f.index):
        old_loops = list(reversed(original.loops))
        copied = bm.faces.new([copies[loop.vert] for loop in old_loops])
        for loop, old in zip(copied.loops, old_loops):
            loop[uv].uv = old[uv].uv
        copied.material_index, copied.smooth = original.material_index, original.smooth
        faces.append(copied)
    mirrored_ring = [copies[v] for v in donor_ring]
    collar = set(zipper(bm, target_ring, target_angles, mirrored_ring, donor_angles))
    ring_set = set(mirrored_ring)
    for face in collar:
        boundary = [v for v in face.verts if v in ring_set]
        if len(boundary) != 2:
            boundary = [v for v in face.verts if v not in ring_set]
        edge = bm.edges.get(boundary)
        adjacent = next(f for f in edge.link_faces if f not in collar)
        edge_uv = {loop.vert: loop[uv].uv.copy() for loop in adjacent.loops if loop.vert in boundary}
        a, b = boundary
        segment = b.co - a.co
        # Sample the boundary edge so the collar cannot cross atlas islands.
        for loop in face.loops:
            t = min(1., max(0., (loop.vert.co - a.co).dot(segment) / segment.length_squared))
            loop[uv].uv = edge_uv[a].lerp(edge_uv[b], t)
        face.smooth = True
        face.material_index = adjacent.material_index
    orient_new_faces(target_ring, set(faces) | collar)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    seam = set(target_ring + mirrored_ring)
    assert all(e.is_manifold and e.is_contiguous for v in seam for e in v.link_edges), 'Open or reversed wrist weld'
    assert sum(not edge.is_manifold for edge in bm.edges) <= original_bad_edges, 'Mirror introduced open edges'
    print(f'MIRROR {body.name}: {len(faces)} copied faces, {len(target_ring)} + {len(donor_ring)} wrist edges welded')
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
