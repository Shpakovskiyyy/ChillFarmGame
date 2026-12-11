"""Fit borrowed pivots and keep the Tripo surface and its atlas intact."""
from math import degrees, pi

import numpy as np
from mathutils import Matrix, Vector

import farmer_palms
import tripo_finger_rig


def blend(t):
    t = min(1., max(0., t))
    return t * t * (3 - 2 * t)


def fit_joints(body, space, recipe, settings):
    positions = {name: space.final(point) for name, point in recipe.JOINTS.items()}
    for name, z in settings.get('joint_levels', {}).items():
        for side in 'lr':
            positions[f'{name}_{side}'].z = space.final((0, z, 0)).z
    coords = np.array([v.co[:] for v in body.data.vertices])
    radius = recipe.HEIGHT / 142
    for side in 'lr':
        arm = [positions[f'{name}_{side}'] for name in ('upperarm', 'lowerarm', 'hand', 'hand_end')]
        leg = [positions[f'{name}_{side}'] for name in ('thigh', 'calf', 'foot', 'ball', 'ball_end')]
        for row, limits, labels in ((arm, (8, 8, 6, 9), ('shoulder', 'elbow', 'wrist')),
                                    (leg, (12, 9, 8, 7, 7), ('hip', 'knee', 'ankle', 'ball'))):
            original = [p.copy() for p in row]
            for i, (point, limit) in enumerate(zip(row, limits)):
                if i == len(row) - 1:
                    continue
                axis = (original[min(i + 1, len(row) - 1)] - original[max(0, i - 1)]).normalized()
                delta = coords - point
                longitudinal = delta @ axis
                zone = coords[(abs(longitudinal) < 1 * radius)
                              & (np.linalg.norm(delta, axis=1) < limit * radius)]
                if len(zone) >= 10:
                    low, high = np.percentile(zone, (5, 95), axis=0)
                    shift = Vector((low + high) / 2) - point
                    shift -= axis * shift.dot(axis)
                    if i == 0:
                        shift.x *= .55
                    if shift.length > 4.5 * radius:
                        shift = shift.normalized() * 4.5 * radius
                    point += shift
                    print(f'FIT {recipe.PREFIX} {side}/{labels[i]}: {shift.length:.2f} cm '
                          f'({point.x:.1f}, {point.y:.1f}, {point.z:.1f})')
            if row is arm:
                along = (row[2] - row[1]).normalized()
                row[3].x, row[3].y, row[3].z = row[2] + along * (original[3] - original[2]).length * .64
    for name, point in positions.items():
        x, h = space.raw_xy(point)
        recipe.JOINTS[name] = (x, h, -space.raw_back(point))
    return positions


def attach_skin(body, arm, space, recipe, slots, rigid, settings):
    recipe.skin(body, arm, space, rigid)
    mesh = body.data
    on = [set() for _ in mesh.vertices]
    for face, slot in zip(mesh.polygons, slots):
        for i in face.vertices:
            on[i].add(slot)
    bones = arm.data.bones
    group = {g.name: g for g in body.vertex_groups}
    neck, waist = recipe.C['neck'][0], settings['waist']
    cache = {g.index: g.name for g in body.vertex_groups}
    for v in mesh.vertices:
        x, h = space.raw_xy(v.co)
        side = 'l' if x >= 0 else 'r'
        old = {cache[g.group]: g.weight for g in v.groups if g.weight > 1e-5}
        use = old
        arm_side = [bones[f'{k}_{side}'].head_local for k in ('upperarm', 'lowerarm', 'hand')]
        shoulder, elbow, wrist = arm_side
        axis = (wrist - shoulder).normalized()
        longitudinal = (v.co - elbow).dot(axis)
        forearm_axis = (wrist - elbow).normalized()
        distal = (v.co - wrist).dot(forearm_axis)
        front = -space.raw_back(v.co)
        if 'Head' in on[v.index]:
            head = (blend((h - .06) / .30) if settings.get('braid') and h < neck - .025 else 1.)
            use = {'head': head, 'spine_03': 1 - head}
        elif v.index in rigid['pelvis']:
            use = {'pelvis': 1.}
        elif on[v.index] == {'Torso'} and h < .27 and abs(x) > recipe.arm_edge(h) - .045:
            margin = abs(x) - recipe.arm_edge(h)
            amount = blend((margin + .040) / .075) * blend((.255 - h) / .083)
            lower = blend((longitudinal + 6.) / 12.)
            hand = blend((distal + 5.0) / 7.5)
            field = {f'upperarm_{side}': (1 - lower) * (1 - hand),
                     f'lowerarm_{side}': lower * (1 - hand), f'hand_{side}': hand}
            use = {k: (1 - amount) * old.get(k, 0.) + amount * field.get(k, 0.) for k in old.keys() | field.keys()}
        elif 'Torso' in on[v.index] and h > neck - .12 and abs(x) < .24:
            tilt = recipe.C.get('neck_tilt', 0.)
            head = blend((h + tilt * (front - .06) - neck + .084) / .084) * (1 - blend((abs(x) - .095) / .140))
            use = {k: (1 - head) * value for k, value in old.items()}
            use['head'] = use.get('head', 0.) + head
        elif settings.get('apron') and 'Torso' in on[v.index] and h < -.08:
            take = blend((-.08 - h) / .52)
            left = blend((x + .24) / .48)
            use = {'pelvis': 1 - take, 'thigh_l': take * left, 'thigh_r': take * (1 - left)}
        elif on[v.index].intersection({'Torso', 'Legs'}) and h < waist + .085 and h > waist - .12 and abs(x) < .36:
            amount = blend((h - waist + .115) / .115) if h < waist else blend((waist + .085 - h) / .085)
            use = {k: value * (1 - amount) for k, value in old.items()}
            use['pelvis'] = use.get('pelvis', 0.) + amount
        if use is old:
            continue
        top = sorted(((k, w) for k, w in use.items() if w > 1e-5), key=lambda kv: -kv[1])[:4]
        total = sum(w for _, w in top)
        for k in old:
            group[k].remove([v.index])
        for k, w in top:
            group[k].add([v.index], w / total, 'REPLACE')


