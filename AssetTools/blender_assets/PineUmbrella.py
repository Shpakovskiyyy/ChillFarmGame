"""Umbrella pine (BlenderAssetList.md batch 1, #9), the main tree. Category Trees, trunk collision.

A crooked trunk, bare for the lower half or more, forks into 3 or 4 branches (some fork again); each branch
ends in a cluster of thick, flat-bottomed pads with spiky edges: dark underside, mid side, light top
(Docs/ConceptStyle.md). A dead twig low on the trunk. Trunk red-brown, darker on one side.
Sway: 0 on the trunk, rising along the branches, about 1 in the pads.

  W:/Dev/Blender/blender.exe -b -P blender_assets/PineUmbrella.py -- [PineUmbrella01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, add_rings, add_tube, bezier, frame_matrix, organic_ring, organic_shape, run

TRUNK, TRUNK_DARK, TWIG = '61422E', '3E2B1B', '74563A'
PAD_BOTTOM, PAD_SIDE = '3C5435', '55613F'
PAD_TOPS = ['787D5B', '787D5B', '82937E']

VARIANTS = {
    'PineUmbrella01': dict(seed=901, height=450, branches=4, fork=0.56, spread=(95, 135), lean=22),
    'PineUmbrella02': dict(seed=902, height=380, branches=3, fork=0.52, spread=(80, 115), lean=30),
    'PineUmbrella03': dict(seed=903, height=490, branches=4, fork=0.62, spread=(85, 125), lean=12),
}


def trunk_colour(dark_dir):
    return lambda n: TRUNK_DARK if n.x * dark_dir.x + n.y * dark_dir.y > 0.35 else TRUNK


def pad(g, rng, centre, radius, thick, tilt_dir, tilt_deg, sway):
    """Flat-bottomed spiky pad: star outline at the bottom, a smaller star ring above, a low peak."""
    up = Vector((0, 0, 1))
    if tilt_dir.length > 1e-6:
        a = math.radians(tilt_deg)
        up = (Vector((0, 0, math.cos(a))) + tilt_dir.normalized() * math.sin(a)).normalized()
    mat = frame_matrix(centre, up, rng.uniform(0, math.tau))
    # Organic outline (organic_shape): uneven spikes, some merged into lobes, a lumpy oval, edges not flat.
    spikes = rng.randint(6, 9)
    shape = organic_shape(spikes, rng, rng.uniform(0, 1))
    base = organic_ring(shape, radius, 1.0, 0.0, thick * 0.12, rng)
    mid = organic_ring(shape, radius * 0.8, 0.65, thick * 0.55, thick * 0.1, rng, 0.25 * math.pi / spikes)
    top = (rng.uniform(-0.2, 0.2) * radius, rng.uniform(-0.2, 0.2) * radius, thick * rng.uniform(0.85, 1.15))
    g.phase = rng.random()
    add_rings(g, [base, mid], [PAD_SIDE], mat, lambda w: sway,
              bottom=False, cap=(top, rng.choice(PAD_TOPS)))
    # Underside: its own fan so it takes the dark colour.
    c = mat @ Vector((0, 0, thick * 0.04))
    ci = g.v(c, sway)
    ring = [g.v(mat @ Vector(p), sway) for p in base]
    for i in range(len(ring)):
        g.f((ci, ring[(i + 1) % len(ring)], ring[i]), PAD_BOTTOM)


def cluster(g, rng, tip, size, out_dir):
    """Pads round a branch tip: a big one on top, a ring a little lower, tilted outward."""
    thick = size * rng.uniform(0.42, 0.5)
    pad(g, rng, tip + Vector((0, 0, thick * 0.2)), size * rng.uniform(0.95, 1.1), thick, out_dir, 4, 1.0)
    n = rng.randint(3, 5)
    a0 = rng.uniform(0, math.tau)
    for i in range(n):
        a = a0 + math.tau * i / n + rng.uniform(-0.35, 0.35)
        d = Vector((math.cos(a), math.sin(a), 0))
        # Pads on the outer side sit further out, so the crown reads wide.
        reach = size * rng.uniform(0.65, 0.9) * (1.15 if d.dot(out_dir) > 0 else 0.85)
        c = tip + d * reach + Vector((0, 0, -thick * rng.uniform(0.25, 0.7)))
        pad(g, rng, c, size * rng.uniform(0.62, 0.8), thick * rng.uniform(0.8, 0.95), d, rng.uniform(6, 16), 0.9)
    # A lower tier, tucked under the ring, so the cluster is deep rather than a single plate.
    for i in range(rng.randint(2, 3)):
        a = a0 + math.pi / n + math.tau * i / 3 + rng.uniform(-0.3, 0.3)
        d = Vector((math.cos(a), math.sin(a), 0))
        c = tip + d * size * rng.uniform(0.35, 0.55) + Vector((0, 0, -thick * rng.uniform(1.0, 1.3)))
        pad(g, rng, c, size * rng.uniform(0.5, 0.62), thick * 0.8, d, rng.uniform(8, 18), 0.8)


def build(p, rng):
    g = Geo()
    h = p['height']
    fork_z = h * p['fork']
    dark = Vector((math.cos(rng.uniform(0, math.tau)), math.sin(rng.uniform(0, math.tau)), 0)).normalized()
    colour = trunk_colour(dark)

    # Trunk: lean in one direction, crooked on the way up.
    la = rng.uniform(0, math.tau)
    lean = Vector((math.cos(la), math.sin(la), 0)) * p['lean']
    steps = 8
    path, radii = [], []
    wobble = Vector((0, 0, 0))
    for i in range(steps + 1):
        t = i / steps
        if 0 < i < steps:
            wobble += Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)) * 4.0
        path.append(Vector((0, 0, fork_z * t)) + lean * t * t + wobble * min(1.0, t * 2))
        radii.append(17 - 8 * t + (5 if i == 0 else 0))
    path[0].z = -4
    g.phase = 0.0
    add_tube(g, path, radii, 7, colour, lambda w: 0.0, cap=False)
    fork = path[-1]

    # Branches from the fork, outward and up, some forking again near the end.
    tips = []
    n = p['branches']
    a0 = rng.uniform(0, math.tau)
    crown_z = h - h * 0.07
    for i in range(n):
        a = a0 + math.tau * i / n + rng.uniform(-0.3, 0.3)
        d = Vector((math.cos(a), math.sin(a), 0))
        reach = rng.uniform(*p['spread'])
        end = fork + d * reach + lean * 0.4
        end.z = crown_z - rng.uniform(0, 45)
        ctrl = fork + d * reach * 0.25 + Vector((0, 0, (end.z - fork.z) * 0.75))
        start = fork - Vector((0, 0, 18))
        pts = bezier(start, ctrl, end, 6)
        sway = lambda w: max(0.0, (w.z - fork_z) / (h - fork_z)) * 0.6
        g.phase = rng.random()
        add_tube(g, pts, [9 - 4.5 * k / 6 for k in range(7)], 6, colour, sway, cap=True)
        if rng.random() < 0.5 and reach > 90:
            # A second, shorter tip from two thirds of the way along.
            side = Vector((-d.y, d.x, 0)) * rng.choice((-1, 1))
            b0 = pts[4]
            b2 = b0 + (d * 0.4 + side).normalized() * reach * 0.45 + Vector((0, 0, rng.uniform(15, 35)))
            add_tube(g, bezier(b0, b0.lerp(b2, 0.5) + Vector((0, 0, 10)), b2, 3), [5, 4.2, 3.5, 3], 5,
                     colour, sway, cap=True)
            tips.append((b2, d, 0.75))
        tips.append((end, d, 1.0))

    size = h * 0.15
    for tip, d, scale in tips:
        cluster(g, rng, tip, size * scale * rng.uniform(0.9, 1.1), d)

    # Dead twig low on the trunk.
    k = rng.randint(3, 4)
    base = path[k]
    ta = rng.uniform(0, math.tau)
    td = Vector((math.cos(ta), math.sin(ta), 0))
    twig_end = base + td * rng.uniform(45, 65) + Vector((0, 0, rng.uniform(5, 25)))
    twig = bezier(base, base.lerp(twig_end, 0.5) + Vector((0, 0, 12)), twig_end, 3)
    g.phase = rng.random()
    add_tube(g, twig, [4.5, 3.2, 2.2, 1.2], 5, lambda n: TWIG, lambda w: 0.05, cap=True)
    fork2 = twig[2] + (td + Vector((0, 0, 1.2))).normalized() * 22
    add_tube(g, [twig[2], twig[2].lerp(fork2, 0.5), fork2], [2.2, 1.6, 1.0], 4, lambda n: TWIG, lambda w: 0.05)
    return g, 'Trees', 'trunk', 40


# Uniform scale for the game camera (trees read at 2 to 2.5 times the 1.8 m farmer from the game camera, too small); 2026-12-02.
SCALE = 1.5


if __name__ == '__main__':
    run(VARIANTS, build, SCALE)
