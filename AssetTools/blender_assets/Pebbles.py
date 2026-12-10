"""White pebbles (BlenderAssetList.md batch 1, #5). Category Ground, no collision.

A small group of rounded, flattened white stones (the only round stones in the look, ConceptStyle.md): each a
low-poly squashed spheroid (a ring of 7 or 8 points with a top and a bottom point, plus a mid-upper ring),
light top, slightly warmer side. Placed loosely, a bigger one or two with smaller ones round them. No sway.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Pebbles.py -- [Pebbles01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, add_rings, frame_matrix, run

TOP, SIDE = 'F0E8D0', 'E7D4B6'

VARIANTS = {
    'Pebbles01': dict(seed=501, count=6, spread=14, size=(4, 9)),
    'Pebbles02': dict(seed=502, count=4, spread=9, size=(3, 7)),
    'Pebbles03': dict(seed=503, count=9, spread=18, size=(3, 10)),
}


def stone(g, rng, centre, r, yaw):
    n = rng.randint(7, 8)
    flat = rng.uniform(0.4, 0.6)
    stretch = rng.uniform(1.0, 1.5)
    rings = []
    for z, rr in ((0.0, 0.75), (0.35, 1.0), (0.75, 0.75)):
        ring = []
        for i in range(n):
            a = math.tau * (i + rng.uniform(-0.15, 0.15)) / n
            k = rr * rng.uniform(0.9, 1.05)
            ring.append((math.cos(a) * r * k * stretch, math.sin(a) * r * k, z * r * flat * 2 - r * 0.15))
        rings.append(ring)
    mat = frame_matrix(centre, (rng.uniform(-0.1, 0.1), rng.uniform(-0.1, 0.1), 1), yaw)
    add_rings(g, rings, [SIDE, TOP], mat, lambda w: 0.0, bottom=True,
              cap=((0, 0, r * flat * 2 - r * 0.1), TOP))


def build(p, rng):
    g = Geo()
    placed = []
    lo, hi = p['size']
    for i in range(p['count']):
        r = hi if i == 0 else rng.uniform(lo, hi * 0.8)
        for _ in range(30):     # find a spot that does not overlap the others too much
            a = rng.uniform(0, math.tau)
            d = rng.uniform(0, p['spread']) if i else 0
            c = Vector((math.cos(a) * d, math.sin(a) * d, 0))
            if all((c - q).length > (r + qr) * 0.8 for q, qr in placed):
                break
        placed.append((c, r))
        stone(g, rng, c, r, rng.uniform(0, math.tau))
    return g, 'Ground', None, 50


if __name__ == '__main__':
    run(VARIANTS, build)
