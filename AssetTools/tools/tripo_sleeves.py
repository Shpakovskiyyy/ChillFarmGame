"""Blender: repaint the orange patches Tripo baked into the farmers' shirts and arms inside the elbows.

Texels of the arm (around the elbow, down to the cuff) that are far more orange than any skin or shirt are filled
from their neighbours in the texture. Reads the textures the farmers use now (tripo waist step), writes
outputs/tripo/sleeves/<name>/T_Tripo<name>_BaseColor.png and before/after renders of both elbows beside it.

blender -b --factory-startup -P tripo_sleeves.py
"""
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

TRIPO = Path('W:/Dev/Hunyuan3D-2/outputs/tripo')
# How orange a texel is before it counts, green over red: Young's shirt itself is a warm yellow.
FARMERS = {'YoungFarmer': .742, 'GirlFarmer': .758, 'BeardedFarmer': .748}
REACH = 16.      # cm from the elbow joint, every corner of a triangle: a sliver running down the body keeps its colour
GROW = 3         # texels taken round the patch, for its soft edge


def covered(torso, arm, size):
    """The texels of the atlas that lie on the arms around the elbows."""
    mesh = torso.data
    mesh.calc_loop_triangles()
    names = {g.index: g.name for g in torso.vertex_groups}
    uv = mesh.uv_layers.active.data
    elbows = [arm.matrix_world @ arm.data.bones[f'lowerarm_{s}'].head_local for s in 'lr']
    on_arm = [sum(g.weight for g in v.groups if names[g.group].startswith(('upperarm', 'lowerarm'))) > .25
              for v in mesh.vertices]
    mask = np.zeros((size, size), bool)
    for tri in mesh.loop_triangles:
        points = [torso.matrix_world @ mesh.vertices[i].co for i in tri.vertices]
        if not any(on_arm[i] for i in tri.vertices) or min(max((p - e).length for p in points) for e in elbows) > REACH:
            continue
        a, b, c = [np.array(uv[i].uv[:]) * size for i in tri.loops]
        low = np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1
        high = np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1
        low, high = np.clip(low, 0, size - 1), np.clip(high, 0, size - 1)
        xs, ys = np.meshgrid(np.arange(low[0], high[0] + 1), np.arange(low[1], high[1] + 1))
        p = np.stack((xs + .5, ys + .5), -1)
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-6:
            continue
        inside = np.ones(xs.shape, bool)
        for start, end in ((a, b), (b, c), (c, a)):
            edge = end - start
            side = (edge[0] * (p[..., 1] - start[1]) - edge[1] * (p[..., 0] - start[0])) * np.sign(area)
            inside &= side >= -1.5 * np.linalg.norm(edge)        # a texel over the seam too
        mask[ys[inside], xs[inside]] = True
    return mask


def grow(mask, steps):
    for _ in range(steps):
        wider = mask.copy()
        for axis in (0, 1):
            for shift in (-1, 1):
                wider |= np.roll(mask, shift, axis)
        mask = wider
    return mask


def fill(pixels, hole, source):
    """Fill the hole inwards from the good texels round it, then soften what was painted."""
    colour = pixels[..., :3].copy()
    known = source & ~hole
    left = hole.copy()
    for _ in range(400):
        if not left.any():
            break
        total = np.zeros_like(colour)
        count = np.zeros(hole.shape, np.float32)
        for axis in (0, 1):
            for shift in (-1, 1):
                seen = np.roll(known, shift, axis)
                total += np.roll(colour, shift, axis) * seen[..., None]
                count += seen
        ready = left & (count > 0)
        if not ready.any():
            break
        colour[ready] = total[ready] / count[ready][..., None]
        known |= ready
        left &= ~ready
    for _ in range(12):
        mean = sum(np.roll(colour, s, a) for a in (0, 1) for s in (-1, 1)) / 4
        colour[hole & ~left] = mean[hole & ~left]
    print(f'SLEEVE {int(hole.sum())} texels repainted, {int(left.sum())} without a neighbour', flush=True)
    pixels[..., :3] = colour


def render(torso, arm, texture, folder, tag):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE'
    scene.view_settings.view_transform = 'Standard'
    scene.render.resolution_x = scene.render.resolution_y = 500
    for o in bpy.data.objects:
        o.hide_render = o is not torso
    for material in torso.data.materials:
        for node in material.node_tree.nodes:
            if node.type == 'TEX_IMAGE':
                node.image = texture
    camera = scene.camera
    if camera is None or camera.name != 'sleeve':
        data = bpy.data.cameras.new('sleeve')
        data.type, data.ortho_scale, data.clip_end = 'ORTHO', 26, 2000
        camera = bpy.data.objects.new('sleeve', data)
        scene.collection.objects.link(camera)
        scene.camera = camera
    for side, sign in (('l', 1), ('r', -1)):
        elbow = arm.matrix_world @ arm.data.bones[f'lowerarm_{side}'].head_local
        for view, way in (('front', (0, -1, -.3)), ('under', (.4 * sign, 0, -1)), ('back', (.3 * sign, 1, -.2))):
            way = Vector(way).normalized()
            camera.location = elbow + way * 200
            camera.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
            scene.render.filepath = str(folder / f'{tag}_{view}_{side}.png')
            bpy.ops.render.render(write_still=True)


def main():
    for name, orange in FARMERS.items():
        bpy.ops.wm.open_mainfile(filepath=str(TRIPO / f'farmers/{name}/{name}.blend'))
        torso = bpy.data.objects[f'SK_{name}_Torso']
        arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
        file = f'T_Tripo{name}_BaseColor.png'
        image = bpy.data.images.load(str(TRIPO / 'waist' / name / file))
        size = image.size[0]
        assert image.size[1] == size
        pixels = np.array(image.pixels[:], np.float32).reshape(size, size, 4)
        folder = TRIPO / 'sleeves' / name
        folder.mkdir(parents=True, exist_ok=True)
        render(torso, arm, image, folder, 'before')

        arms = covered(torso, arm, size)
        red, green, blue = pixels[..., 0], pixels[..., 1], pixels[..., 2]
        patch = arms & (red > .55) & (green < red * orange) & (blue < red * .55)
        hole = grow(patch, GROW) & arms
        fill(pixels, hole, arms)
        painted = bpy.data.images.new(f'repainted_{name}', size, size, alpha=True)
        painted.pixels = pixels.ravel()
        painted.filepath_raw = str(folder / file)
        painted.file_format = 'PNG'
        painted.save()
        render(torso, arm, painted, folder, 'after')


main()
