"""Blender: close each Tripo farmer's hands round a tool handle.

    blender.exe -b --factory-startup --python-exit-code 1 -P tripo_grip_fit.py -- [--out DIR]

Every tool is held by a shaft or bar of one radius (RADIUS, see blender_farm_tools.py). For each hand the handle is
tried at a grid of places under the knuckles; at each, the four fingers close together-joint until they first touch,
and the place where they get furthest round it wins. The thumb is solved last, from the other side. The models'
fingers differ too much in length and in where their bones sit for one pose to fit them all, so every model gets its
own clip with both hands, A_Farmer_Grip_<model>.fbx, and its own hand sockets (<model>/sockets.json); grip.json
holds the angles, sockets and measurements.
"""
import argparse
import json
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

ASSETS = Path('W:/Dev/Hunyuan3D-2')
sys.dont_write_bytecode = True
sys.path.insert(0, str(ASSETS / 'tools'))
import farmer_grip  # noqa: E402

TRIPO = ASSETS / 'outputs/tripo'
MODELS = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer', 'Fisher', 'Beekeeper', 'TripoCarpenter')
RADIUS = 1.5                                  # cm, every held handle
OPEN = np.array((10., 10., 8., 0, 0))         # (flex, pip, dip, spread, twist) a finger closes from
CLOSED = np.array((70., 85., 60., 0, 0))      # and towards
FINGERS = ('index', 'middle', 'ring', 'pinky')
# Models whose fingers are wrapped joint by joint: they may sink this far (cm) into the wood, which reads better
# than air between them and the handle.
WRAP = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer', 'Fisher', 'Beekeeper', 'TripoCarpenter')
PRESS = .45
WRAP_BOUNDS = ((0, 95), (0, 110), (0, 80), (0, 0), (0, 0))
# Models whose end joints close on by themselves: one curl a finger left their tips well off the handle.
CLOSE_TIPS = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer', 'Fisher', 'Beekeeper', 'TripoCarpenter')


