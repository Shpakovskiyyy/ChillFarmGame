"""Mushroom clusters (BlenderAssetList.md batch 1, #16), forest floor under trees, forage. Category Ground, no collision.

3 to 6 mushrooms of mixed size round a point: a cream stem (5-sided, slightly bent), a domed cap with the rim
turned down a little, and a gill underside. Cap colours from the earth and sand rows of the palette, so they
sit in the warm look: brown, tan or pale. No sway.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Mushrooms.py -- [Mushrooms01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, add_rings, add_tube, frame_matrix, run

STEM, GILLS = 'ECE1CD', 'D9BD9C'

VARIANTS = {
    'Mushrooms01': dict(seed=1601, count=5, size=(7, 18), cap=('94704D', 'C09F83')),
    'Mushrooms02': dict(seed=1602, count=3, size=(10, 24), cap=('C09F83', 'D9BD9C')),
    'Mushrooms03': dict(seed=1603, count=6, size=(5, 13), cap=('D9BD9C', 'F0E8D0')),
}


def mushroom(g, rng, base, h, lean, cap_cols):
    sr = h * rng.uniform(0.09, 0.12)
    top = base + Vector((lean.x * h * 0.25, lean.y * h * 0.25, h))
    mid = base.lerp(top, 0.5) + lean * h * 0.05
    add_tube(g, [base - Vector((0, 0, 1)), mid, top], [sr * 1.15, sr, sr * 0.9], 5, lambda n: STEM,
             lambda w: 0.0, cap=False)
    cr = h * rng.uniform(0.38, 0.5)
    up = (Vector((0, 0, 1)) + lean * 0.4).normalized()
    mat = frame_matrix(top, up, rng.uniform(0, math.tau))
    n = 9
    ring = lambda r, z: [(math.cos(math.tau * i / n) * r, math.sin(math.tau * i / n) * r, z) for i in range(n)]
    under = ring(sr * 1.1, -cr * 0.05)
    rim = ring(cr, -cr * 0.15)
    upper = ring(cr * 0.9, cr * 0.12)
    crown = ring(cr * 0.55, cr * 0.38)
    dark, light = cap_cols
    add_rings(g, [under, rim, upper, crown], [GILLS, dark, light], mat, lambda w: 0.0, bottom=False,
              cap=((0, 0, cr * 0.48), light))


def build(p, rng):
    g = Geo()
    lo, hi = p['size']
    for i in range(p['count']):
        h = hi if i == 0 else rng.uniform(lo, hi * 0.8)
        a = rng.uniform(0, math.tau)
        d = 0 if i == 0 else rng.uniform(hi * 0.35, hi * 0.8)
        base = Vector((math.cos(a) * d, math.sin(a) * d, 0))
        lean = Vector((math.cos(a), math.sin(a), 0)) * (0.3 if i else 0.05)
        mushroom(g, rng, base, h, lean, p['cap'])
    return g, 'Ground', None, 45


if __name__ == '__main__':
    run(VARIANTS, build)
