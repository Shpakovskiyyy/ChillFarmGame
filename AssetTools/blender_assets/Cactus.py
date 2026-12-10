"""Cacti and succulents (BlenderAssetList.md batch 1, #18), desert. Category Bushes.

Muted sage, never bright green (ConceptStyle.md: 82937E, A4AA94, 787D5B).
  Cactus01: a ribbed column with two arms that turn upward, 1.4 m (box collision).
  Cactus02: a cluster of three short ribbed barrels, one with a pale yellow flower, 0.5 m (box collision).
  Succulent01: a rosette of thick pointed leaves, 0.4 m wide (no collision).
Ribs alternate two tones, tops take the light tone. No sway.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Cactus.py -- [Cactus01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, bezier, frames, frame_matrix, run, star

LIGHT, MID, DARK = 'A4AA94', '82937E', '787D5B'
FLOWER, FLOWER_CENTRE = 'E3CF8E', 'C3A677'

VARIANTS = {
    'Cactus01': dict(seed=1801, kind='column', height=140),
    'Cactus02': dict(seed=1802, kind='barrels', height=50),
    'Succulent01': dict(seed=1803, kind='rosette', height=24, width=42),
}


def ribbed(g, path, radii, ribs, dome=True):
    """Ribbed tube: rings of 2 * ribs points, alternating full and 0.8 radius; a domed top."""
    rows = []
    fr = frames(path)
    for q, r, (t, n, b) in zip(path, radii, fr):
        row = []
        for s in range(ribs * 2):
            a = math.pi * s / ribs
            rr = r * (1.0 if s % 2 == 0 else 0.8)
            row.append(g.v(q + (n * math.cos(a) + b * math.sin(a)) * rr))
        rows.append(row)
    if dome:
        t, n, b = fr[-1]
        for f, up in ((0.7, 0.35), (0.35, 0.6)):
            q = path[-1] + t * radii[-1] * up
            rows.append([g.v(q + (n * math.cos(math.pi * s / ribs) + b * math.sin(math.pi * s / ribs))
                             * radii[-1] * f * (1.0 if s % 2 == 0 else 0.85)) for s in range(ribs * 2)])
    m = ribs * 2
    for k in range(len(rows) - 1):
        for s in range(m):
            j = (s + 1) % m
            idx = (rows[k][s], rows[k][j], rows[k + 1][j], rows[k + 1][s])
            nz = g.normal(idx).z
            g.f(idx, LIGHT if nz > 0.55 else (MID if s % 2 == 0 else DARK))
    if dome:
        t = fr[-1][0]
        apex = g.v(path[-1] + t * radii[-1] * 0.72)
        for s in range(m):
            g.f((rows[-1][s], rows[-1][(s + 1) % m], apex), LIGHT)
    return path[-1] + fr[-1][0] * radii[-1] * 0.72


def column(p, rng):
    g = Geo()
    h = p['height']
    r = h * 0.1
    path = [Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), h * t)) * 1 for t in (0, 0.25, 0.5, 0.75, 0.92)]
    path[0].z = -4
    ribbed(g, path, [r * 1.05, r, r, r * 0.97, r * 0.9], 8)
    a0 = rng.uniform(0, math.tau)
    for i, (z, reach, rise) in enumerate(((0.38, 0.28, 0.32), (0.55, 0.22, 0.25))):
        a = a0 + math.pi * i + rng.uniform(-0.4, 0.4)
        d = Vector((math.cos(a), math.sin(a), 0))
        start = Vector((0, 0, h * z))
        elbow = start + d * h * reach
        end = elbow + Vector((0, 0, h * rise))
        pts = bezier(start, elbow, end, 5)
        ribbed(g, pts, [r * 0.62] * 6, 6)
    return g, 'Bushes', 'box', 30


def barrels(p, rng):
    g = Geo()
    h = p['height']
    tops = []
    for i, (hh, rr, d) in enumerate(((1.0, 0.36, 0.0), (0.62, 0.28, 0.4), (0.45, 0.24, 0.42))):
        a = rng.uniform(0, math.tau) + i * 2.1
        c = Vector((math.cos(a), math.sin(a), 0)) * h * d
        H, R = h * hh * rng.uniform(0.9, 1.05), h * rr
        path = [c + Vector((0, 0, -3)), c + Vector((0, 0, H * 0.35)), c + Vector((0, 0, H * 0.7))]
        tops.append(ribbed(g, path, [R * 0.85, R, R * 0.9], 9))
    # A small flower on the tallest barrel.
    t = tops[0]
    mat = frame_matrix(t, (0, 0, 1), rng.uniform(0, math.tau))
    pts = star(6, h * 0.08, h * 0.035, rng, 0.1)
    ring = [g.v(mat @ Vector((x, y, h * 0.015))) for x, y in pts]
    c = g.v(mat @ Vector((0, 0, h * 0.03)))
    for i in range(len(ring)):
        g.f((c, ring[i], ring[(i + 1) % len(ring)]), FLOWER)
    return g, 'Bushes', 'box', 30


def rosette(p, rng):
    g = Geo()
    h, w = p['height'], p['width']
    for tier, (count, reach, rise) in enumerate(((9, 0.5, 0.25), (7, 0.36, 0.6), (5, 0.2, 0.95))):
        a0 = rng.uniform(0, math.tau)
        for i in range(count):
            a = a0 + math.tau * i / count + rng.uniform(-0.15, 0.15)
            d = Vector((math.cos(a), math.sin(a), 0))
            side = Vector((-d.y, d.x, 0))
            base = d * w * 0.04
            tip = d * w * reach * rng.uniform(0.9, 1.05) + Vector((0, 0, h * rise * rng.uniform(0.9, 1.05)))
            mid = base.lerp(tip, 0.4) + Vector((0, 0, h * 0.06))
            bw = w * (0.075 - 0.012 * tier)
            # Thick leaf: a flat-ish top and a keel below, narrowing to the tip.
            l, r_, k = mid + side * bw, mid - side * bw, mid - Vector((0, 0, bw * 0.6))
            bl, br, bk = base + side * bw * 0.6, base - side * bw * 0.6, base - Vector((0, 0, 2))
            ids = [g.v(q) for q in (bl, br, bk, l, r_, k, tip)]
            BL, BR, BK, L, R, K, T = ids
            for f, c in (((BL, BR, R, L), LIGHT), ((L, R, T), LIGHT), ((BR, BK, K, R), MID),
                         ((BK, BL, L, K), MID), ((R, K, T), MID), ((K, L, T), DARK)):
                g.f(f, c)
    return g, 'Bushes', None, 30


def build(p, rng):
    return {'column': column, 'barrels': barrels, 'rosette': rosette}[p['kind']](p, rng)


if __name__ == '__main__':
    run(VARIANTS, build)