class Hand:
    def __init__(self, side, arm, torso, socket):
        mesh = torso.data
        mesh.calc_loop_triangles()
        tag = mesh.attributes['farmer_hand'].data
        label = 1 if side == 'l' else 2
        faces = np.array([tuple(t.vertices) for t in mesh.loop_triangles if tag[t.polygon_index].value == label])
        points = np.array([tuple(torso.matrix_world @ v.co) for v in mesh.vertices])
        group = torso.vertex_groups[f'hand_{side}'].index
        palm = np.array([i for i in np.unique(faces)
                         if any(g.group == group and g.weight > .99 for g in mesh.vertices[i].groups)])
        self.side, self.sign = side, 1 if side == 'r' else -1
        self.digits = {d.name: d for d in farmer_grip.digit_samples(arm, torso, side, faces)}
        self.palm = np.concatenate((points[palm], points[faces[np.all(np.isin(faces, palm), axis=1)]].mean(axis=1)))
        self.old_axis = np.array(farmer_grip.socket_matrix(socket).to_3x3().col[2])

    def wrap(self, digit, around, centre, start):
        """Every segment of one finger against the handle, from the curl the socket was fitted with."""
        own = digit.weights[:, 1:].sum(axis=1) > .5
        moving = np.concatenate((own, own[digit.triangles].all(axis=1)))
        segments = [digit.weights[:, k] > .5 for k in (1, 2, 3)]

        def cost(values):
            posed = digit.deform(values)
            gap = around(np.vstack((posed, posed[digit.triangles].mean(axis=1))), centre)[0]
            pen = np.maximum(0, -PRESS - gap[moving])
            total = 300 * np.square(pen).mean() + 90 * pen.max() ** 2
            for weight, part in zip((.5, 1., 1.), segments):
                if part.sum() > 3:
                    total += weight * min(float(np.sort(gap[:len(posed)][part])[:3].mean()) + .2, 3) ** 2
            total += 1.5 * min(float(np.sort(gap[:len(posed)][digit.tips])[:3].mean()) + .2, 3) ** 2
            # The joints of one finger bend together.
            total += .00008 * ((values[1] - 1.2 * values[0]) ** 2 + (values[2] - .7 * values[1]) ** 2)
            return float(total)

        starts = (tuple(start), (55, 70, 45, 0, 0), (35, 90, 60, 0, 0), (75, 80, 55, 0, 0))
        return min((farmer_grip.descend(cost, s, WRAP_BOUNDS, (12, 6, 3, 1)) for s in starts), key=lambda t: t[1])[0]

    def fit(self, close_tips=False, wrap=False):
        roots = {n: np.array(d.bones[0].translation) for n, d in self.digits.items()}
        knuckle = np.mean([roots[n] for n in FINGERS[:3]], axis=0)
        along, bend = np.zeros(3), np.zeros(3)
        for name in FINGERS[:3]:
            digit = self.digits[name]
            rest = digit.points[digit.tips].mean(axis=0)
            along += rest - roots[name]
            bend += digit.deform((30, 0, 0, 0, 0))[digit.tips].mean(axis=0) - rest
        along /= np.linalg.norm(along)
        bend -= along * (bend @ along)
        bend /= np.linalg.norm(bend)
        # The socket: Z along the knuckle row (where the tool's shaft goes), X out of the palm (mirrored).
        axis = roots['index'] - roots['pinky']
        axis /= np.linalg.norm(axis)
        if axis @ self.old_axis < 0:
            axis = -axis
        x = self.sign * (bend - axis * (bend @ axis))
        x /= np.linalg.norm(x)
        rotation = np.array((x, np.cross(axis, x), axis))     # world to socket, as rows

        def around(points, centre):
            local = (points - centre) @ rotation.T
            return np.hypot(local[:, 0], local[:, 1]) - RADIUS, local

        def turn(point):
            """Degrees round the handle from the top of the palm, towards the fingers."""
            return np.degrees(np.arctan2(-point[1], -self.sign * point[0]))

        steps = np.linspace(0, 1, 21)
        closing = {}
        for name in FINGERS:
            digit = self.digits[name]
            posed = [digit.deform(OPEN + (CLOSED - OPEN) * t) for t in steps]
            closing[name] = [np.vstack((p, p[digit.triangles].mean(axis=1))) for p in posed]

        best = None
        for shift in np.arange(-4, 3.01, .4):
            for depth in np.arange(RADIUS, RADIUS + 4.6, .3):
                centre = knuckle + along * shift + bend * depth
                palm = around(self.palm, centre)[0]
                if palm.min() < -.15:
                    continue
                score = 3.0 * (np.partition(palm, 20)[:20].mean() - .15) ** 2
                curls = {}
                for name in FINGERS:
                    digit = self.digits[name]
                    own = digit.weights[:, 1:].sum(axis=1) > .5
                    moving = np.concatenate((own, own[digit.triangles].all(axis=1)))
                    last = None
                    for i in range(len(steps)):
                        if around(closing[name][i][moving], centre)[0].min() < -.12:
                            break
                        last = i
                    if last is None:
                        score += 100
                        curls[name] = 0.0
                        continue
                    gap, local = around(closing[name][last][:len(digit.points)], centre)
                    theta = turn(local[digit.tips].mean(axis=0)) % 360
                    theta -= 360 if theta > 300 else 0
                    contact = [np.sort(gap[digit.weights[:, k] > .5])[:3].mean() for k in (1, 2, 3)
                               if (digit.weights[:, k] > .5).sum() > 3]
                    score += .0006 * max(0, 165 - theta) ** 2
                    score += sum(min(v, 3) ** 2 for v in contact) / max(1, len(contact))
                    curls[name] = float(steps[last])
                if best is None or score < best[0]:
                    best = (score, centre, curls)
        score, centre, curls = best

        thumb = self.digits['thumb']

        def thumb_cost(values):
            posed = thumb.deform(values)
            gap, local = around(np.vstack((posed, posed[thumb.triangles].mean(axis=1))), centre)
            pen = np.maximum(0, .08 - gap)
            cost = 300 * np.square(pen).mean() + 90 * pen.max() ** 2
            cost += 3 * (np.sort(gap[:len(posed)][thumb.tips])[:3].mean() - .1) ** 2
            theta = turn(local[:len(posed)][thumb.tips].mean(axis=0))
            cost += .0012 * ((theta + 110 + 180) % 360 - 180) ** 2
            cost += .0004 * values[3] ** 2 + .0003 * (values[4] - 20) ** 2
            cost += .0008 * ((values[1] - 30) ** 2 + (values[2] - 30) ** 2)
            return float(cost)

        starts = ((10, 20, 20, 0, 20), (30, 40, 30, 20, 30), (30, 40, 30, -20, 10), (-10, 30, 30, 20, 40),
                  (40, 20, 20, -40, 0))
        angles = {name: OPEN + (CLOSED - OPEN) * curls[name] for name in FINGERS}
        for name in FINGERS if close_tips else ():
            digit = self.digits[name]
            own = digit.weights[:, 1:].sum(axis=1) > .5
            moving = np.concatenate((own, own[digit.triangles].all(axis=1)))
            for joint in (1, 2):                      # pip, then dip
                while angles[name][joint] + 3 <= CLOSED[joint] + 10:
                    trial = angles[name].copy()
                    trial[joint] += 3
                    posed = digit.deform(trial)
                    if around(np.vstack((posed, posed[digit.triangles].mean(axis=1)))[moving], centre)[0].min() < -.12:
                        break
                    angles[name] = trial
        for name in FINGERS if wrap else ():
            angles[name] = self.wrap(self.digits[name], around, centre, angles[name])
        angles['thumb'] = min((farmer_grip.descend(thumb_cost, s, farmer_grip.THUMB_BOUNDS, (12, 6, 3, 1))
                               for s in starts), key=lambda t: t[1])[0]

        gaps = {'palm': round(float(around(self.palm, centre)[0].min()), 2)}
        for name, values in angles.items():
            digit = self.digits[name]
            posed = digit.deform(values)
            gap = around(np.vstack((posed, posed[digit.triangles].mean(axis=1))), centre)[0]
            gaps[name] = [round(float(gap.min()), 2), round(float(np.sort(gap[:len(posed)][digit.tips])[:3].mean()), 2)]
        matrix = Matrix(tuple(map(tuple, rotation))).transposed()
        rotations = {name: [list(map(float, e)) for e in self.digits[name].rotations(values)]
                     for name, values in angles.items()}
        return {'location': [round(float(c), 4) for c in centre],
                'axes': {a: [round(float(c), 5) for c in matrix.col[i]] for i, a in enumerate('xyz')},
                'angles': {name: np.round(values, 1).tolist() for name, values in angles.items()},
                'curls': {name: round(v, 2) for name, v in curls.items()}, 'gaps': gaps,
                'radius': RADIUS, 'score': round(float(score), 2)}, rotations


