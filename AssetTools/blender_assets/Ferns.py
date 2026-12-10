"""Ferns / leafy ground plants (BlenderAssetList.md batch 1, #17), forest floor. Category Ground, no collision.

7 to 10 arching fronds from one root. Each frond: a spine that rises and arches over, with serrated leaflets
(a triangle each side per segment, widest in the middle), doubled back to back. Darker near the root, lighter
towards the tip (the bush greens). Sway: 0 at the root, 1 at the frond tips.

  W:/Dev/Blender/blender.exe -b -P blender_assets/Ferns.py -- [Ferns01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, bezier, run

DARK, MID, LIGHT = '36462C', '4C5C38', '6E7850'

VARIANTS = {
    'Ferns01': dict(seed=1701, size=45, fronds=9, width=0.16),
    'Ferns02': dict(seed=1702, size=32, fronds=7, width=0.2),
    'Ferns03': dict(seed=1703, size=50, fronds=10, width=0.13),
}


def frond(g, rng, length, yaw, rise_deg, width):
    d = Vector((math.cos(yaw), math.sin(yaw), 0))
    rise = math.radians(rise_deg)
    root = d * 1.5
    ctrl = root + (d * math.cos(rise) + Vector((0, 0, math.sin(rise)))) * length * 0.85
    tip = root + d * length * rng.uniform(0.6, 0.75) + Vector((0, 0, length * rng.uniform(0.35, 0.55)))
    spine = bezier(root, ctrl, tip, 7)
    side = d.cross(Vector((0, 0, 1))).normalized()
    side = (side + Vector((0, 0, rng.uniform(-0.15, 0.15)))).normalized()
    g.phase = rng.random()
    n = len(spine)
    for flip in (False, True):
        sp = [g.v(q, (k / (n - 1)) ** 1.5) for k, q in enumerate(spine)]
        for k in range(n - 1):
            t = (k + 0.5) / (n - 1)
            w = length * width * math.sin(math.pi * min(1.0, t * 1.1)) + 0.5
            fwd = (spine[k + 1] - spine[k]).normalized()
            colour = MID if t < 0.35 else LIGHT
            if k == 0:
                colour = DARK
            for s in (1, -1):
                e = g.v(spine[k] + side * s * w + fwd * w * 0.35, t ** 1.5)
                face = (sp[k], e, sp[k + 1]) if s == 1 else (sp[k], sp[k + 1], e)
                g.f(tuple(reversed(face)) if flip else face, colour)


def build(p, rng):
    g = Geo()
    n = p['fronds']
    a0 = rng.uniform(0, math.tau)
    for i in range(n):
        yaw = a0 + math.tau * i / n + rng.uniform(-0.25, 0.25)
        frond(g, rng, p['size'] * rng.uniform(0.75, 1.1), yaw, rng.uniform(62, 82), p['width'])
    return g, 'Ground', None, 50


if __name__ == '__main__':
    run(VARIANTS, build)
