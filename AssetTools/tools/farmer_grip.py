"""Fit and export a finger-bone grip against the production axe handle."""

from dataclasses import dataclass
import json
from pathlib import Path
from math import radians

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

from farmer_hand_master import DIGITS, bone_name

UE_SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/ue")


def socket_matrix(socket):
    axes = socket["axes"]
    matrix = Matrix(tuple(axes[axis] for axis in "xyz")).transposed().to_4x4()
    matrix.translation = Vector(socket["location"])
    return matrix


def load_axe():
    folder = UE_SOURCE / "Tools"
    data = json.loads((folder / "tools.json").read_text())
    entry = next(tool for tool in data["tools"] if tool["id"] == "axe")
    asset = entry["asset"]
    staged = folder / f"{asset}.blend"
    with bpy.data.libraries.load(str(staged), link=False) as (_, target):
        target.objects = [asset]
    axe, = target.objects
    right = next(p for p in entry["placements"] if p["socket"] == "hand_r_tool")
    orientation = Euler(tuple(radians(angle) for angle in right["rotation_deg"])).to_matrix()
    transform = orientation.to_4x4() @ Matrix.Translation(-Vector(right["offset_cm"]))
    return axe, transform


class Handle:
    """Polar cross sections of the actual axe around the socket axis."""

    def __init__(self, axe, transform):
        points = [transform @ v.co for v in axe.data.vertices]
        faces = [tuple(f.vertices) for f in axe.data.polygons]
        self.surface = BVHTree.FromPolygons(points, faces)
        self.z_low = -19
        self.z_step = .25
        self.n_angles = 96
        levels = np.arange(self.z_low, 19.01, self.z_step)
        self.radii = np.zeros((len(levels), self.n_angles))
        for column, angle in enumerate(np.linspace(-np.pi, np.pi, self.n_angles, endpoint=False)):
            ray = Vector((np.cos(angle), np.sin(angle), 0))
            for row, z in enumerate(levels):
                hit = self.surface.ray_cast(Vector((0, 0, z)), ray, 8)
                self.radii[row, column] = hit[3] if hit[0] is not None else 0

    def clearance(self, points):
        x, y, z = points.T
        theta = (np.arctan2(y, x) + np.pi) * self.n_angles / (2 * np.pi)
        height = np.clip((z - self.z_low) / self.z_step, 0, len(self.radii) - 1.00001)
        i, j = np.floor(theta).astype(int), np.floor(height).astype(int)
        f, g = theta - i, height - j
        i0, i1 = i % self.n_angles, (i + 1) % self.n_angles
        lo = (1 - f) * self.radii[j, i0] + f * self.radii[j, i1]
        hi = (1 - f) * self.radii[j + 1, i0] + f * self.radii[j + 1, i1]
        return np.hypot(x, y) - ((1 - g) * lo + g * hi)


def linear_transform(points, weights, matrices):
    transforms = np.array([tuple(map(tuple, matrix)) for matrix in matrices])
    transform = np.einsum("ni,ijk->njk", weights, transforms[:, :3])
    return np.einsum("nij,nj->ni", transform[:, :, :3], points) + transform[:, :, 3]


