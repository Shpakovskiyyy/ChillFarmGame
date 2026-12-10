"""Cut apart surfaces the scan fused: forearm to waist (a membrane that stretches into a plate when the arm
swings) and one trouser turn-up to the other (a web that stretches between the legs).

Both run on the unsmoothed parts in the reference pose, before farmer_parts.smooth_sections.
"""
from math import radians

import bmesh
from mathutils import Matrix, Vector

# Trouser turn-ups that touch: the height range in cm that holds the whole web, and half the gap to open.
CUFF_WEBS = {
    "YoungFarmer": dict(z=(15., 31.), half=.25),
    "GirlFarmer": dict(z=(15., 27.5), half=.25),
}
ARM_PLATES = {"YoungFarmer", "GirlFarmer", "BeardedFarmer"}
# A face belongs to an arm membrane when swinging the upper arm this far stretches one of its edges to more than
# STRETCH times its rest length and past LONG cm.
SWING = 50.
STRETCH = 2.2
LONG = 3.


def group_ids(obj, names):
    return {obj.vertex_groups[name].index for name in names if name in obj.vertex_groups}


def share(vertex, deform, groups):
    weights = vertex[deform]
    total = sum(weights.values())
    return sum(w for g, w in weights.items() if g in groups) / total if total else 0.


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


def cap(bm, edges):
    """Close a hole, painted with the single texel and material of the surface it was cut from."""
    uv = bm.loops.layers.uv.active
    donor = max((f for e in edges for f in e.link_faces), key=lambda f: f.calc_area())
    texel = sum((loop[uv].uv for loop in donor.loops), Vector((0., 0.))) / len(donor.loops)
    material = donor.material_index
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


def stretched(bm, deform, arm, side, groups):
    bone = arm.data.bones[f"upperarm_{side}"]
    head = arm.matrix_world @ bone.head_local
    found = set()
    for angle in (SWING, -SWING):
        turn = Matrix.Rotation(radians(angle), 3, "X")
        posed = {v: v.co.lerp(head + turn @ (v.co - head), share(v, deform, groups)) for v in bm.verts}
        for edge in bm.edges:
            a, b = edge.verts
            length = (posed[a] - posed[b]).length
            if length > LONG and length > STRETCH * max(edge.calc_length(), .3):
                found.update(edge.link_faces)
    return found


def side_width(body, point):
    """How far out the untouched flank reaches next to a point."""
    for reach in (2., 3.5, 6., 10.):
        near = [abs(co.x) for co in body if abs(co.y - point.y) < reach and abs(co.z - point.z) < reach
                and co.x * point.x > 0]
        if near:
            return max(near)
    return abs(point.x)


def cut_arm_plates(arm, torso):
    """Tear each membrane off the arm and fold it back onto the flank, where it closes the side of the shirt."""
    bm = bmesh.new()
    bm.from_mesh(torso.data)
    deform = bm.verts.layers.deform.active
    every = {g.index for g in torso.vertex_groups}
    report = []
    for side in "lr":
        groups = group_ids(torso, [f"{bone}_{side}" for bone in ("upperarm", "lowerarm", "hand")])
        upper = arm.matrix_world @ arm.data.bones[f"upperarm_{side}"].head_local
        elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
        # Only below the elbow height plus a little: the armpit above it stretches by design.
        ceiling = elbow.z + (upper.z - elbow.z) * .2
        web = {f for f in stretched(bm, deform, arm, side, groups) if f.calc_center_median().z < ceiling}
        if not web:
            continue
        seam = [e for e in bm.edges if any(f in web for f in e.link_faces)
                and any(f not in web and all(share(v, deform, groups) > .5 for v in f.verts) for f in e.link_faces)]
        before = {midpoint_key(e) for e in bm.edges if e.is_boundary}
        bmesh.ops.split_edges(bm, edges=seam)
        flap = list({v for f in web for v in f.verts})
        body = [v.co.copy() for v in bm.verts
                if abs(v.co.z - ceiling) < 25 and share(v, deform, groups) < .02 and all(f not in web for f in v.link_faces)]
        pelvis = torso.vertex_groups["spine_01"].index
        for vertex in flap:
            keep_groups(vertex, deform, groups, pelvis)
        moved = set()
        for vertex in flap:
            width = side_width(body, vertex.co)
            if abs(vertex.co.x) > width:
                vertex.co.x = width * (1 if vertex.co.x > 0 else -1)
                moved.add(vertex)
        for _ in range(8):
            bmesh.ops.smooth_vert(bm, verts=list(moved), factor=.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
        # The holes left on the arm: weld their rims and close them.
        rim = [e for e in new_rim(bm, before) if all(f not in web for f in e.link_faces)]
        weld_rim(bm, rim)
        rim = [e for e in new_rim(bm, before) if all(f.is_valid and f not in web for f in e.link_faces)]
        limb = torso.vertex_groups[f"lowerarm_{side}"].index
        for vertex in {v for e in rim for v in e.verts}:
            keep_groups(vertex, deform, every - groups, limb)
        made = sum(cap(bm, [e for e in loop if e.is_valid and e.is_boundary])
                   for loop in loops_of(rim) if len(loop) > 2)
        report.append(f"{side}: folded {len(web)} faces, moved {len(moved)} vertices, capped the arm with {made}")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(torso.data)
    bm.free()
    torso.data.update()
    print(f"{torso.name} arm membrane " + "; ".join(report), flush=True)


def cut_cuff_web(legs, z, half):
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
        for loop in loops_of(rim):
            if len(loop) > 2:
                made += cap(bm, [e for e in loop if e.is_valid and e.is_boundary])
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


def apply(name, arm, parts):
    if name in ARM_PLATES:
        cut_arm_plates(arm, parts["Torso"])
    if name in CUFF_WEBS:
        cut_cuff_web(parts["Legs"], **CUFF_WEBS[name])
