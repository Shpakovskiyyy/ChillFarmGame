"""TRIAL: give a Tripo mesh's own hands the farmers' fifteen finger bones per side, and fit the tool grip.

Fingertips are found as the far ends of the hand measured along the surface; each finger runs from its tip down to
where it joins another part of the hand. The fingers are then posed onto a reference farmer's finger directions and
baked, so every finger bone has the same rest rotation as on the other farmers and the shared grip pose applies.
"""
import heapq
from math import inf, radians

import bpy
import numpy as np
from mathutils import Matrix, Vector

import farmer_grip
from farmer_hand_master import DIGITS, bone_name, smoothstep
from farmer_hands import Fit, Wrist

# A branch shorter than this is a knuckle or a lump, not a finger. cm
MIN_FINGER = 2.0
# Wrist to middle knuckle on the master hand, which the grip search is scaled for. cm
MASTER_PALM = 11.3
# Along each finger from the web: the two joints, as shares of the free length.
JOINT_SHARES = (.30, .66)
# How far under the web the first joint sits, as a share of the free length.
ROOT_DEPTH = {"thumb": .45, "other": .18}


def welded_graph(mesh):
    """Neighbours by position, so a UV seam does not cut the hand apart."""
    keys, index = {}, []
    for v in mesh.vertices:
        index.append(keys.setdefault(tuple(round(c, 4) for c in v.co), len(keys)))
    points = [None] * len(keys)
    for v, i in zip(mesh.vertices, index):
        points[i] = v.co.copy()
    near = [set() for _ in keys]
    for edge in mesh.edges:
        a, b = (index[i] for i in edge.vertices)
        if a != b:
            near[a].add(b)
            near[b].add(a)
    return index, points, near


def hand_region(points, near, wrist, along):
    """Vertices past the wrist, connected to the farthest one."""
    def past(i):
        offset = points[i] - wrist
        return offset.dot(along) > 0 and offset.length < 26

    far = max((i for i in range(len(points)) if past(i)), key=lambda i: (points[i] - wrist).dot(along))
    region, queue = {far}, [far]
    while queue:
        for j in near[queue.pop()]:
            if j not in region and past(j):
                region.add(j)
                queue.append(j)
    return region


def surface_distance(points, near, region):
    start = {i for i in region if any(j not in region for j in near[i])}
    distance = {i: inf for i in region}
    heap = [(0., i) for i in start]
    for _, i in heap:
        distance[i] = 0.
    heapq.heapify(heap)
    while heap:
        d, i = heapq.heappop(heap)
        if d > distance[i]:
            continue
        for j in near[i]:
            if j in region and d + (points[j] - points[i]).length < distance[j]:
                distance[j] = d + (points[j] - points[i]).length
                heapq.heappush(heap, (distance[j], j))
    return distance


def split_fingers(near, distance, minimum=MIN_FINGER):
    """Sweep from the far ends towards the wrist; a branch is a finger until it meets another."""
    parent, branch, fingers = {}, {}, []

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i in sorted(distance, key=distance.get, reverse=True):
        level = distance[i]
        parent[i] = i
        branch[i] = {"peak": level, "members": [i], "palm": False}
        for j in near[i]:
            if j not in parent:
                continue
            a, b = root(i), root(j)
            if a == b:
                continue
            first, second = branch[a], branch[b]
            long = [x for x in (first, second) if not x["palm"] and x["peak"] - level > minimum]
            joins = first["palm"] or second["palm"] or len(long) == 2
            if joins:
                fingers.extend({"peak": x["peak"], "web": level, "members": list(x["members"])} for x in long)
            parent[b] = a
            first["members"] += second["members"]
            first["peak"] = max(first["peak"], second["peak"])
            first["palm"] = joins
    return fingers


def centre(points, ids):
    return sum((points[i] for i in ids), Vector()) / len(ids)


def finger_chains(points, distance, fingers, frame):
    assert len(fingers) == 5, "found %d fingers: %s" % (
        len(fingers), [(round(f["peak"], 1), round(f["web"], 1)) for f in fingers])
    for finger in fingers:
        finger["tip"] = centre(points, [i for i in finger["members"] if distance[i] > finger["peak"] - .5])
    thumb = min(fingers, key=lambda f: f["web"])
    rest = sorted((f for f in fingers if f is not thumb), key=lambda f: f["tip"].dot(frame.across), reverse=True)
    named = dict(zip(("thumb", "index", "middle", "ring", "pinky"), [thumb] + rest))
    for name, finger in named.items():
        web, length = finger["web"], finger["peak"] - finger["web"]

        def section(share):
            level = web + share * length
            ids = [i for i in finger["members"] if abs(distance[i] - level) < .5]
            return centre(points, ids or finger["members"])

        base = section(.08)
        middle = [section(share) for share in JOINT_SHARES]
        down = (base - middle[0]).normalized()
        depth = ROOT_DEPTH.get(name, ROOT_DEPTH["other"]) * length
        finger["joints"] = [base + down * depth, *middle, finger["tip"]]
        finger["radius"] = sum((points[i] - base).length for i in finger["members"]
                               if abs(distance[i] - web - .08 * length) < .5) / max(1, sum(
                                   abs(distance[i] - web - .08 * length) < .5 for i in finger["members"]))
        finger["web_at"] = (base - finger["joints"][0]).length
    return named