@dataclass
class Digit:
    name: str
    side: str
    bones: list
    points: np.ndarray
    weights: np.ndarray
    triangles: np.ndarray
    ids: np.ndarray
    rest_edges: np.ndarray
    tips: np.ndarray

    def rotations(self, angles):
        flex, pip, dip, spread, twist = angles
        sign = 1 if self.side == "l" else -1
        return (Euler(tuple(map(radians, (flex, sign * twist, sign * spread))), "XYZ"),
                Euler((radians(pip), 0, 0)), Euler((radians(dip), 0, 0)))

    def deform(self, angles):
        skinning = Matrix.Identity(4)
        matrices = [skinning]
        for rest, rotation in zip(self.bones, self.rotations(angles)):
            skinning = skinning @ rest @ rotation.to_matrix().to_4x4() @ rest.inverted()
            matrices.append(skinning)
        return linear_transform(self.points, self.weights, matrices)

    def cost(self, angles, socket, handle):
        posed = self.deform(angles)
        local = posed @ socket[:3, :3].T + socket[:3, 3]
        midpoints = local[self.triangles].mean(axis=1)
        gap = handle.clearance(np.vstack((local, midpoints)))
        penetration = np.maximum(0, .14 - gap)
        score = 260 * np.square(penetration).mean() + 85 * penetration.max() ** 2

        # The fingertips travel around the distal half of the handle.
        # The thumb approaches it from the proximal half.
        palmar_sign = 1 if self.side == "r" else -1
        tips = local[self.tips].mean(axis=0)
        theta = np.degrees(np.arctan2(-tips[1], -palmar_sign * tips[0]))
        target = {"pinky": 79, "ring": 112, "middle": 118, "index": 113, "thumb": -77}[self.name]
        delta = (theta - target + 180) % 360 - 180
        score += .0032 * delta ** 2
        loaded = gap[:len(local)][self.weights[:, 2:].sum(axis=1) > .65]
        nearest = np.partition(loaded, max(1, len(loaded) // 9))[:max(1, len(loaded) // 9)]
        contact_strength = 5.2 if self.name == "thumb" else 2.2
        score += contact_strength * np.square(nearest - .19).mean()
        lengths = np.linalg.norm(posed[self.triangles] - np.roll(posed[self.triangles], 1, axis=1), axis=2)
        strain = lengths / self.rest_edges
        compression = np.maximum(0, .59 - strain)
        stretch = np.maximum(0, strain - 1.53)
        score += 14 * (np.mean(stretch ** 2) + np.mean(compression ** 2)) + 6 * compression.max() ** 2
        flex, pip, dip, spread, twist = angles
        if self.name == "thumb":
            score += .0013 * (twist - 23) ** 2 + .0016 * spread ** 2 + .0008 * (flex - 20) ** 2
            score += .0028 * (pip - 27) ** 2 + .0044 * (dip - 22) ** 2
        else:
            bias = {"pinky": -4, "ring": -2, "middle": 1, "index": 5}[self.name]
            score += .006 * (spread - bias) ** 2 + .0004 * (pip - 47) ** 2
        return float(score)


def digit_samples(arm, torso, side, faces):
    coords = np.array([tuple(torso.matrix_world @ v.co) for v in torso.data.vertices])
    ids = sorted(set(faces.ravel()))
    for digit in DIGITS:
        names = [bone_name(digit, i, side) for i in range(1, 4)]
        groups = [torso.vertex_groups[name].index for name in names]
        weights = np.zeros((len(coords), 4))
        for i in ids:
            assignments = {g.group: g.weight for g in torso.data.vertices[i].groups}
            weights[i, 1:] = [assignments.get(g, 0.) for g in groups]
            weights[i, 0] = 1 - weights[i, 1:].sum()
        owned = weights[:, 0] < .9995
        tri = faces[np.any(owned[faces], axis=1)]
        keep = np.unique(tri)
        remap = np.zeros(len(coords), dtype=int)
        remap[keep] = np.arange(len(keep))
        bones = [arm.matrix_world @ arm.data.bones[name].matrix_local for name in names]
        tips = weights[keep, -1] >= .92 * weights[keep, -1].max()
        pos = coords[tri]
        rest_edges = np.linalg.norm(pos - np.roll(pos, 1, axis=1), axis=2)
        yield Digit(digit, side, bones, coords[keep], weights[keep], remap[tri], keep, rest_edges, tips)


BOUNDS = ((0, 70), (4, 87), (0, 67), (-20, 20), (0, 0))
THUMB_BOUNDS = ((-21, 51), (0, 62), (0, 56), (-48, 47), (-32, 54))


def descend(cost, initial, bounds, steps):
    values = np.asarray(initial, dtype=float).copy()
    best = cost(values)
    for step in steps:
        for _ in range(4):
            previous = best
            for i, (low, high) in enumerate(bounds):
                for sign in (-1, 1):
                    candidate = values.copy()
                    candidate[i] = np.clip(candidate[i] + sign * step, low, high)
                    if candidate[i] == values[i]:
                        continue
                    score = cost(candidate)
                    if score < best:
                        best, values = score, candidate
            if previous - best < 1e-8:
                break
    return values, best


def reduce_skin_intersections(digits, angles, coords, faces, transform, handle):
    """Refine the bone pose with exact mesh overlap in the knuckle webs."""
    posed = coords.copy()
    for digit in digits:
        owned = digit.weights[:, 0] < .99999
        posed[digit.ids[owned]] = digit.deform(angles[digit.name])[owned]
    faces = np.asarray(faces)
    for digit in sorted(digits, key=lambda d: d.name != "thumb"):
        owned = digit.weights[:, 0] < .99999
        ids = digit.ids[owned]
        changed = np.any(np.isin(faces, ids), axis=1)
        sets = [set(tri) for tri in faces[changed]]
        static_sets = [set(tri) for tri in faces[~changed]]
        static = BVHTree.FromPolygons(posed.tolist(), faces[~changed].tolist(), all_triangles=True)
        moving = faces[changed].tolist()

        def evaluate(candidate):
            positions = posed.copy()
            positions[ids] = digit.deform(candidate)[owned]
            tree = BVHTree.FromPolygons(positions.tolist(), moving, all_triangles=True)
            count = sum(1 for a, b in tree.overlap(tree) if a < b and sets[a].isdisjoint(sets[b]))
            count += sum(1 for a, b in tree.overlap(static) if sets[a].isdisjoint(static_sets[b]))
            return digit.cost(candidate, transform, handle) + 2.8 * count

        bounds = THUMB_BOUNDS if digit.name == "thumb" else BOUNDS
        prior = angles[digit.name]
        trial, score = descend(evaluate, prior, bounds, (8, 4, 2, 1))
        if digit.name == "thumb":
            for start in ((20, 33, 24, 4, 25), (30, 35, 18, -20, 20)):
                candidate, value = descend(evaluate, start, bounds, (10, 5, 2.5))
                if value < score:
                    trial, score = candidate, value
        angles[digit.name] = trial
        posed[ids] = digit.deform(trial)[owned]
    return angles


def fit_socket(arm, torso, frame, socket, handle):
    side = frame.side
    mesh = torso.data
    mesh.calc_loop_triangles()
    tag = mesh.attributes["farmer_hand"].data
    label = 1 if side == "l" else 2
    faces = np.array([tuple(tri.vertices) for tri in mesh.loop_triangles if tag[tri.polygon_index].value == label])
    digits = list(digit_samples(arm, torso, side, faces))
    points = np.array([tuple(torso.matrix_world @ v.co) for v in mesh.vertices])
    group = torso.vertex_groups[f"hand_{side}"].index
    palm = np.array([i for i in np.unique(faces)
                     if any(g.group == group and g.weight > .99 for g in mesh.vertices[i].groups)])
    palm_points = np.concatenate((points[palm], points[faces[np.all(np.isin(faces, palm), axis=1)]].mean(axis=1)))
    old = socket_matrix(socket)
    rotation = np.array(old.to_3x3().inverted())
    original_angles = {
        "pinky": (19, 40, 28, -5, 0),
        "ring": (20, 48, 37, -2, 0),
        "middle": (24, 51, 35, 0, 0),
        "index": (23, 52, 33, 5, 0),
        "thumb": (30, 20, 15, -20, 35),
    }

    def transform(location):
        return np.column_stack((rotation, -rotation @ location))

    def palm_cost(location):
        inside = transform(location)
        gap = handle.clearance(palm_points @ inside[:, :3].T + inside[:, 3])
        near = np.partition(gap, 20)[:20]
        intrusion = min(0, gap.min() - .16)
        return 95 * intrusion ** 2 + 5.0 * (near.mean() - .27) ** 2

    def solve(location, priors, steps):
        current = transform(location)
        optimized = {}
        value = palm_cost(location)
        for digit in digits:
            bounds = THUMB_BOUNDS if digit.name == "thumb" else BOUNDS
            angles, score = descend(lambda a: digit.cost(a, current, handle),
                                    priors[digit.name], bounds, steps)
            optimized[digit.name] = angles
            value += score
        return value, optimized

    # Explore handle centres just distal to the palm. The axis and blade
    # orientation always come from the character's original socket.
    best = None
    scale = frame.fit.scale
    for along in (8.5, 9.5, 10.5, 11.5):
        for depth in (4.8, 5.6, 6.4):
            loc = np.array(frame.world_point(.1, along, depth / scale))
            score, angles = solve(loc, original_angles, (12, 6, 3))
            if best is None or score < best[0]:
                best = (score, loc, angles)

    score, location, angles = best
    for step in (.55, .28, .12):
        start = location.copy()
        for direction in (frame.along, frame.front, frame.across):
            for sign in (-1, 1):
                candidate = start + step * sign * np.array(direction)
                value, trial = solve(candidate, angles, (4, 2))
                if value < score:
                    score, location, angles = value, candidate, trial
    score, angles = solve(location, angles, (2, 1, .5))
    reduce_skin_intersections(digits, angles, points, faces, transform(location), handle)
    result = {digit.name: [list(map(float, rotation)) for rotation in digit.rotations(angles[digit.name])]
              for digit in digits}
    shift = np.linalg.norm(location - np.array(old.translation))
    socket["location"] = [round(float(c), 4) for c in location]
    print(f"{torso.name} {side} grip: moved socket {shift:.2f} cm, fit score {score:.2f}, "
          f"angles { {d: a.tolist() for d, a in angles.items()} }", flush=True)
    return result


def apply_grip(arm, grips, keyframe=None):
    for side, entries in grips.items():
        for digit, rotations in entries.items():
            for section, rotation in enumerate(rotations, 1):
                bone = arm.pose.bones[bone_name(digit, section, side)]
                bone.rotation_mode = "XYZ"
                bone.rotation_euler = rotation
                if keyframe is not None:
                    bone.keyframe_insert("rotation_euler", frame=keyframe, group=bone.name)
    bpy.context.view_layer.update()


def save_grip_action(arm, grips):
    animation = arm.animation_data_create()
    previous = animation.action
    animation.action = None
    apply_grip(arm, grips, keyframe=1)
    action = animation.action
    action.name = "A_Farmer_Grip"
    action.use_fake_user = True
    action.use_frame_range = True
    action.frame_start = action.frame_end = 1
    animation.action = previous
    apply_grip(arm, {side: {digit: [(0, 0, 0)] * 3 for digit in entries}
                     for side, entries in grips.items()})
    return action


def fit_grips(arm, torso, frames, manifest):
    axe, transform = load_axe()
    handle = Handle(axe, transform)
    sockets = {s["name"]: s for s in manifest["sockets"]}
    grips = {side: fit_socket(arm, torso, frame, sockets[f"hand_{side}_tool"], handle)
             for side, frame in frames.items()}
    mesh = axe.data
    bpy.data.objects.remove(axe)
    bpy.data.meshes.remove(mesh)
    return grips


def grip_clearance(torso, manifest, axe, tool):
    """Measure exact surface intersections on the evaluated skinned mesh."""
    handle = Handle(axe, tool)
    depsgraph = bpy.context.evaluated_depsgraph_get()
    posed = torso.evaluated_get(depsgraph)
    mesh = posed.data
    mesh.calc_loop_triangles()
    tag = mesh.attributes["farmer_hand"].data
    sockets = {s["name"]: s for s in manifest["sockets"]}
    stats = {}
    for side, label in (("l", 1), ("r", 2)):
        inside = socket_matrix(sockets[f"hand_{side}_tool"]).inverted() @ torso.matrix_world
        points = [inside @ v.co for v in mesh.vertices]
        faces = [tuple(tri.vertices) for tri in mesh.loop_triangles if tag[tri.polygon_index].value == label]
        skin = BVHTree.FromPolygons(points, faces, all_triangles=True)
        intersections = len(skin.overlap(handle.surface))
        vertices = np.unique(faces)
        gap = handle.clearance(np.array([tuple(points[i]) for i in vertices]))
        membership = [set(triangle) for triangle in faces]
        skin_overlap = sum(a < b and membership[a].isdisjoint(membership[b]) for a, b in skin.overlap(skin))
        finger_gaps = {}
        for digit in DIGITS:
            distal = {torso.vertex_groups[bone_name(digit, section, side)].index for section in (2, 3)}
            mask = [sum(w.weight for w in mesh.vertices[i].groups if w.group in distal) > .61 for i in vertices]
            finger_gaps[digit] = round(float(gap[mask].min()), 3)
        stats[side] = (float(gap.min()), intersections, int(np.count_nonzero(gap < .35)), skin_overlap, finger_gaps)
    return stats


def export_animation(arm, action, path):
    scene = bpy.context.scene
    arm.animation_data_create().action = action
    scene.frame_start, scene.frame_end = 1, 2     # Unreal rejects a single key
    scene.frame_set(1)
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=str(path), use_selection=True,
        object_types={"ARMATURE"}, apply_scale_options="FBX_SCALE_NONE", global_scale=1.0,
        axis_forward="-Z", axis_up="Y", add_leaf_bones=False, use_armature_deform_only=False,
        bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0,
    )
