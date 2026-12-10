"""Review-only flexion for the existing right-hand tool socket."""

import json
from math import cos, pi, sin

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

from hands import DIGITS, smoothstep


def socket_matrix(socket):
    axes = socket["axes"]
    matrix = Matrix(tuple(axes[axis] for axis in "xyz")).transposed().to_4x4()
    matrix.translation = Vector(socket["location"])
    return matrix


def finger_flex(point, size):
    """Curl the long fingers from socket -Y around the +Z shaft."""
    front, proximal, across = point
    along = -proximal
    if along <= 0.0:
        shift = float(smoothstep((along + 7.4 * size) / (7.4 * size)))
        return Vector((front - 4.9 * shift, proximal, across))
    theta = -pi / 2 + along / (4.85 + 0.74 * (size - 1.0))
    relief = float(smoothstep(along / (5.7 * size)))
    radius = 4.9 - front - 2.45 * relief
    return Vector((radius * sin(theta), -radius * cos(theta), across))


def flex(point, frame, inside, pivot, rotation):
    x, y, _ = frame.xyz(point)
    finger = finger_flex(inside @ point, frame.fit.scale)
    limit = 8.15 + 0.6 * (x - 6.0)
    thumb = float(smoothstep((x - 4.12) / 2.18) * smoothstep((y - 1.6) / 2.05)
                  * (1.0 - smoothstep((y - limit) / 1.35)))
    if thumb:
        finger = pivot + Quaternion().slerp(rotation, thumb) @ (finger - pivot)
    return finger


def render_grip(name, scene, camera, frame, forearm, socket, ue_source, render):
    tools_path = ue_source / "Tools"
    entries = json.loads((tools_path / "tools.json").read_text())["tools"]
    entry = next(tool for tool in entries if tool["id"] == "axe")
    placement = next(item for item in entry["placements"] if item["socket"] == socket["name"])
    asset = entry["asset"]
    with bpy.data.libraries.load(str(tools_path / f"{asset}.blend"), link=False) as (_, target):
        target.objects = [asset]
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
    size = frame.fit.scale
    pivot = finger_flex(inside @ frame.point(*DIGITS["thumb"][1][:3]), size)
    tip = finger_flex(inside @ frame.point(*DIGITS["thumb"][-1][:3]), size)
    contact = Vector((-2.0, 3.72, tip.z - 0.66 * size))
    rotation = (tip - pivot).rotation_difference(contact - pivot)
    minimum = float("inf")
    for v in forearm.data.vertices:
        posed = flex(v.co, frame, inside, pivot, rotation)
        radial = Vector((posed.x, posed.y, 0))
        if -10.0 < posed.z < 12.0 and 1e-6 < radial.length < 4.25:
            axis = Vector((0, 0, posed.z))
            direction = radial.normalized()
            hit, _, _, distance = shaft.ray_cast(axis, direction, 7.0)
            if hit is not None and distance < 4.1:
                minimum = min(minimum, radial.length - distance)
                offset = max(0.0, distance + 0.05 - radial.length)
                posed += direction * offset
        v.co = outside @ posed
    print(f"{name} review grip: max pad correction {max(0., -minimum):.2f} cm")
    forearm.data.normals_split_custom_set([(0, 0, 0)] * len(forearm.data.loops))
    forearm.data.update()
    focus = Vector(socket["location"]) + frame.along * 0.9 - frame.across * 0.9
    view = -frame.front + frame.across * 0.32 + frame.along * 0.34
    up = -frame.along + frame.across * 0.69
    render(scene, camera, "grip", focus, view, up, 34 * frame.fit.scale, (820, 820))
    axe_focus = Vector(socket["location"]) + outside.to_3x3().col[2] * 19.5
    render(scene, camera, "axe", axe_focus, -frame.front + frame.along * 0.42,
           outside.to_3x3().col[2], 72, (440, 700))