def along_chain(point, joints):
    """(distance from the chain, arc length of the nearest point); the ends continue straight."""
    best, travelled = None, 0.
    for k, (a, b) in enumerate(zip(joints, joints[1:])):
        axis = b - a
        t = (point - a).dot(axis) / axis.length_squared
        clamped = min(max(t, 0.), 1.)
        gap = (point - a - axis * clamped).length
        if best is None or gap < best[0]:
            free = t if (k == 0 and t < 0) or (k == 2 and t > 1) else clamped
            best = gap, travelled + free * axis.length
        travelled += axis.length
    return best


def finger_weights(points, near, distance, named):
    """Per welded vertex: {(digit, section): weight}; what is left over belongs to the hand."""
    member = {i: name for name, finger in named.items() for i in finger["members"]}
    weights, owner = {}, {}
    for i, level in distance.items():
        name = member.get(i)
        if name is None:
            gap, name = min((along_chain(points[i], f["joints"])[0], n) for n, f in named.items())
            if gap > 1.35 * named[name]["radius"] or level < named[name]["web"] - 1.4:
                continue
        finger = named[name]
        _, s = along_chain(points[i], finger["joints"])
        lengths = [(b - a).length for a, b in zip(finger["joints"], finger["joints"][1:])]
        base = float(smoothstep((s - finger["web_at"] + 1.2) / 2.2))
        middle = float(smoothstep((s - lengths[0] + .7) / 1.4))
        tip = float(smoothstep((s - lengths[0] - lengths[1] + .6) / 1.2))
        owner[i] = name
        weights[i] = np.array((base * (1 - middle), base * middle * (1 - tip), base * middle * tip))
    for _ in range(3):
        smoothed = {}
        for i, w in weights.items():
            same = [weights[j] if owner.get(j) == owner[i] else np.zeros(3) for j in near[i]]
            smoothed[i] = .6 * w + .4 * np.mean(same, axis=0)
        weights = smoothed
    return {i: {(owner[i], k + 1): float(w[k]) for k in range(3) if w[k] > 1e-4} for i, w in weights.items()}


def skin_hand(torso, side, index, region, distance, weights, wrist, along):
    hand = torso.vertex_groups[f"hand_{side}"]
    groups = {(digit, k): torso.vertex_groups.new(name=bone_name(digit, k, side))
              for digit in DIGITS for k in range(1, 4)}
    for v in torso.data.vertices:
        i = index[v.index]
        if i not in region:
            continue
        # Past the wrist crease the hand moves as one piece, fading in from the forearm's own weights.
        solid = float(smoothstep(((v.co - wrist).dot(along) - .5) / 3.0))
        old = {torso.vertex_groups[g.group].name: g.weight for g in v.groups}
        new = {name: w * (1 - solid) for name, w in old.items()}
        fingers = weights.get(i, {})
        taken = min(1., sum(fingers.values()))
        new[hand.name] = new.get(hand.name, 0.) + solid * (1 - taken)
        for key, w in fingers.items():
            new[groups[key].name] = solid * w
        top = sorted(new.items(), key=lambda kv: -kv[1])[:4]
        total = sum(w for _, w in top)
        for name in old:
            torso.vertex_groups[name].remove([v.index])
        for name, w in top:
            if w > 1e-5:
                torso.vertex_groups[name].add([v.index], w / total, "REPLACE")


def add_bones(arm, chains, axes):
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    for side, named in chains.items():
        for digit in DIGITS:
            parent = arm.data.edit_bones[f"hand_{side}"]
            joints = named[digit]["joints"]
            for k in range(3):
                name = bone_name(digit, k + 1, side)
                bone = arm.data.edit_bones.new(name)
                bone.head = joints[k]
                bone.tail = joints[k] + axes[name].col[1] * (joints[k + 1] - joints[k]).length
                bone.align_roll(axes[name].col[2])
                bone.parent, bone.use_connect = parent, False
                parent = bone
    bpy.ops.object.mode_set(mode="OBJECT")


def reference_axes(path):
    """name -> 3x3 rest rotation of every finger bone on a finished farmer."""
    with bpy.data.libraries.load(str(path), link=False) as (_, target):
        target.armatures = ["Armature"]
    data, = target.armatures
    axes = {bone_name(d, k, s): data.bones[bone_name(d, k, s)].matrix_local.to_3x3().copy()
            for s in "lr" for d in DIGITS for k in range(1, 4)}
    bpy.data.armatures.remove(data)
    return axes


