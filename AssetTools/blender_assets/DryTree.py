"""Dry desert tree (BlenderAssetList.md batch 1, #11). Category Trees, trunk collision.

A short twisted trunk, then bare branches that fork twice, curling as they go; a few small pine pads on some
tips (variant 01) or none (variant 02). Grey-brown dry wood, darker on one side. Sway: low, on the branch tips.

  W:/Dev/Blender/blender.exe -b -P blender_assets/DryTree.py -- [DryTree01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, add_tube, bezier, run
from PineUmbrella import pad

WOOD, WOOD_DARK = '74563A', '61422E'

VARIANTS = {
    'DryTree01': dict(seed=1101, height=260, pads=3),
    'DryTree02': dict(seed=1102, height=220, pads=0),
}


def wood(dark_dir):
    return lambda n: WOOD_DARK if n.x * dark_dir.x + n.y * dark_dir.y > 0.3 else WOOD


def branch(g, rng, start, direction, length, radius, depth, colour, h, tips):
    """A curling branch; forks into 2 (or 3 at the first level) until depth runs out."""
    side = direction.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 1e-6 else Vector((1, 0, 0))
    bend = side * rng.uniform(-0.5, 0.5) + Vector((0, 0, rng.uniform(0.1, 0.4)))
    end = start + (direction + bend * 0.5).normalized() * length
    ctrl = start + direction * length * 0.5 + bend * length * 0.3
    pts = bezier(start, ctrl, end, 3)
    g.phase = rng.random()
    add_tube(g, pts, [radius, radius * 0.85, radius * 0.7, radius * 0.55], 5 if depth else 4, colour,
             lambda w: 0.3 * max(0.0, w.z / h) ** 2, cap=True)
    if depth == 0:
        tips.append((end, (end - pts[-2]).normalized()))
        return
    for k in range(rng.choice((2, 3)) if depth == 2 else 2):
        a = rng.uniform(0.4, 0.9) * (1 if k % 2 else -1)
        d = (end - pts[-2]).normalized()
        s = d.cross(Vector((0, 0, 1)))
        s = s.normalized() if s.length > 1e-6 else Vector((1, 0, 0))
        nd = (d * math.cos(a) + s * math.sin(a) + Vector((0, 0, rng.uniform(0.0, 0.4)))).normalized()
        branch(g, rng, end - d * radius, nd, length * rng.uniform(0.55, 0.75), radius * 0.6, depth - 1,
               colour, h, tips)


def build(p, rng):
    g = Geo()
    h = p['height']
    a = rng.uniform(0, math.tau)
    colour = wood(Vector((math.cos(a), math.sin(a), 0)))
    trunk_h = h * rng.uniform(0.32, 0.4)
    # Twisted trunk: the axis winds round a small helix.
    path, radii = [], []
    phase = rng.uniform(0, math.tau)
    for i in range(6):
        t = i / 5
        w = phase + t * 4.0
        path.append(Vector((math.cos(w) * 7 * t, math.sin(w) * 7 * t, trunk_h * t)))
        radii.append(14 - 5 * t + (5 if i == 0 else 0))
    path[0].z = -4
    g.phase = 0.0
    add_tube(g, path, radii, 6, colour, lambda w: 0.0, cap=False, twist=0.3)
    top = path[-1]

    tips = []
    n = rng.randint(2, 3)
    a0 = rng.uniform(0, math.tau)
    for i in range(n):
        a = a0 + math.tau * i / n + rng.uniform(-0.4, 0.4)
        d = (Vector((math.cos(a), math.sin(a), 0)) * 0.8 + Vector((0, 0, 1))).normalized()
        branch(g, rng, top - Vector((0, 0, 8)), d, h * rng.uniform(0.3, 0.38), 8, 2, colour, h, tips)

    rng.shuffle(tips)
    for tip, d in tips[:p['pads']]:
        flat = Vector((d.x, d.y, 0))
        pad(g, rng, tip + Vector((0, 0, 2)), h * rng.uniform(0.07, 0.09), h * 0.035, flat, 8, 0.4)
    return g, 'Trees', 'trunk', 35


# Uniform scale for the game camera (a little less than the leafy trees: the desert tree stays smaller); 2026-12-02.
SCALE = 1.3


if __name__ == '__main__':
    run(VARIANTS, build, SCALE)
