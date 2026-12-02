# Draws the world-filling test concepts (front views on a plain background) for the Hunyuan3D
# pipeline: Art/Concepts/<name>.png, 1024 x 1024. Flat colours from the palette in
# Docs/ConceptStyle.md, two or three tones per part (light from above), no outlines, no ground shadow.
# Deterministic: the same seed draws the same picture.
#
#   python Art/Concepts/draw_concepts.py

import math
import os
import random

from PIL import Image, ImageDraw

SIZE = 1024
SS = 4  # supersampling for smooth edges
BACKGROUND = (255, 255, 255)
OUT = os.path.dirname(os.path.abspath(__file__))

PALETTE = {
    "leaf_dark": (60, 84, 53),
    "leaf_mid": (85, 97, 63),
    "leaf_light": (120, 125, 91),
    "leaf_sage": (130, 147, 126),
    "bush_dark": (54, 70, 44),
    "bush_mid": (76, 92, 56),
    "bush_light": (110, 120, 80),
    "trunk": (97, 66, 46),
    "trunk_dark": (62, 43, 27),
    "rock_top": (236, 225, 205),
    "rock_face": (218, 194, 156),
    "rock_side": (202, 188, 159),
    "rock_shadow": (164, 170, 148),
    "ground_shadow": (225, 222, 214),
}


def s(v):
    return v * SS


def spiky_pad(rng, cx, cy, rx, ry, spikes, depth=0.18, bottom_squash=0.45, jitter=0.08):
    """A foliage clump: an ellipse with a spiky edge and a flatter underside."""
    points = []
    n = spikes * 2
    phase = rng.uniform(0, math.pi)
    for i in range(n):
        a = phase + 2 * math.pi * i / n
        r = (1.0 if i % 2 == 0 else 1.0 - depth) * (1.0 + rng.uniform(-jitter, jitter))
        x = cx + math.cos(a) * rx * r
        dy = math.sin(a) * ry * r
        if dy > 0:
            dy *= bottom_squash
        points.append((s(x), s(cy + dy)))
    return points


def draw_clump(draw, rng, cx, cy, rx, ry, spikes, dark, mid, light):
    # Dark underside, mid body shifted up, light cap on top: reads as a lit pad from the front.
    draw.polygon(spiky_pad(rng, cx, cy + ry * 0.12, rx, ry, spikes), fill=dark)
    draw.polygon(spiky_pad(rng, cx, cy - ry * 0.08, rx * 0.9, ry * 0.8, spikes), fill=mid)
    draw.polygon(spiky_pad(rng, cx - rx * 0.08, cy - ry * 0.35, rx * 0.6, ry * 0.45, max(5, spikes - 3), depth=0.14), fill=light)


def tapered_limb(draw, path, w0, w1, light, dark):
    """A branch or trunk along a polyline, wide at the start, with a darker right side."""
    left, right = [], []
    for i, (x, y) in enumerate(path):
        t = i / (len(path) - 1)
        w = w0 + (w1 - w0) * t
        if i < len(path) - 1:
            nx, ny = path[i + 1]
        else:
            px, py = path[i - 1]
            nx, ny = 2 * x - px, 2 * y - py
        dx, dy = nx - x, ny - y
        length = math.hypot(dx, dy) or 1.0
        ox, oy = -dy / length * w / 2, dx / length * w / 2
        left.append((s(x + ox), s(y + oy)))
        right.append((s(x - ox), s(y - oy)))
    draw.polygon(left + right[::-1], fill=light)
    # Shadow side: the right third.
    shade = [((l[0] * 2 + r[0]) / 3, (l[1] * 2 + r[1]) / 3) for l, r in zip(left, right)]
    draw.polygon(shade + right[::-1], fill=dark)


def bend(x0, y0, x1, y1, sway, steps=12):
    """Points from (x0, y0) to (x1, y1), bowed sideways by sway pixels."""
    points = []
    for i in range(steps + 1):
        t = i / steps
        x = x0 + (x1 - x0) * t + math.sin(t * math.pi) * sway
        y = y0 + (y1 - y0) * t
        points.append((x, y))
    return points


def ground_shadow(draw, cx, y, rx):
    # Off on purpose: the generator builds a drawn ground shadow into the mesh as a flat disc.
    pass


def new_canvas():
    image = Image.new("RGB", (s(SIZE), s(SIZE)), BACKGROUND)
    return image, ImageDraw.Draw(image)


def save(image, name):
    image = image.resize((SIZE, SIZE), Image.LANCZOS)
    path = os.path.join(OUT, name + ".png")
    image.save(path)
    print(path)


