"""Roll the forearms and hands of a built farmer so the palms face the body in the rest pose.

The scans are posed palms forward, but the Manny and KayKit clips copy bone rotations from a rest pose whose
palms face the body; palms-forward geometry turns up as soon as an arm swings forward.
Only geometry rolls (vertices and the hand tool sockets): hand and arm bones keep their orientation,
because rolling a bone together with its skin changes nothing on screen.
"""
from math import atan2

import bmesh
from mathutils import Matrix, Vector
from mathutils.geometry import barycentric_transform

# Share of the elbow-to-wrist length over which the twist eases in. Everything past the end, the wrist cut
# included, turns as one rigid piece.
TWIST_RANGE = (0., .86)
# The decimated scan's long slivers fold into creases when twisted: edges in the twisted stretch are split to
# at most this long first, and the result is relaxed.
EDGE_LENGTH = .55
# Relaxing keeps the volume (Taubin) and starts at this share of the forearm, past the shirt cuff.
RELAX_FROM = {"YoungFarmer": .2, "GirlFarmer": .18, "BeardedFarmer": .22, "Fisher": .22, "Carpenter": .27}
# A sleeve down to the wrist collapses when twisted: its arm stays as scanned, and the new hand's collar
# turns from the scanned wrist ring to the rolled palm.
SLEEVED = {"Beekeeper"}
RELAX_PASSES = 12


def forearm(arm, side):
    elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
    wrist = arm.matrix_world @ arm.data.bones[f"hand_{side}"].head_local
    return elbow, wrist


def palm_direction(arm, side):
    """The rest-pose palm normal after the roll: toward the body, square to the forearm."""
    elbow, wrist = forearm(arm, side)
    along = (wrist - elbow).normalized()
    inward = Vector((-1 if wrist.x > 0 else 1, 0, 0))
    return (inward - along * inward.dot(along)).normalized()


def roll_angle(arm, side):
    """Signed angle about the forearm from the scanned palm direction (forward) to the new one."""
    elbow, wrist = forearm(arm, side)
    along = (wrist - elbow).normalized()
    front = Vector((0, -1, 0))
    front = (front - along * front.dot(along)).normalized()
    target = palm_direction(arm, side)
    return atan2(front.cross(target).dot(along), front.dot(target))


def smoothstep(value):
    value = min(1., max(0., value))
    return value * value * (3 - 2 * value)


def arm_share(vertex, deform, groups):
    weights = vertex[deform]
    total = sum(weights.values())
    return sum(w for g, w in weights.items() if g in groups) / total if total else 0.


def refine(bm, deform, groups, along_share):
    """Split long edges of the stretch that twists."""
    for _ in range(4):
        edges = [e for e in bm.edges if e.calc_length() > EDGE_LENGTH
                 and all(arm_share(v, deform, groups) > .02 for v in e.verts)
                 and -.05 < along_share((e.verts[0].co + e.verts[1].co) / 2) < .95]
        if not edges:
            break
        faces = {f for e in edges for f in e.link_faces}
        bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1)
        bmesh.ops.triangulate(bm, faces=[f for f in faces if f.is_valid and len(f.verts) > 3])


def relax(bm, strength):
    """Volume-keeping smoothing; scan vertices split at UV seams move together."""
    welded = {}
    for vertex in bm.verts:
        welded.setdefault(tuple(round(c, 4) for c in vertex.co), []).append(vertex)
    key = {v: k for k, group in welded.items() for v in group}
    neighbours = {}
    for edge in bm.edges:
        a, b = (key[v] for v in edge.verts)
        if a != b:
            neighbours.setdefault(a, set()).add(b)
            neighbours.setdefault(b, set()).add(a)
    amounts = {k: strength(Vector(k)) for k in welded if k in neighbours}
    amounts = {k: a for k, a in amounts.items() if a > 0}
    position = {k: group[0].co.copy() for k, group in welded.items()}
    for _ in range(RELAX_PASSES):
        for factor in (.5, -.52):
            moved = {k: position[k] + (sum((position[n] for n in neighbours[k]), Vector()) / len(neighbours[k])
                                       - position[k]) * (factor * amount) for k, amount in amounts.items()}
            position.update(moved)
    for k in amounts:
        for vertex in welded[k]:
            vertex.co = position[k]
    return {v for k in amounts for v in welded[k]}