def roll_palms(arm, torso, manifest, settings):
    """Roll the painted palms inward using the original vertices and a continuous arm twist."""
    sockets = {s['name']: s for s in manifest['sockets']}
    for side in 'lr':
        elbow, wrist = farmer_palms.forearm(arm, side)
        length = (wrist - elbow).length
        axis = (wrist - elbow).normalized()
        angle = farmer_palms.roll_angle(arm, side)
        repair = settings.get('inward_palms')
        if repair:
            # The Beekeeper scan has the dorsal surface forward.
            angle -= pi if angle > 0 else -pi
        indices = {torso.vertex_groups[f'{segment}_{side}'].index for segment in ('lowerarm', 'hand')}
        start, end = (.04, .94) if repair else (-.15, 1.12)
        for vertex in torso.data.vertices:
            share = sum(g.weight for g in vertex.groups if g.group in indices)
            offset = vertex.co - wrist
            travel = 1 + offset.dot(axis) / length
            strength = blend((travel - start) / (end - start)) * blend(share / .72)
            if strength > 0.001:
                vertex.co = wrist + Matrix.Rotation(angle * strength, 3, axis) @ offset
        if repair:
            flatten_dorsum(arm, torso, side, wrist, axis, settings['flatten_dorsum'])
            print(f'PALM {torso.name}/{side}: {degrees(angle):+.1f} degrees across {length * (end - start):.1f} cm')
        # The stock socket is based on the shared, forward-thumb grip frame.
        farmer_palms.roll_socket(sockets[f'hand_{side}_tool'], farmer_palms.roll_angle(arm, side), axis, wrist)
    torso.data.update()


def flatten_dorsum(arm, torso, side, wrist, axis, amount):
    outward = -farmer_palms.palm_direction(arm, side)
    across = axis.cross(outward).normalized()
    index, points, near = tripo_finger_rig.welded_graph(torso.data)
    region = tripo_finger_rig.hand_region(points, near, wrist, axis)
    palm = [points[i] - wrist for i in region if 3 < (points[i] - wrist).dot(axis) < 9]
    mid = np.median([p.dot(outward) for p in palm])
    centre = np.median([p.dot(across) for p in palm])
    maximum = 0.
    for vertex in torso.data.vertices:
        if index[vertex.index] not in region:
            continue
        offset = vertex.co - wrist
        axial = offset.dot(axis)
        depth = max(0., offset.dot(outward) - mid)
        taper = blend((axial - .7) / 3.2) * (1 - blend((axial - 8.) / 4.2))
        taper *= 1 - blend((abs(offset.dot(across) - centre) - 2.4) / 3.)
        shift = amount * taper * depth
        vertex.co -= outward * shift
        maximum = max(maximum, shift)
    print(f'DORSUM {torso.name}/{side}: maximum displacement {maximum:.2f} cm')


def smooth_hands(arm, torso, strength):
    """Welded adjacency drives a small Taubin displacement, with no change to indices or UVs."""
    index, points, neighbours = tripo_finger_rig.welded_graph(torso.data)
    rest = [p.copy() for p in points]
    amounts = {}
    for side in 'lr':
        elbow, wrist = farmer_palms.forearm(arm, side)
        axis = (wrist - elbow).normalized()
        region = tripo_finger_rig.hand_region(points, neighbours, wrist, axis)
        for i in region:
            amounts[i] = strength * blend((points[i] - wrist).dot(axis) / 4.5)
    for _ in range(5):
        for sign in (.49, -.515):
            updates = {}
            for i, amount in amounts.items():
                centroid = sum((points[j] for j in neighbours[i]), Vector()) / len(neighbours[i])
                updates[i] = points[i] + (centroid - points[i]) * (sign * amount)
            for i, point in updates.items():
                points[i] = point
    maximum = 0.
    for i, amount in amounts.items():
        shift = points[i] - rest[i]
        # Bound local movement to a fraction of the closest edge, even on thin fingertips.
        shortest = min((rest[j] - rest[i]).length for j in neighbours[i])
        limit = min(.40, .40 * shortest) * amount
        if shift.length > limit:
            shift = shift.normalized() * limit
        points[i] = rest[i] + shift
        maximum = max(maximum, shift.length)
    for vertex in torso.data.vertices:
        i = index[vertex.index]
        if i in amounts:
            vertex.co = points[i]
    torso.data.update()
    print(f'HAND SMOOTH {torso.name}: {len(amounts)} vertices, max displacement {maximum:.3f} cm; same topology and UVs')