def source(model):
    """The accepted .blend, its mesh name prefix and its sockets manifest."""
    if model == 'TripoCarpenter':
        folder = TRIPO / 'TripoCarpenter'
    else:
        folder = TRIPO / 'farmers' / model
    return folder / f'{model}.blend', f'SK_{model}', folder / 'sockets.json'


def rest(arm):
    for bone in arm.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=TRIPO / 'grip')
    parser.add_argument('models', nargs='*', default=MODELS)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    args.out.mkdir(parents=True, exist_ok=True)
    result = {}
    for model in args.models or MODELS:
        blend, prefix, manifest = source(model)
        bpy.ops.wm.open_mainfile(filepath=str(blend))
        arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
        torso = bpy.data.objects[f'{prefix}_Torso']
        rest(arm)
        data = json.loads(manifest.read_text(encoding='utf-8'))
        grips = {}
        for socket in data['sockets']:
            if socket['name'] not in ('hand_l_tool', 'hand_r_tool'):
                continue
            side = socket['name'][5]
            entry, grips[side] = Hand(side, arm, torso, socket).fit(model in CLOSE_TIPS, model in WRAP)
            socket.update(location=entry['location'], axes=entry['axes'])
            result[f'{model}/{side}'] = entry
            print(f'GRIP {model}/{side} score {entry["score"]} curls {entry["curls"]} thumb {entry["angles"]["thumb"]} '
                  f'gaps {entry["gaps"]}', flush=True)
        folder = args.out / model
        folder.mkdir(exist_ok=True)
        (folder / 'sockets.json').write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8')
        for old in [a for a in bpy.data.actions if a.name.startswith('A_Farmer_Grip')]:
            bpy.data.actions.remove(old)
        action = farmer_grip.save_grip_action(arm, grips)
        action.name = f'A_Farmer_Grip_{model}'
        farmer_grip.export_animation(arm, action, args.out / f'A_Farmer_Grip_{model}.fbx')
    (args.out / 'grip.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(f'DONE {args.out}', flush=True)


main()
