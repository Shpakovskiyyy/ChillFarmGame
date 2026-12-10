"""Scrub bush and berry bush (BlenderAssetList.md batch 1, #12, #13). Category Bushes, box collision.

A low mound of overlapping spiky clumps, wider than tall, flat on the ground: a big clump in the middle, a ring
of smaller ones round it, a few on top between them, and two or three bare twigs poking out.
Each clump: star rings stacked into a puff, dark at the bottom, mid in the middle, light on top.
Sway: low (bushes barely move), rising with height.

  W:/Dev/Blender/blender.exe -b -P blender_assets/BushScrub.py -- [BushScrub01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
import random
from _common import Geo, add_tube, bezier, puff, run

DARK, MID, LIGHT, TWIG = '36462C', '4C5C38', '6E7850', '61422E'
# Berries: a muted purple accent (not in the ConceptStyle palette, which has no fruit colours).
BERRY, BERRY_LIGHT = '5E4B73', '7D6A96'

VARIANTS = {
    'BushScrub01': dict(seed=1201, width=110, ring=7, top=3),
    'BushScrub02': dict(seed=1202, width=80, ring=6, top=2),
    'BushScrub03': dict(seed=1203, width=125, ring=8, top=4, stretch=1.3),
    # Berry bush: the same mound, with berries; the picked version is the same seed without them.
    'BushBerry01': dict(seed=1301, width=95, ring=6, top=3, berries=True),
    'BushBerry01Picked': dict(seed=1301, width=95, ring=6, top=3, berries=False),
}


def clump(g, rng, centre, r, h, tilt, height_total):
    return puff(g, rng, centre, r, h, Vector((0, 0, 1)) + tilt, (DARK, MID, LIGHT),
                lambda w: 0.35 * max(0.0, w.z) / height_total)


def berries(g, rng, tips, height):
    """Small clusters of berries on the spike tips of the upper clumps (forage)."""
    # The tips on the outside of the mound: far from the middle and high up; the rest hide under other clumps.
    reach = max(t.xy.length for t in tips)
    tips = sorted(tips, key=lambda t: -(t.xy.length / reach + t.z / height + rng.uniform(0, 0.3)))
    for tip in tips[:rng.randint(15, 19)]:
        out = Vector((tip.x, tip.y, 0)).normalized() if tip.xy.length > 1e-3 else Vector((1, 0, 0))
        g.phase = rng.random()
        for k in range(rng.randint(4, 6)):
            c = tip + out * 3.0 + Vector((rng.uniform(-3, 3), rng.uniform(-3, 3), rng.uniform(-1, 3)))
            r = rng.uniform(3.0, 3.6)
            ids = [g.v(c + Vector(d) * r, 0.35 * c.z / height) for d in
                   ((1, 0, 0), (0, 1, 0), (-1, 0, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1))]
            for i in range(4):
                j = (i + 1) % 4
                g.f((ids[i], ids[j], ids[4]), BERRY_LIGHT)
                g.f((ids[j], ids[i], ids[5]), BERRY)


def build(p, rng):
    g = Geo()
    w = p['width']
    stretch = p.get('stretch', 1.0)
    height = w * rng.uniform(0.5, 0.58)
    sx, sy = w / 2, w / 2 / stretch          # stretch > 1: longer along X than Y
    sink = -3

    tips = clump(g, rng, Vector((0, 0, sink)), w * 0.3, height * 0.92, Vector((0, 0, 0)), height)
    n = p['ring']
    a0 = rng.uniform(0, math.tau)
    for i in range(n):
        a = a0 + math.tau * i / n + rng.uniform(-0.25, 0.25)
        d = Vector((math.cos(a), math.sin(a), 0))
        f = rng.uniform(0.5, 0.62)
        c = Vector((d.x * sx * f, d.y * sy * f, sink))
        tips += clump(g, rng, c, w * rng.uniform(0.2, 0.26), height * rng.uniform(0.5, 0.68), d * 0.25, height)
    for i in range(p['top']):
        a = a0 + math.tau * (i + 0.5) / p['top'] + rng.uniform(-0.3, 0.3)
        d = Vector((math.cos(a), math.sin(a), 0))
        c = Vector((d.x * sx * 0.32, d.y * sy * 0.32, height * rng.uniform(0.25, 0.35)))
        tips += clump(g, rng, c, w * rng.uniform(0.15, 0.19), height * rng.uniform(0.45, 0.6), d * 0.35, height)

    for i in range(rng.randint(2, 3)):
        a = rng.uniform(0, math.tau)
        d = Vector((math.cos(a), math.sin(a), 0))
        base = Vector((d.x * sx * 0.3, d.y * sy * 0.3, height * 0.4))
        end = base + (d * 0.6 + Vector((0, 0, 1))).normalized() * height * rng.uniform(0.42, 0.55)
        g.phase = rng.random()
        add_tube(g, bezier(base, base.lerp(end, 0.5) + d * 6, end, 2), [2.2, 1.6, 1.0], 4,
                 lambda n: TWIG, lambda wv: 0.35 * max(0.0, wv.z) / height, cap=True)
    if p.get('berries'):
        berries(g, random.Random(p['seed'] + 7), tips, height)   # own stream: the picked version stays identical
    return g, 'Bushes', 'box', 35


if __name__ == '__main__':
    run(VARIANTS, build)