def draw_pine(seed=3):
    """Umbrella pine: a tall, slightly crooked trunk forking into three branches, each carrying a cluster
    of thick, spiky pads; together they make a wide crown that sits high, the trunk bare below it."""
    rng = random.Random(seed)
    image, draw = new_canvas()
    p = PALETTE
    base_x, base_y = 520, 960
    ground_shadow(draw, base_x, base_y, 170)

    fork = (500, 500)
    tapered_limb(draw, bend(base_x, base_y, *fork, sway=-28), 58, 32, p["trunk"], p["trunk_dark"])
    branches = [((290, 330), 30), ((540, 230), -18), ((770, 350), 25), ((640, 430), 10)]
    for end, sway in branches:
        tapered_limb(draw, bend(*fork, *end, sway=sway, steps=10), 28, 12, p["trunk"], p["trunk_dark"])
    # A short dead twig off the bare trunk, for character.
    tapered_limb(draw, bend(498, 690, 610, 640, sway=-8, steps=6), 12, 4, p["trunk"], p["trunk_dark"])

    # Each branch ends in a cluster: one big pad and two smaller ones beside and below it.
    clusters = [((290, 330), 150), ((540, 230), 140), ((770, 350), 130), ((640, 430), 95)]
    pads = []
    for (x, y), r in clusters:
        pads.append((x - r * 0.55, y + r * 0.18, r * 0.62, 0.62))
        pads.append((x + r * 0.55, y + r * 0.15, r * 0.58, 0.62))
        pads.append((x, y - r * 0.12, r, 1.0))
    # Back to front: lower pads first so the upper ones overlap them.
    for (cx, cy, rx, scale) in sorted(pads, key=lambda pad: pad[1]):
        draw_clump(draw, rng, cx, cy, rx, rx * 0.5, 9 + int(4 * scale), p["leaf_dark"], p["leaf_mid"], p["leaf_light"])
    save(image, "Pine_Front")


def draw_bush(seed=7):
    """Scrub bush: a low mound of overlapping spiky clumps, wider than tall, sitting on the ground."""
    rng = random.Random(seed)
    image, draw = new_canvas()
    p = PALETTE
    ground_shadow(draw, 512, 765, 320)
    clumps = [
        (330, 700, 170, 120, 11),
        (690, 700, 180, 125, 11),
        (512, 640, 230, 170, 13),
        (420, 540, 150, 110, 10),
        (610, 520, 160, 115, 10),
    ]
    for (cx, cy, rx, ry, spikes) in clumps:
        draw_clump(draw, rng, cx, cy, rx, ry, spikes, p["bush_dark"], p["bush_mid"], p["bush_light"])
    # Short bare twigs at the edges.
    for (x0, y0, x1, y1) in [(250, 690, 190, 640), (780, 680, 850, 625)]:
        tapered_limb(draw, bend(x0, y0, x1, y1, sway=6, steps=5), 9, 3, p["trunk"], p["trunk_dark"])
    save(image, "Bush_Front")


def draw_rock(seed=11):
    """Limestone boulder, seen slightly from above: two chunky layers with a flat, uneven top, chamfered
    corners and straight cut faces; light top, warm front, cooler side, sage shadow under the overhang."""
    image, draw = new_canvas()
    p = PALETTE
    ground_shadow(draw, 520, 815, 350)

    def poly(points, colour):
        draw.polygon([(s(x), s(y)) for x, y in points], fill=colour)

    # Lower layer: wide, low, irregular.
    poly([(185, 690), (230, 620), (420, 585), (760, 595), (880, 640), (905, 700), (860, 805), (240, 812), (175, 760)], p["rock_face"])
    poly([(230, 620), (420, 585), (760, 595), (880, 640), (700, 660), (430, 655)], p["rock_top"])
    poly([(880, 640), (905, 700), (860, 805), (735, 810), (750, 668)], p["rock_side"])
    poly([(185, 690), (230, 620), (430, 655), (330, 700)], p["rock_side"])
    # Upper layer: set back to the left, taller, a sloped chamfer on its right.
    poly([(255, 470), (330, 400), (560, 375), (690, 405), (735, 470), (720, 600), (285, 612), (240, 560)], p["rock_face"])
    poly([(330, 400), (560, 375), (690, 405), (600, 432), (380, 440)], p["rock_top"])
    poly([(690, 405), (735, 470), (720, 600), (630, 604), (640, 455), (600, 432)], p["rock_side"])
    poly([(255, 470), (330, 400), (380, 440), (300, 485)], p["rock_side"])
    # Shadow where the upper layer overhangs the lower one.
    poly([(285, 612), (720, 600), (700, 640), (320, 648)], p["rock_shadow"])
    # One crack along the layering, one diagonal chip.
    poly([(300, 520), (610, 512), (612, 522), (302, 530)], p["rock_side"])
    poly([(520, 700), (600, 760), (590, 768), (512, 708)], p["rock_side"])
    save(image, "Rock_Front")


if __name__ == "__main__":
    draw_pine()
    draw_bush()
    draw_rock()
