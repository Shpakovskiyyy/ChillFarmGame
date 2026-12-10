"""Grass tufts, dry and meadow, and reeds (BlenderAssetList.md batch 1, #1, #2, #4). Category Ground, no collision.

A tuft is a bunch of bent blades rooted in a small disc, leaning outward the further from the centre they
start. Each blade: a quad and a tip triangle, doubled back to back (M_ToonProp is one-sided), so 6 triangles.
Two flat tones per blade: the lower part darker, the tip lighter. Sway: 0 at the root, 1 at the tip.
Reeds are taller, greener, narrower at the root, with a few stems carrying a brown seed head (a 6-sided spindle).

  W:/Dev/Blender/blender.exe -b -P blender_assets/GrassTuft.py -- [GrassDry01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, run

DRY = dict(height=(20, 40), blades=(20, 28), root=(4, 7), width=(1.1, 1.8), lean=22, curve=0.25, broken=0.1, mid=0.35,
           low=['A29761', 'C3A677'], tip=['C3A677', 'D2AF86'])
MEADOW = dict(height=(15, 30), blades=(24, 32), root=(5, 8), width=(1.8, 2.8), lean=40, curve=0.6, broken=0.0, mid=0.45,
              low=['787D5B', '938756'], tip=['938756', 'A4AA94'])
REEDS = dict(height=(60, 100), blades=(16, 22), root=(6, 9), width=(1.6, 2.4), lean=14, curve=0.4, broken=0.05,
             mid=0.4, low=['55613F', '787D5B'], tip=['787D5B', '938756'], heads=(2, 4))
SEED_HEAD, SEED_HEAD_DARK = '74563A', '61422E'

VARIANTS = {
    'GrassDry01': dict(DRY, seed=101, size=36),
    'GrassDry02': dict(DRY, seed=102, size=28),
    'GrassDry03': dict(DRY, seed=103, size=40),
    'GrassDry04': dict(DRY, seed=104, size=22),
    'GrassMeadow01': dict(MEADOW, seed=201, size=24),
    'GrassMeadow02': dict(MEADOW, seed=202, size=24),
    'GrassMeadow03': dict(MEADOW, seed=203, size=30),
    'GrassMeadow04': dict(MEADOW, seed=204, size=22),
    'Reeds01': dict(REEDS, seed=401, size=95),
    'Reeds02': dict(REEDS, seed=402, size=70),
    'Reeds03': dict(REEDS, seed=403, size=85),
}


def blade(g, rng, root, length, width, lean_dir, lean, curve, low, tip, broken, mid):
    """One blade: root, mid point at 55% and tip, bent in the plane of lean_dir and up."""
    up = Vector((0, 0, 1))
    a0 = math.radians(lean)
    a1 = a0 + math.radians(lean) * curve * 2 + (math.radians(rng.uniform(35, 65)) if broken else 0)
    seg0, seg1 = length * 0.55, length * 0.45
    d0 = (up * math.cos(a0) + lean_dir * math.sin(a0))
    d1 = (up * math.cos(a1) + lean_dir * math.sin(a1))
    p0 = root
    p1 = p0 + d0 * seg0
    p2 = p1 + d1 * seg1
    # Width across the blade, horizontal and square to the lean, with a little twist.
    side = lean_dir.cross(up).normalized()
    side = (side + lean_dir * rng.uniform(-0.3, 0.3)).normalized()
    top = max(p2.z, p1.z, 1e-3)
    sw = lambda p: (p.z / top) ** 1.5
    g.phase = rng.random()
    c_low, c_tip = rng.choice(low), rng.choice(tip)
    for flip in (False, True):
        a = g.v(p0 - side * width / 2, 0.0)
        b = g.v(p0 + side * width / 2, 0.0)
        c = g.v(p1 + side * width * mid, sw(p1))
        d = g.v(p1 - side * width * mid, sw(p1))
        e = g.v(p2, 1.0)
        if not flip:
            g.f((a, b, c, d), c_low)
            g.f((d, c, e), c_tip)
        else:
            g.f((d, c, b, a), c_low)
            g.f((e, c, d), c_tip)


def build(p, rng):
    g = Geo()
    h = p['size']
    n = rng.randint(*p['blades'])
    root_r = rng.uniform(*p['root']) * (h / sum(p['height']) * 2) ** 0.5
    for i in range(n):
        # Sunflower spread over the root disc, so blades do not clump on one side.
        r = root_r * math.sqrt((i + 0.5) / n)
        a = i * 2.39996 + rng.uniform(-0.3, 0.3)
        root = Vector((math.cos(a) * r, math.sin(a) * r, -0.5))
        outward = Vector((math.cos(a), math.sin(a), 0))
        jitter = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)) * 0.35
        lean_dir = (outward + jitter).normalized()
        lean = p['lean'] * (0.25 + 0.75 * r / root_r) + rng.uniform(-5, 5)
        length = h * rng.uniform(0.55, 1.0) * (1.0 - 0.25 * r / root_r)
        width = rng.uniform(*p['width'])
        blade(g, rng, root, length, width, lean_dir, max(0.0, lean), p['curve'], p['low'], p['tip'],
              rng.random() < p['broken'], p['mid'])
    for i in range(rng.randint(*p.get('heads', (0, 0)))):
        a = rng.uniform(0, math.tau)
        d = Vector((math.cos(a), math.sin(a), 0))
        seed_head(g, rng, d * rng.uniform(0, root_r * 0.6), h * rng.uniform(0.95, 1.15), d, rng.uniform(3, 10))
    return g, 'Ground', None, 60


def seed_head(g, rng, root, length, lean_dir, lean_deg):
    """A thin stem (doubled strip) with a spindle-shaped head at the top."""
    up = Vector((0, 0, 1))
    a = math.radians(lean_deg)
    d = (up * math.cos(a) + lean_dir * math.sin(a)).normalized()
    side = lean_dir.cross(up).normalized()
    stem_top = root + d * length * 0.8
    g.phase = rng.random()
    for flip in (False, True):
        q = (g.v(root - side * 0.4, 0), g.v(root + side * 0.4, 0), g.v(stem_top + side * 0.3, 1), g.v(stem_top - side * 0.3, 1))
        g.f(tuple(reversed(q)) if flip else q, '787D5B')
    u = side
    v = d.cross(u).normalized()
    head_len, r = length * 0.2, length * 0.022
    rows = []
    for t, rr in ((0.0, r * 0.5), (0.3, r), (0.75, r * 0.85)):
        c = stem_top + d * head_len * t
        rows.append([g.v(c + (u * math.cos(k * math.tau / 6) + v * math.sin(k * math.tau / 6)) * rr, 1) for k in range(6)])
    tip = g.v(stem_top + d * head_len, 1)
    for k in range(2):
        for i in range(6):
            j = (i + 1) % 6
            g.f((rows[k][i], rows[k][j], rows[k + 1][j], rows[k + 1][i]), SEED_HEAD if k else SEED_HEAD_DARK)
    for i in range(6):
        g.f((rows[2][i], rows[2][(i + 1) % 6], tip), SEED_HEAD)


if __name__ == '__main__':
    run(VARIANTS, build)
