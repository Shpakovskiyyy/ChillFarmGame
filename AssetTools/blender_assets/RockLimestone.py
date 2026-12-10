"""Limestone rocks (BlenderAssetList.md batch 1, #6 small, #7 medium, #8 boulder, #19 rubble). Category Rocks.
Rocks get a convex hull; rubble (what a mined rock leaves: a few low chunks on a 0.5 m footprint) none.

Chunky blocks in horizontal layers: each layer an irregular polygon with chamfered corners, extruded with a
chamfer at the bottom and top edge, the top slightly tilted. Upper layers are smaller and offset. One layer
may be split by a crack (a narrow gap, one half a little lower). Colours by facing, palette only: light top,
warm front, cooler side, sage shadow under overhangs (Docs/ConceptStyle.md). No sway.

  W:/Dev/Blender/blender.exe -b -P blender_assets/RockLimestone.py -- [RockLimestoneMedium01 ...]
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
from _common import Geo, run

TOP, FRONT, SIDE, SHADOW = 'ECE1CD', 'DAC29C', 'CABC9F', 'A4AA94'
WARM = Vector((-0.45, -0.89, 0))   # faces turned this way take the warm front colour

# width = widest side of the bottom layer (cm); layers = slab heights as fractions of the width;
# rough (0..1, default 0.6) = broken corners and leaning, uneven faces
VARIANTS = {
    'RockLimestoneSmall01': dict(seed=601, width=50, layers=(0.42, 0.3), crack=0.0),
    'RockLimestoneSmall02': dict(seed=602, width=38, layers=(0.55,), crack=1.0),
    'RockLimestoneSmall03': dict(seed=603, width=60, layers=(0.3, 0.25), crack=0.0),
    'RockLimestoneMedium01': dict(seed=701, width=115, layers=(0.32, 0.26, 0.18), crack=1.0),
    'RockLimestoneMedium02': dict(seed=702, width=95, layers=(0.42, 0.36), crack=0.0, chip=True),
    'RockLimestoneMedium03': dict(seed=703, width=120, layers=(0.34, 0.24), crack=1.0, chip=True),
    'RockLimestoneBoulder01': dict(seed=801, width=190, layers=(0.4, 0.32, 0.2), crack=1.0, chip=True, shrink=(0.8, 0.9), rough=1.0),
    'RockLimestoneBoulder02': dict(seed=802, width=170, layers=(0.46, 0.34, 0.16), crack=1.0, chip=True, shrink=(0.78, 0.9), rough=1.0),
    'RockRubble01': dict(seed=1901, rubble=7, width=50),
    'RockRubble02': dict(seed=1902, rubble=5, width=45),
}


def colour(n):
    if n.z > 0.55:
        return TOP
    if n.z < -0.35:
        return SHADOW
    return FRONT if n.x * WARM.x + n.y * WARM.y > 0.1 else SIDE


def outline(rng, rx, ry, corners, rough=0.0):
    """Irregular convex polygon on an ellipse (counter-clockwise); rough widens the radius and angle jitter."""
    pts = []
    for i in range(corners):
        a = math.tau * (i + rng.uniform(-0.25 - 0.15 * rough, 0.25 + 0.15 * rough)) / corners
        r = rng.uniform(0.75 - 0.2 * rough, 1.05 + 0.05 * rough)
        pts.append(Vector((math.cos(a) * rx * r, math.sin(a) * ry * r, 0)))
    return convex(pts)


def convex(pts):
    pts = sorted(pts, key=lambda p: (p.x, p.y))
    cross = lambda o, a, b: (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x)
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def clip(poly, origin, normal):
    """Keep the part of a convex polygon on the +normal side of a line (Sutherland-Hodgman)."""
    out = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        da, db = (a - origin).dot(normal), (b - origin).dot(normal)
        if da >= 0:
            out.append(a)
        if (da >= 0) != (db >= 0):
            out.append(a.lerp(b, da / (da - db)))
    return out


def chamfer_corners(poly, cut, rng):
    out = []
    n = len(poly)
    for i in range(n):
        prev, p, nxt = poly[i - 1], poly[i], poly[(i + 1) % n]
        c = cut * rng.uniform(0.7, 1.2)
        c1 = min(c, (prev - p).length * 0.35)
        c2 = min(c, (nxt - p).length * 0.35)
        out.append(p + (prev - p).normalized() * c1)
        out.append(p + (nxt - p).normalized() * c2)
    return out


def break_corners(poly, rng, rough):
    """Knock off 1 or 2 corners with a straight cut, so the outline is not an even ellipse."""
    if rough <= 0:
        return poly
    for _ in range(rng.choice((1, 2))):
        centre = sum(poly, Vector()) / len(poly)
        p = rng.choice(poly)
        inward = (centre - p)
        if inward.length < 1e-3:
            continue
        normal = (inward.normalized() + Vector((rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4), 0))).normalized()
        cut = clip(poly, p + inward * rng.uniform(0.1, 0.22) * rough, normal)
        if len(cut) >= 3:
            poly = cut
    return poly


def merge_close(poly, min_len):
    """Drop outline points closer than min_len to the previous kept one: a cut that lands next to a corner
    leaves near-duplicate points, which the chamfer and jitter would fold into a spike."""
    out = [poly[0]]
    for p in poly[1:]:
        if (p - out[-1]).length >= min_len:
            out.append(p)
    if len(out) > 3 and (out[0] - out[-1]).length < min_len:
        out.pop()
    return out if len(out) >= 3 else poly


def inset(poly, d):
    centre = sum(poly, Vector()) / len(poly)
    return [centre + (p - centre) * max(0.5, 1 - d / max((p - centre).length, 1e-3)) for p in poly]


def slab(g, poly, z0, z1, chamfer, tilt, rng=None, rough=0.0):
    """Extrude a polygon from z0 to z1 with chamfered bottom and top edges; the top tilted by tilt (dx, dy).
    rough (with rng) jitters the side rings in and out and the top edge up and down, so the faces lean and
    the top is uneven instead of a clean prism."""
    top_z = lambda p, z: z + p.x * tilt[0] + p.y * tilt[1]
    lo_in, full = inset(poly, chamfer), poly
    # Jitter scaled to the polygon, so a small half of a cracked layer does not turn into shards.
    centre = sum(poly, Vector()) / len(poly)
    size = min((p - centre).length for p in poly)
    amp = min(chamfer, size * 0.12)
    j = (lambda a: rng.uniform(-a, a) * rough) if rng and rough > 0 else (lambda a: 0.0)
    side = lambda p: Vector((p.x + j(amp * 0.5), p.y + j(amp * 0.5), 0))
    rings = [[(p.x, p.y, z0) for p in lo_in],
             [(q.x, q.y, z0 + chamfer + j(amp * 0.25)) for q in map(side, full)],
             [(q.x, q.y, top_z(p, z1 - chamfer) + j(amp * 0.35)) for p, q in zip(full, map(side, full))],
             [(p.x, p.y, top_z(p, z1) + j(amp * 0.35)) for p in inset(poly, chamfer * 1.2)]]
    ids = [[g.v(r) for r in ring] for ring in rings]
    n = len(poly)
    for k in range(3):
        for i in range(n):
            j = (i + 1) % n
            g.fc((ids[k][i], ids[k][j], ids[k + 1][j], ids[k + 1][i]), colour)
    for ring, flip in ((ids[0], True), (ids[3], False)):
        cx = sum((g.verts[i] for i in ring), Vector()) / n
        c = g.v(cx)
        for i in range(n):
            a, b = ring[i], ring[(i + 1) % n]
            g.fc((c, b, a) if flip else (a, b, c), colour)
    return min(top_z(p, z1) for p in full)


def area(poly):
    return abs(sum(a.x * b.y - b.x * a.y for a, b in zip(poly, poly[1:] + poly[:1]))) / 2


def layer(g, rng, poly, z0, height, chamfer, crack, rough=0.0):
    t = 0.06 + 0.05 * rough
    tilt = (rng.uniform(-t, t), rng.uniform(-t, t))
    if not crack:
        return slab(g, poly, z0, z0 + height, chamfer, tilt, rng, rough)
    # Split along a chord near the middle; each half pulled back from it, one half a little lower.
    centre = sum(poly, Vector()) / len(poly)
    a = rng.uniform(0, math.tau)
    normal = Vector((math.cos(a), math.sin(a), 0))
    origin = centre + normal * rng.uniform(-0.1, 0.1) * (poly[0] - centre).length
    gap = max(1.5, chamfer * 0.5)
    tops = []
    for side, drop in ((1, 0.0), (-1, rng.uniform(0.06, 0.14) * height)):
        half = clip(poly, origin + normal * side * gap, normal * side)
        # A sliver along the edge reads as a shard, not a crack: leave that side broken off instead.
        if len(half) >= 3 and area(half) > 0.3 * area(poly):
            tops.append(slab(g, chamfer_corners(half, chamfer * 0.8, rng), z0, z0 + height - drop, chamfer, tilt,
                             rng, rough))
    return min(tops) if tops else slab(g, poly, z0, z0 + height, chamfer, tilt, rng, rough)


def rubble(p, rng):
    g = Geo()
    placed = []
    for i in range(p['rubble']):
        cw = p['width'] * (0.42 if i == 0 else rng.uniform(0.18, 0.3))
        for _ in range(30):
            a = rng.uniform(0, math.tau)
            d = 0 if i == 0 else rng.uniform(cw * 0.4, p['width'] / 2 - cw * 0.4)
            c = Vector((math.cos(a) * d, math.sin(a) * d, 0))
            if all((c - q).length > (cw + qw) * 0.4 for q, qw in placed):
                break
        placed.append((c, cw))
        shape = [c + q for q in chamfer_corners(outline(rng, cw / 2, cw / 2 * rng.uniform(0.55, 0.85), rng.randint(4, 6)),
                                                 cw * 0.08, rng)]
        slab(g, shape, -cw * 0.05, cw * rng.uniform(0.3, 0.5), cw * 0.07,
             (rng.uniform(-0.2, 0.2), rng.uniform(-0.2, 0.2)))
    return g, 'Rocks', None, 12


def build(p, rng):
    if p.get('rubble'):
        return rubble(p, rng)
    g = Geo()
    w = p['width']
    rx, ry = w / 2, w / 2 * rng.uniform(0.6, 0.8)
    chamfer = w * 0.05
    rough = p.get('rough', 0.6)
    poly = outline(rng, rx, ry, rng.randint(5, 7), rough)
    poly0 = poly
    z = -w * 0.03                                   # sunk a little, so it sits in the ground
    crack_layer = rng.randrange(len(p['layers'])) if rng.random() < p['crack'] else -1
    shift = Vector((0, 0, 0))
    for k, frac in enumerate(p['layers']):
        h = w * frac
        # Chamfer in proportion to this layer, so the small top layers keep flat faces between the cuts.
        lc = sum(poly, Vector()) / len(poly)
        ch = min(chamfer, 0.12 * min((q - lc).length for q in poly))
        broken = merge_close(break_corners(poly, rng, rough), ch * 3)
        shape = chamfer_corners(broken, ch, rng)
        z = layer(g, rng, [q + shift for q in shape], z, h * rng.uniform(1 - 0.15 * rough, 1 + 0.1 * rough),
                  ch, k == crack_layer, rough) - ch * 0.6
        # The next layer: smaller, turned a little, pushed off-centre but inside this one.
        s = rng.uniform(*p.get('shrink', (0.62, 0.82)))
        a = rng.uniform(-0.35, 0.35)
        ca, sa = math.cos(a), math.sin(a)
        poly = [Vector((q.x * ca - q.y * sa, q.x * sa + q.y * ca, 0)) * s for q in poly]
        off = rng.uniform(0, math.tau)
        shift = shift + Vector((math.cos(off), math.sin(off), 0)) * w * (1 - s) * 0.55
    if p.get('chip'):
        # A loose chunk resting against the base.
        a = rng.uniform(0, math.tau)
        d = Vector((math.cos(a), math.sin(a), 0))
        edge = max(poly0, key=lambda q: q.dot(d))
        cw = w * rng.uniform(0.22, 0.3)
        c = edge.normalized() * (edge.length + cw * 0.15)
        chip = [c + q for q in chamfer_corners(outline(rng, cw / 2, cw / 2 * 0.75, 5, rough), cw * 0.08, rng)]
        slab(g, chip, -w * 0.02, cw * 0.55, cw * 0.07, (rng.uniform(-0.15, 0.15), rng.uniform(-0.15, 0.15)),
             rng, rough)
    return g, 'Rocks', 'hull', 12


if __name__ == '__main__':
    run(VARIANTS, build)
