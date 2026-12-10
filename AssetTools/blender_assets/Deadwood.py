"""Stumps and fallen logs (BlenderAssetList.md batch 1, #14, #15). Category Trees, box collision.

Stump: what a chopped tree leaves. A short flared tube (roots as bumps in the outline, plus 3 or 4 short root
tubes), a cut top in light wood with a darker growth ring, one variant with a jagged splinter on the cut.
Log: a lying, slightly bent trunk with cut ends (light wood, darker ring) and one or two broken branch stubs.
Bark in the trunk browns, darker on one side. No sway.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Deadwood.py -- [Stump01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Matrix, Vector
from _common import Geo, add_tube, bezier, run
from PineUmbrella import trunk_colour

CUT, RING = 'D2AF86', 'A29761'

VARIANTS = {
    'Stump01': dict(seed=1401, kind='stump', height=38, radius=20, splinter=False),
    'Stump02': dict(seed=1402, kind='stump', height=44, radius=17, splinter=True),
    'Log01': dict(seed=1501, kind='log', length=190, radius=20, stubs=2),
    'Log02': dict(seed=1502, kind='log', length=155, radius=17, stubs=1),
}

SIDES = 10


def cut_face(g, centre, normal, rim_ids, rng, ring_frac=0.6):
    """Close a ring of vertices with a cut face: a darker growth ring between the rim and the centre."""
    rim = [g.verts[i] for i in rim_ids]
    inner = [g.v(centre + (p - centre) * ring_frac) for p in rim]
    inner2 = [g.v(centre + (p - centre) * (ring_frac - 0.08)) for p in rim]
    c = g.v(centre + normal * 0.5)
    n = len(rim_ids)
    for i in range(n):
        j = (i + 1) % n
        g.f((rim_ids[i], rim_ids[j], inner[j], inner[i]), CUT)
        g.f((inner[i], inner[j], inner2[j], inner2[i]), RING)
        g.f((inner2[i], inner2[j], c), CUT)


def stump(p, rng):
    g = Geo()
    h, r = p['height'], p['radius']
    a = rng.uniform(0, math.tau)
    bark = trunk_colour(Vector((math.cos(a), math.sin(a), 0)))
    roots = rng.randint(3, 4)
    phase = rng.uniform(0, math.tau)
    rings = []
    tilt = (rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12))
    for z, flare, bump in ((-4, 1.45, 0.35), (h * 0.25, 1.12, 0.12), (h * 0.65, 1.0, 0.03), (h, 1.0, 0.0)):
        ring = []
        for s in range(SIDES):
            t = math.tau * s / SIDES
            rr = r * flare * (1 + bump * max(0.0, math.cos(roots * (t - phase)))) * rng.uniform(0.95, 1.05)
            x, y = math.cos(t) * rr, math.sin(t) * rr
            zz = z + (x * tilt[0] + y * tilt[1] if z == h else 0)
            ring.append(g.v((x, y, zz)))
        rings.append(ring)
    for k in range(3):
        for s in range(SIDES):
            j = (s + 1) % SIDES
            g.fc((rings[k][s], rings[k][j], rings[k + 1][j], rings[k + 1][s]), bark)
    top = sum((g.verts[i] for i in rings[3]), Vector()) / SIDES
    cut_face(g, top, Vector((-tilt[0], -tilt[1], 1)).normalized(), rings[3], rng)
    if p['splinter']:
        # A jagged splinter standing on one side of the cut.
        s0 = rng.randrange(SIDES)
        base = [g.verts[rings[3][(s0 + k) % SIDES]] for k in range(3)]
        inner = [top + (q - top) * 0.55 for q in base]
        peak = (base[1] + inner[1]) / 2 + Vector((0, 0, h * 0.35))
        ids = [g.v(q) for q in base + inner[::-1]]
        pk = g.v(peak)
        for i in range(len(ids)):
            g.f((ids[i], ids[(i + 1) % len(ids)], pk), CUT if i >= 3 else '61422E')
    for i in range(roots):
        t = phase + math.tau * i / roots
        d = Vector((math.cos(t), math.sin(t), 0))
        start = d * r * 0.9 + Vector((0, 0, h * 0.15))
        end = d * r * rng.uniform(1.7, 2.0) + Vector((0, 0, -7))
        add_tube(g, bezier(start, start.lerp(end, 0.5) + Vector((0, 0, 3)), end, 3),
                 [r * 0.34, r * 0.28, r * 0.22, r * 0.17], 5, bark, lambda w: 0.0, cap=False)
    return g, 'Trees', 'box', 35


def log(p, rng):
    g = Geo()
    L, r = p['length'], p['radius']
    a = rng.uniform(0, math.tau)
    bark = trunk_colour(Vector((math.cos(a), math.sin(a), 0)))
    bend = rng.uniform(-0.12, 0.12) * L
    path = bezier(Vector((-L / 2, 0, r * 0.85)), Vector((0, bend, r * 0.9)), Vector((L / 2, 0, r * 0.8)), 6)
    radii = [r * (1.08 - 0.18 * k / 6) for k in range(7)]
    # Build the tube by hand (add_tube leaves the start open and caps with a point), so both ends get a cut.
    from _common import frames
    rows = []
    for q, rr, (t, n, b) in zip(path, radii, frames(path)):
        rows.append([g.v(q + (n * math.cos(s * math.tau / SIDES) + b * math.sin(s * math.tau / SIDES)) * rr
                         * rng.uniform(0.95, 1.05)) for s in range(SIDES)])
    for k in range(len(rows) - 1):
        for s in range(SIDES):
            j = (s + 1) % SIDES
            g.fc((rows[k][s], rows[k][j], rows[k + 1][j], rows[k + 1][s]), bark)
    cut_face(g, path[-1], (path[-1] - path[-2]).normalized(), rows[-1], rng)
    cut_face(g, path[0], (path[0] - path[1]).normalized(), rows[0][::-1], rng)
    for i in range(p['stubs']):
        k = rng.randint(2, 4)
        t = (path[k + 1] - path[k - 1]).normalized()
        side = t.cross(Vector((0, 0, 1))).normalized() * rng.choice((-1, 1))
        d = (side + Vector((0, 0, rng.uniform(0.3, 0.9))) + t * rng.uniform(0.2, 0.6)).normalized()
        start = path[k]
        end = start + d * (r + rng.uniform(18, 30))
        stub = [start, start.lerp(end, 0.6), end]
        add_tube(g, stub, [r * 0.35, r * 0.28, r * 0.22], 6, bark, lambda w: 0.0, cap=False)
        # Broken end: a cut face on the stub.
        from _common import frames as fr
        tt, n, b = fr(stub)[-1]
        rim = [g.v(end + (n * math.cos(s * math.tau / 6) + b * math.sin(s * math.tau / 6)) * r * 0.22) for s in range(6)]
        cut_face(g, end, tt, rim, rng, 0.5)
    return g, 'Trees', 'box', 35


def build(p, rng):
    return stump(p, rng) if p['kind'] == 'stump' else log(p, rng)


if __name__ == '__main__':
    run(VARIANTS, build)