def smooth_normals(bm):
    """Angle-weighted normals shared by every vertex at one position."""
    normals = {}
    for face in bm.faces:
        face.normal_update()
        for loop in face.loops:
            key = tuple(round(c, 4) for c in loop.vert.co)
            normals[key] = normals.get(key, Vector()) + face.normal * loop.calc_angle()
    return {key: value.normalized() for key, value in normals.items()}


def corner_normal(point, reference):
    vertices, normals = reference
    nearest = min(range(len(vertices)), key=lambda i: (vertices[i] - point).length_squared)
    if (vertices[nearest] - point).length_squared < 1e-10 or len(vertices) != 3:
        return normals[nearest]
    return barycentric_transform(point, *vertices, *normals).normalized()


def roll_forearm(arm, torso, side, relax_from):
    elbow, wrist = forearm(arm, side)
    length = (wrist - elbow).length
    along = (wrist - elbow) / length
    angle = roll_angle(arm, side)
    groups = {torso.vertex_groups[name].index for name in (f"lowerarm_{side}", f"hand_{side}")}
    to_world = torso.matrix_world
    to_local = to_world.inverted()
    mesh = torso.data
    references = [([mesh.vertices[i].co.copy() for i in p.vertices],
                   [mesh.corner_normals[i].vector.copy() for i in p.loop_indices]) for p in mesh.polygons]

    def along_share(co):
        return (to_world @ co - elbow).dot(along) / length

    bm = bmesh.new()
    bm.from_mesh(mesh)
    origin = bm.faces.layers.int.new("farmer_roll_face")
    for face in bm.faces:
        face[origin] = face.index
    deform = bm.verts.layers.deform.active
    refine(bm, deform, groups, along_share)

    start, end = TWIST_RANGE
    shares = {v: arm_share(v, deform, groups) for v in bm.verts}
    rest = {v: v.co.copy() for v in bm.verts}
    twisted = {}
    for vertex, share in shares.items():
        point = to_world @ vertex.co
        ramp = smoothstep(((point - elbow).dot(along) / length - start) / (end - start))
        if share > 0 and ramp > 0:
            rotation = Matrix.Rotation(angle * ramp * share, 3, along)
            twisted[vertex] = to_local @ (wrist + rotation @ (point - wrist))
    assert twisted, f"{torso.name}: no vertices on forearm {side}"
    for vertex, co in twisted.items():
        vertex.co = co
    arm_keys = {tuple(round(c, 4) for c in v.co) for v, share in shares.items() if share > .6}

    def strength(co):
        if tuple(round(c, 4) for c in co) not in arm_keys:
            return 0.
        s = along_share(co)
        return smoothstep((s - relax_from) / .12) * (1 - smoothstep((s - .95) / .1))

    changed = set(twisted) | relax(bm, strength)
    smoothed = smooth_normals(bm)
    normals = []
    for face in bm.faces:
        reference = references[face[origin]]
        for loop in face.loops:
            if loop.vert in changed:
                normals.append(smoothed[tuple(round(c, 4) for c in loop.vert.co)])
            else:
                normals.append(corner_normal(rest[loop.vert], reference))
    bm.faces.layers.int.remove(origin)
    bm.to_mesh(mesh)
    bm.free()
    mesh.normals_split_custom_set(normals)
    mesh.update()
    return angle, along, wrist


def roll_socket(socket, angle, along, wrist):
    """Turn a hand socket with the hand, so a held tool still crosses the palm."""
    rotation = Matrix.Rotation(angle, 3, along)
    socket["location"] = [round(c, 4) for c in wrist + rotation @ (Vector(socket["location"]) - wrist)]
    socket["axes"] = {axis: [round(c, 4) for c in rotation @ Vector(value)] for axis, value in socket["axes"].items()}


def apply(arm, torso, manifest, name):
    sockets = {s["name"]: s for s in manifest["sockets"]}
    for side in "rl":
        if name in SLEEVED:
            elbow, wrist = forearm(arm, side)
            angle, along = roll_angle(arm, side), (wrist - elbow).normalized()
        else:
            angle, along, wrist = roll_forearm(arm, torso, side, RELAX_FROM[name])
        roll_socket(sockets[f"hand_{side}_tool"], angle, along, wrist)
        print(f"{torso.name} {side}: forearm rolled {angle * 57.29578:.1f} degrees", flush=True)
