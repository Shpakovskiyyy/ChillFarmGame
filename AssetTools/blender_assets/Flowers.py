"""Flowers (BlenderAssetList.md batch 1, #3). Category Ground, no collision.

A small clump: a few grass-like leaves at the base and 4 to 7 thin stems, each with a simple flat head (a
five- or six-petal star, doubled so it shows from below) and a raised centre. One accent colour per variant:
white, pale yellow or lilac; the leaves and stems in the green grass tones. Sway: 0 at the root, 1 at the heads.

The accent colours are not in the ConceptStyle palette (it has no flower colours); they are kept pale and
muted so they read as small accents: white F0E8D0 (the sand light), pale yellow E3CF8E, lilac B4A5C2.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Flowers.py -- [Flowers01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, run, star
from GrassTuft import blade

STEM, LEAF_LOW, LEAF_TIP = '787D5B', ['787D5B', '938756'], ['938756', 'A4AA94']
WHITE, YELLOW, LILAC, CENTRE = 'F0E8D0', 'E3CF8E', 'B4A5C2', 'C3A677'

VARIANTS = {
    'Flowers01': dict(seed=301, size=30, heads=6, petals=[WHITE], centre=CENTRE),
    'Flowers02': dict(seed=302, size=24, heads=5, petals=[YELLOW], centre='A29761'),
    'Flowers03': dict(seed=303, size=34, heads=4, petals=[LILAC], centre=YELLOW),
    'Flowers04': dict(seed=304, size=26, heads=7, petals=[WHITE, YELLOW], centre=CENTRE),
}


def stem_and_head(g, rng, root, length, lean_dir, lean_deg, head_r, petal, centre):
    up = Vector((0, 0, 1))
    a = math.radians(lean_deg)
    d0 = (up * math.cos(a * 0.6) + lean_dir * math.sin(a * 0.6))
    d1 = (up * math.cos(a) + lean_dir * math.sin(a))
    p1 = root + d0 * length * 0.5
    p2 = p1 + d1 * length * 0.5
    side = lean_dir.cross(up).normalized()
    top = p2.z
    g.phase = rng.random()
    wid = 0.45
    for flip in (False, True):
        q = [g.v(root - side * wid, 0), g.v(root + side * wid, 0),
             g.v(p1 + side * wid * 0.8, (p1.z / top) ** 1.5), g.v(p1 - side * wid * 0.8, (p1.z / top) ** 1.5),
             g.v(p2 + side * wid * 0.6, 1), g.v(p2 - side * wid * 0.6, 1)]
        faces = [(q[0], q[1], q[2], q[3]), (q[3], q[2], q[4], q[5])]
        for f in faces:
            g.f(tuple(reversed(f)) if flip else f, STEM)
    # Head: a star facing mostly up, tipped the way the stem leans.
    normal = (up + lean_dir * 0.5).normalized()
    u = lean_dir.cross(normal).normalized()
    v = normal.cross(u)
    n = rng.choice((5, 6))
    pts = star(n, head_r, head_r * 0.45, rng, 0.1, rng.uniform(0, 1))
    ring = [p2 + u * x + v * y + normal * (0.15 * head_r * (i % 2)) for i, (x, y) in enumerate(pts)]
    top_ids = [g.v(p, 1) for p in ring]
    bot_ids = [g.v(p, 1) for p in ring]
    c_top = g.v(p2 + normal * head_r * 0.12, 1)
    c_bot = g.v(p2 - normal * head_r * 0.05, 1)
    k = len(ring)
    for i in range(k):
        j = (i + 1) % k
        g.f((c_top, top_ids[i], top_ids[j]), petal)
        g.f((c_bot, bot_ids[j], bot_ids[i]), petal)
    # Raised centre: a small pyramid.
    cr = head_r * 0.3
    cpts = [p2 + normal * head_r * 0.12 + (u * math.cos(t) + v * math.sin(t)) * cr
            for t in (math.tau * i / 5 for i in range(5))]
    cids = [g.v(p, 1) for p in cpts]
    apex = g.v(p2 + normal * head_r * 0.4, 1)
    for i in range(5):
        g.f((cids[i], cids[(i + 1) % 5], apex), centre)


def build(p, rng):
    g = Geo()
    h = p['size']
    for i in range(rng.randint(5, 7)):
        a = rng.uniform(0, math.tau)
        d = Vector((math.cos(a), math.sin(a), 0))
        blade(g, rng, d * rng.uniform(0, 2.5) + Vector((0, 0, -0.5)), h * rng.uniform(0.3, 0.5),
              rng.uniform(1.5, 2.3), d, rng.uniform(25, 45), 0.5, LEAF_LOW, LEAF_TIP, False, 0.45)
    n = p['heads']
    for i in range(n):
        a = i * 2.39996 + rng.uniform(-0.3, 0.3)
        r = 4.0 * math.sqrt((i + 0.5) / n)
        d = Vector((math.cos(a), math.sin(a), 0))
        stem_and_head(g, rng, d * r + Vector((0, 0, -0.5)), h * rng.uniform(0.7, 1.0), d, rng.uniform(5, 25),
                      h * rng.uniform(0.09, 0.13), rng.choice(p['petals']), p['centre'])
    return g, 'Ground', None, 50


if __name__ == '__main__':
    run(VARIANTS, build)
