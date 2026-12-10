"""Review-only flexion for the existing right-hand tool socket."""

import json
from pathlib import Path
from shutil import copyfile
from math import cos, pi, sin

import bpy
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree
import numpy as np

from hands import smoothstep
from master import DIGITS, cartesian, pose


def socket_matrix(socket):
    axes = socket["axes"]
    matrix = Matrix(tuple(axes[axis] for axis in "xyz")).transposed().to_4x4()
    matrix.translation = Vector(socket["location"])
    return matrix


def flex(point, frame, inside, thumb_line, shift_to_handle):
    """Cup the palm and roll the fingers across the existing handle axis."""
    x, y, z = frame.xyz(point)
    front, proximal, across = inside @ point
    size = frame.fit.scale
    start, end = thumb_line
    axis = end - start
    u = float((Vector((x, y, z)) - start).dot(axis) / axis.length_squared)
    centre = start.lerp(end, u)
    thumb = float(smoothstep((u - 0.30) / 0.72)
                  * smoothstep((x - 3.9) / 2.8)
                  * (1.0 - smoothstep((y - centre.y - 0.75) / 2.2)))
    along = -proximal + 1.85 * size * thumb
    across -= 0.65 * thumb
    shift = float(smoothstep((along + 7.3 * size) / (7.3 * size)))
    relief = 1.15 * float(smoothstep((y - 10.1) / 8.6)) + 0.95 * thumb
    radius = shift_to_handle * shift - front + relief
    base = Vector((-radius, -along, across))
    if along <= 0.0:
        return base

    angle = along / (4.15 + 0.75 * (size - 1.0))
    spread = 1.0 - 0.035 * float(smoothstep((y - 9.5) / 8.0))
    flexed = Vector((-radius * cos(angle), -radius * sin(angle), across * spread))
    return base.lerp(flexed, float(smoothstep(along / 2.4)))


def render_grip(name, scene, camera, frame, forearm, socket, ue_source, render):
    tools_path = ue_source / "Tools"
    entries = json.loads((tools_path / "tools.json").read_text())["tools"]
    entry = next(tool for tool in entries if tool["id"] == "axe")
    placement = next(item for item in entry["placements"] if item["socket"] == socket["name"])
    asset = entry["asset"]
    staged = Path(__file__).resolve().parent / "out" / f"{asset}.blend"
    copyfile(tools_path / staged.name, staged)
    try:
        with bpy.data.libraries.load(str(staged), link=False) as (_, target):
            target.objects = [asset]
    finally:
        staged.unlink()
    axe, = target.objects
    scene.collection.objects.link(axe)
    outside = socket_matrix(socket)
    inside = outside.inverted()
    rotation = Euler(tuple(angle * pi / 180 for angle in placement["rotation_deg"])).to_matrix()
    axe.matrix_world = (outside @ rotation.to_4x4()
                        @ Matrix.Translation(-Vector(placement["offset_cm"])))
    tool_mesh = axe.data
    shaft = BVHTree.FromPolygons([inside @ axe.matrix_world @ v.co for v in tool_mesh.vertices],
                                 [tuple(p.vertices) for p in tool_mesh.polygons])
    start, end, *_ = DIGITS["thumb"]
    thumb_line = tuple(Vector(row) for row in cartesian(pose(np.array((start, end)))))
    palm = inside @ frame.point(0, 9.0, 0)
    shift_to_handle = max(1.0, 4.9 + palm.x)
    # Rotate the distal thumb pad as a unit. The cylindrical flex is for the
    # finger sweep and would otherwise taper the thumb as it bends toward it.
    start, end = thumb_line
    axis = end - start
    thumb_tip = frame.point(*end)
    thumb_shaft = frame.point(*start.lerp(end, 0.72))
    source_tip = inside @ thumb_tip
    target_tip = flex(thumb_tip, frame, inside, thumb_line, shift_to_handle)
    target_shaft = flex(thumb_shaft, frame, inside, thumb_line, shift_to_handle)
    tip_rotation = (source_tip - inside @ thumb_shaft).rotation_difference(target_tip - target_shaft)
    minimum = float("inf")
    for v in forearm.data.vertices:
        posed = flex(v.co, frame, inside, thumb_line, shift_to_handle)
        local = frame.xyz(v.co) - start
        t = local.dot(axis) / axis.length_squared
        if t > 0.60:
            radial_distance = (local - axis * t).length
            preserve_pad = float(smoothstep((t - 0.60) / 0.34)
                                 * (1.0 - smoothstep((radial_distance - 1.85) / 0.85)))
            rigid = target_tip + tip_rotation @ (inside @ v.co - source_tip)
            posed = posed.lerp(rigid, preserve_pad)
        radial = Vector((posed.x, posed.y, 0))
        if -10.0 < posed.z < 12.0 and 1e-6 < radial.length < 4.25:
            ray_origin = Vector((0, 0, posed.z))
            direction = radial.normalized()
            hit, _, _, distance = shaft.ray_cast(ray_origin, direction, 7.0)
            if hit is not None and distance < 4.1:
                minimum = min(minimum, radial.length - distance)
                offset = max(0.0, distance + 0.05 - radial.length)
                posed += direction * offset
        v.co = outside @ posed
    print(f"{name} review grip: max pad correction {max(0., -minimum):.2f} cm")
    forearm.data.normals_split_custom_set([(0, 0, 0)] * len(forearm.data.loops))
    forearm.data.update()
    subdivide = forearm.modifiers.new("Smooth the review pose", "SUBSURF")
    subdivide.levels = subdivide.render_levels = 1
    subdivide.uv_smooth = "PRESERVE_BOUNDARIES"
    focus = Vector(socket["location"]) + frame.along * 0.9 - frame.across * 0.9
    view = -frame.front * 0.69 + frame.across * 0.36 + frame.along * 0.88
    up = -frame.along + frame.across * 0.69
    render(scene, camera, "grip", focus, view, up, 34 * frame.fit.scale, (820, 820))
    axe_focus = Vector(socket["location"]) + outside.to_3x3().col[2] * 19.5
    render(scene, camera, "axe", axe_focus, -frame.front + frame.along * 0.42,
           outside.to_3x3().col[2], 72, (440, 700))
