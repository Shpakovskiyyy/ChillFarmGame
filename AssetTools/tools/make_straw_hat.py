"""Woven straw hat as a separate, swappable character part.

blender.exe -b --factory-startup --python-exit-code 1 -P make_straw_hat.py -- <out.glb> [--radius 0.30]

Built around the Z axis with the brim junction at z = 0, so the origin is the seat of the crown.
A dark shell carries the shape; slightly puffed tiles laid over it in staggered rows give the weave.
"""
import argparse
import math
import sys

import bmesh
import bpy
from mathutils import Vector

# Profiles are (r, z) in brim radii, ordered so that (tangent.z, -tangent.r) points out of the surface.
CROWN_R, CROWN_H, THICK = 0.57, 0.62, 0.040
BRIM_R, BRIM_DROP = 0.95, 0.085
ROLL = 0.048

ROW, TILE = 0.082, 0.125      # row height along the profile, tile length along the ring
GAP, PUFF = 0.0045, 0.013
STRAW = [(0.915, 0.465, 0.065), (0.855, 0.420, 0.055), (0.955, 0.515, 0.085)]  # linear RGB
GROOVE = (0.290, 0.115, 0.018)


def dome(radius, height, steps=28):
    """Rounded crown from the apex down to z = 0 (superellipse: fuller than a hemisphere)."""
    points = []
    for i in range(steps + 1):
        a = math.pi / 2 * i / steps
        points.append((radius * math.sin(a) ** 0.85, height * math.cos(a) ** 0.85))
    return points


def brim(r0, r1, z0, z1, steps=10):
    """Gently drooping brim between two radii."""
    return [(r0 + (r1 - r0) * t, z0 + (z1 - z0) * t * t) for t in (i / steps for i in range(steps + 1))]


def roll(centre_r, centre_z, radius, steps=14):
    """Outer edge roll: from the brim's upper face, round the outside, to its lower face."""
    return [(centre_r + radius * math.sin(a), centre_z + radius * math.cos(a))
            for a in (math.pi * i / steps for i in range(steps + 1))]


class Profile:
    def __init__(self, points):
        self.points = [Vector(p) for p in points]
        self.length = [0.0]
        for a, b in zip(self.points, self.points[1:]):
            self.length.append(self.length[-1] + (b - a).length)

    def at(self, s):
        """Position and outward normal, both (r, z), at arc length s."""
        s = min(max(s, 0.0), self.length[-1])
        i = 1
        while self.length[i] < s and i < len(self.length) - 1:
            i += 1
        a, b = self.points[i - 1], self.points[i]
        span = self.length[i] - self.length[i - 1] or 1.0
        t = (s - self.length[i - 1]) / span
        d = (b - a).normalized()
        return a.lerp(b, t), Vector((-d.y, d.x))


def ring_point(pos, normal, lift, angle):
    r, z = max(pos.x + normal.x * lift, 0.0), pos.y + normal.y * lift
    return (r * math.cos(angle), r * math.sin(angle), z)


def shell(bm, profile, radius, segments=64, index=0):
    rows = max(6, round(profile.length[-1] / 0.065))
    grid = []
    for j in range(rows + 1):
        pos, normal = profile.at(profile.length[-1] * j / rows)
        grid.append([bm.verts.new(Vector(ring_point(pos, normal, 0.0, 2 * math.pi * k / segments)) * radius)
                     for k in range(segments)])
    for j in range(rows):
        for k in range(segments):
            quad = (grid[j][k], grid[j + 1][k], grid[j + 1][(k + 1) % segments], grid[j][(k + 1) % segments])
            bm.faces.new(quad).material_index = index


def tiles(bm, profile, radius, row_height=ROW, tile_length=TILE, nv=2):
    total = profile.length[-1]
    rows = max(1, round(total / row_height))
    for row in range(rows):
        s0, s1 = total * row / rows + GAP, total * (row + 1) / rows - GAP
        mid_r = profile.at((s0 + s1) / 2)[0].x
        count = max(3, round(2 * math.pi * mid_r / tile_length))
        step = 2 * math.pi / count
        shift = step * (0.5 * (row % 2) + 0.13 * row)
        for n in range(count):
            half_gap = GAP / max(mid_r, 0.05)
            a0, a1 = shift + n * step + half_gap, shift + (n + 1) * step - half_gap
            nu = 3
            grid = []
            for v in range(nv + 1):
                fv = v / nv
                pos, normal = profile.at(s0 + (s1 - s0) * fv)
                line = []
                for u in range(nu + 1):
                    fu = u / nu
                    edge = (u in (0, nu)) or (v in (0, nv))
                    lift = 0.002 if edge else PUFF
                    line.append(bm.verts.new(Vector(ring_point(pos, normal, lift, a0 + (a1 - a0) * fu)) * radius))
                grid.append(line)
            colour = 1 + (n * 7 + row * 3) % len(STRAW)
            for v in range(nv):
                for u in range(nu):
                    quad = (grid[v][u], grid[v + 1][u], grid[v + 1][u + 1], grid[v][u + 1])
                    bm.faces.new(quad).material_index = colour