def match_rest(arm, torso, axes):
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode="POSE")
    for name, rotation in axes.items():                       # parents come first within each chain
        bpy.context.view_layer.update()
        pose = arm.pose.bones[name]
        now = pose.matrix.to_3x3()
        swing = now.col[1].rotation_difference(rotation.col[1]).to_matrix()
        head = pose.matrix.translation.copy()
        pose.matrix = Matrix.Translation(head) @ (swing @ now).to_4x4()
    bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.context.view_layer.objects.active = torso
    bpy.ops.object.modifier_apply(modifier=next(m.name for m in torso.modifiers if m.type == "ARMATURE"))
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode="EDIT")
    for name, rotation in axes.items():
        arm.data.edit_bones[name].align_roll(rotation.col[2])
    bpy.ops.object.mode_set(mode="OBJECT")
    torso.modifiers.new("Armature", "ARMATURE").object = arm
    worst = max((arm.data.bones[n].matrix_local.to_3x3().col[i] - r.col[i]).length
                for n, r in axes.items() for i in range(3))
    print("FINGERS worst rest-axis error against the reference farmer: %.5f" % worst)
    assert worst < .01


def tag_hands(torso, regions, index):
    tags = torso.data.attributes.new("farmer_hand", "INT", "FACE")
    for face in torso.data.polygons:
        for side, label in (("l", 1), ("r", 2)):
            if all(index[i] in regions[side] for i in face.vertices):
                tags.data[face.index].value = label


def clear_index_web(arm, torso, manifest, axe, tool, grips, clearance):
    """Ease the index curl if the exact grip check finds a fold at its web."""
    for side, initial in clearance.items():
        if initial[3] == 0:
            continue
        first = grips[side]['index'][0]
        old = first[0]
        for degrees in (3, 6, 9):
            first[0] = old - radians(degrees)
            farmer_grip.apply_grip(arm, grips)
            candidate = farmer_grip.grip_clearance(torso, manifest, axe, tool)[side]
            if candidate[1] == 0 and candidate[3] == 0 and candidate[2] >= initial[2]:
                clearance[side] = candidate
                break
        else:
            first[0] = old
            farmer_grip.apply_grip(arm, grips)
    assert all(stats[1] == stats[3] == 0 for stats in clearance.values()), clearance


def apply(arm, torso, manifest, reference_blend, check_grip=False):
    """Run after farmer_palms has rolled the hands. Adds bones and weights, and moves the hand sockets into the
    grip. Returns the grip rotations."""
    index, points, near = welded_graph(torso.data)
    chains, frames, regions, work = {}, {}, {}, {}
    for side in "lr":
        elbow = arm.data.bones[f"lowerarm_{side}"].head_local.copy()
        wrist = arm.data.bones[f"hand_{side}"].head_local.copy()
        along = (wrist - elbow).normalized()
        frame = Wrist(arm, torso, side, Fit(1., 0.))
        region = hand_region(points, near, wrist - along * 1.65, along)
        distance = surface_distance(points, near, region)
        candidates = split_fingers(near, distance, .55)
        candidates.sort(key=lambda f: f["peak"] - f["web"], reverse=True)
        print(f"FINGER CANDIDATES {torso.name}/{side}: "
              f"{[(round(f['peak'], 2), round(f['web'], 2)) for f in candidates[:12]]}", flush=True)
        chains[side] = finger_chains(points, distance, candidates[:5], frame)
        scale = (chains[side]["middle"]["joints"][0] - wrist).length / MASTER_PALM
        frames[side] = Wrist(arm, torso, side, Fit(scale, 0.))
        regions[side] = region
        work[side] = distance, wrist, along
        print("FINGERS %s: %d hand vertices, scale %.2f, lengths %s" % (
            side, len(region), scale, {n: round(f["peak"] - f["web"], 1) for n, f in chains[side].items()}))
    tag_hands(torso, regions, index)
    for side in "lr":
        distance, wrist, along = work[side]
        weights = finger_weights(points, near, distance, chains[side])
        skin_hand(torso, side, index, regions[side], distance, weights, wrist, along)
    axes = reference_axes(reference_blend)
    add_bones(arm, chains, axes)
    worst = max((arm.data.bones[n].matrix_local.to_3x3().col[i] - r.col[i]).length
                for n, r in axes.items() for i in range(3))
    print(f"FINGERS {torso.name}: {len(axes)} bones, worst reference-axis error {worst:.6f}", flush=True)
    assert worst < .001
    grips = farmer_grip.fit_grips(arm, torso, frames, manifest)
    farmer_grip.apply_grip(arm, grips)
    axe, tool = farmer_grip.load_axe()
    clearance = farmer_grip.grip_clearance(torso, manifest, axe, tool)
    if check_grip:
        clear_index_web(arm, torso, manifest, axe, tool, grips, clearance)
    print("GRIP clearance %s" % clearance, flush=True)
    mesh = axe.data
    bpy.data.objects.remove(axe)
    bpy.data.meshes.remove(mesh)
    return grips

