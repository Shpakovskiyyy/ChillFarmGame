"""Broadleaf tree (BlenderAssetList.md batch 1, #10), replaces the placeholder oak. Category Trees, trunk collision.

A shorter trunk forking low into 3 or 4 branches, under a round crown of spiky puffs (the bush clump, packed
tight on an ellipsoid round the crown centre). Same greens as the pine, a touch lighter (ConceptStyle.md).
Sway: 0 on the trunk, rising along the branches, about 0.8 in the crown.

  W:/Dev/Blender/blender.exe -b -P blender_assets/BroadleafTree.py -- [BroadleafTree01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, add_tube, bezier, puff, run
from PineUmbrella import trunk_colour

CROWN = ('55613F', '787D5B', '82937E')

VARIANTS = {
    'BroadleafTree01': dict(seed=1001, height=320, fork=0.38, puffs=16, width=0.42),
    'BroadleafTree02': dict(seed=1002, height=270, fork=0.34, puffs=14, width=0.46),
    'BroadleafTree03': dict(seed=1003, height=350, fork=0.42, puffs=18, width=0.38),
}


def build(p, rng):
    g = Geo()
    h = p['height']
    fork_z = h * p['fork']
    a = rng.uniform(0, math.tau)
    colour = trunk_colour(Vector((math.cos(a), math.sin(a), 0)))
    la = rng.uniform(0, math.tau)
    lean = Vector((math.cos(la), math.sin(la), 0)) * rng.uniform(5, 18)

    steps = 5
    path, radii = [], []
    wobble = Vector()
    for i in range(steps + 1):
        t = i / steps
        if 0 < i < steps:
            wobble += Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)) * 3.0
        path.append(Vector((0, 0, fork_z * t)) + lean * t + wobble)
        radii.append(16 - 6 * t + (6 if i == 0 else 0))
    path[0].z = -4
    g.phase = 0.0
    add_tube(g, path, radii, 7, colour, lambda w: 0.0, cap=False)
    fork = path[-1]

    centre = fork + lean * 0.5 + Vector((0, 0, h * 0.66 - fork_z))
    rx, rz = h * p['width'], h * 0.24
    branch_sway = lambda w: max(0.0, (w.z - fork_z) / (h - fork_z)) * 0.6
    n = rng.randint(3, 4)
    a0 = rng.uniform(0, math.tau)
    for i in range(n):
        a = a0 + math.tau * i / n + rng.uniform(-0.3, 0.3)
        d = Vector((math.cos(a), math.sin(a), 0))
        end = centre + d * rx * rng.uniform(0.45, 0.65) + Vector((0, 0, rng.uniform(-0.2, 0.2) * rz))
        ctrl = fork + d * rx * 0.2 + Vector((0, 0, (end.z - fork.z) * 0.5))
        g.phase = rng.random()
        add_tube(g, bezier(fork - Vector((0, 0, 14)), ctrl, end, 5), [9 - 5 * k / 5 for k in range(6)], 6,
                 colour, branch_sway, cap=True)

    # Crown: puffs on an ellipsoid (sunflower points over most of the sphere, the very bottom left open so
    # the branches show), plus one in the middle on top.
    pr, ph = h * 0.17, h * 0.2
    count = p['puffs']
    for i in range(count):
        z = 1 - 1.6 * (i + 0.5) / count            # from the top down to z = -0.6
        r = math.sqrt(max(0.0, 1 - z * z))
        a = i * 2.39996 + rng.uniform(-0.2, 0.2)
        nrm = Vector((math.cos(a) * r, math.sin(a) * r, z))
        c = centre + Vector((nrm.x * rx, nrm.y * rx, nrm.z * rz)) * rng.uniform(0.82, 0.95) - Vector((0, 0, ph * 0.4))
        s = rng.uniform(0.85, 1.15)
        puff(g, rng, c, pr * s, ph * s, Vector((0, 0, 1)) + nrm * 0.6, CROWN, lambda w: 0.8, organic=True)
    puff(g, rng, centre + Vector((0, 0, rz * 0.55)), pr * 1.2, ph * 1.1, Vector((0, 0, 1)), CROWN, lambda w: 0.8,
         organic=True)
    return g, 'Trees', 'trunk', 40


# Uniform scale for the game camera (same as the pine); 2026-12-02.
SCALE = 1.5


if __name__ == '__main__':
    run(VARIANTS, build, SCALE)