def material(name, rgb):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes['Principled BSDF']
    bsdf.inputs['Base Color'].default_value = (*rgb, 1.0)
    bsdf.inputs['Roughness'].default_value = 0.85
    mat.diffuse_color = (*rgb, 1.0)
    return mat


def build(radius):
    """Create the hat object in the current scene and return it."""
    brim_z = -BRIM_DROP
    parts = [
        Profile(dome(CROWN_R, CROWN_H)),                                    # crown, outside
        Profile(brim(CROWN_R, BRIM_R, 0.0, brim_z)),                        # brim, top
        Profile(roll(BRIM_R, brim_z - THICK / 2, ROLL)),                    # edge
        Profile(brim(CROWN_R - THICK, BRIM_R, -THICK, brim_z - THICK)[::-1]),  # brim, underside
        # The lining starts a thickness below the junction so it meets the underside of the brim.
        Profile([(CROWN_R - THICK, -THICK)] + dome(CROWN_R - THICK, CROWN_H - THICK)[::-1]),
    ]

    bm = bmesh.new()
    for index, profile in enumerate(parts):
        if index == 2:
            # The edge roll is wider than the brim is thick: close the steps to both faces, or they show as a slit.
            shell(bm, Profile([(BRIM_R, brim_z)] + [tuple(p) for p in profile.points] + [(BRIM_R, brim_z - THICK)]), radius)
        else:
            shell(bm, profile, radius)
        if index == 2:    # the edge is a single row of rounded binding stitches
            tiles(bm, profile, radius, row_height=1.0, tile_length=0.17, nv=6)
        else:
            tiles(bm, profile, radius)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    mesh = bpy.data.meshes.new('StrawHat')
    bm.to_mesh(mesh)
    bm.free()
    for i, rgb in enumerate([GROOVE] + STRAW):
        mesh.materials.append(material('Hat_Groove' if i == 0 else 'Hat_Straw%d' % i, rgb))
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    hat = bpy.data.objects.new('StrawHat', mesh)
    bpy.context.collection.objects.link(hat)
    return hat


def build_felt(radius):
    """Smooth wide-brimmed hat with a brown band (the girl farmer's). Same origin and seat as build()."""
    crown_h, droop, thick, lip = 0.60, 0.105, 0.050, 0.040
    brim_z = -droop
    crown = dome(CROWN_R, crown_h)
    # A soft dent across the top of the crown.
    crown = [(r, z - 0.055 * max(0.0, 1.0 - (r / 0.30) ** 2) ** 2) for r, z in crown]
    parts = [
        crown,
        brim(CROWN_R, BRIM_R, 0.0, brim_z),
        [(BRIM_R, brim_z)] + roll(BRIM_R, brim_z - thick / 2, lip) + [(BRIM_R, brim_z - thick)],
        brim(CROWN_R - THICK, BRIM_R, -thick, brim_z - thick)[::-1],
        [(CROWN_R - THICK, -thick)] + dome(CROWN_R - THICK, crown_h - THICK - 0.03)[::-1],
    ]
    bm = bmesh.new()
    for points in parts:
        shell(bm, Profile(points), radius, segments=64, index=0)
    low = [(r, z) for r, z in dome(CROWN_R, crown_h, steps=60) if z < 0.20]
    shell(bm, Profile([(r + 0.014, z) for r, z in low] + [(CROWN_R + 0.014, -0.004)]), radius, segments=64, index=1)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    mesh = bpy.data.meshes.new('FeltHat')
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material('Hat_Felt', (0.895, 0.490, 0.110)))
    mesh.materials.append(material('Hat_Band', (0.150, 0.062, 0.022)))
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    hat = bpy.data.objects.new('FeltHat', mesh)
    bpy.context.collection.objects.link(hat)
    return hat


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('out')
    parser.add_argument('--radius', type=float, default=0.30, help='brim radius before the edge roll, metres')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    hat = build(args.radius)
    triangles = sum(len(p.vertices) - 2 for p in hat.data.polygons)
    print('HAT triangles=%d size=%s' % (triangles, tuple(round(v, 3) for v in hat.dimensions)))
    bpy.ops.export_scene.gltf(filepath=args.out, export_format='GLB')


if __name__ == '__main__':
    main()
