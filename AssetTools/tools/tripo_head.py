"""Fit the reference headwear to the new hair and the Beekeeper's painted eyes."""
import bpy
import numpy as np
from mathutils import Matrix, Vector

import tripo_headwear as headwear
from tripo_skin import base_colour, image_pixels


def face_colours(obj):
    pixels = image_pixels(base_colour(obj.data.materials[0]).image)
    uv = obj.data.uv_layers.active.data
    height, width = pixels.shape[:2]
    centres = np.array([sum((uv[i].uv for i in p.loop_indices), Vector((0, 0)))[:] for p in obj.data.polygons])
    centres /= np.array([p.loop_total for p in obj.data.polygons])[:, None]
    j, i = ((centres % 1.) * (width - 1, height - 1)).astype(int).T
    return pixels[i, j, :3] * 255


def painted_eyes(head, level):
    colours = face_colours(head)
    closure = head.data.attributes['ModuleClosure'].data
    centres = []
    for sign in (-1, 1):
        possible = [(f, c) for f, c in zip(head.data.polygons, colours)
                    if not closure[f.index].value and f.normal.y < -.35 and abs(f.center.z - level) < 6
                    and 2.8 < f.center.x * sign < 12. and f.center.y < -4.0]
        if not possible:
            raise RuntimeError(f'{head.name}: no painted eye region on side {sign:+d}')
        value = np.array([.3 * c[0] + .6 * c[1] + .1 * c[2] for _, c in possible])
        best = min(53., float(np.percentile(value, 9)) + 11.)
        picked = [f for (f, _), v in zip(possible, value) if v <= best]
        if not picked:
            raise RuntimeError(f'{head.name}: no dark texture in painted eye region on {sign:+d}')
        centre = sum((f.center * f.area for f in picked), Vector()) / sum(f.area for f in picked)
        hit, point, _, _ = head.ray_cast((centre.x, -150., centre.z), (0., 1., 0.))
        if not hit:
            raise RuntimeError(f'{head.name}: painted eye ray missed on {sign:+d}')
        centres.append(point)
    print(f'EYES {head.name}: {[[round(v, 2) for v in p] for p in centres]}')
    return centres


def fit(recipe, head, arm, space, drop, settings):
    name = recipe.PREFIX
    recipe.HAT_RADIUS *= settings.get('hat_size', 1.)
    recipe.HAT_SEAT += settings.get('hat_raise', 0.) / space.scale
    # Fit the hat on the same socket the old builds use. Glasses are exported in that space too.
    if name in {'Fisher', 'Beekeeper'}:
        centres = None
        if name == 'Beekeeper':
            centres = painted_eyes(head, space.final((0, recipe.EYES[0][1], 0)).z - drop)
        seat = space.final((0, recipe.HAT_SEAT, 0)).z - drop
        return headwear.build(name, head, space.scale, seat, recipe.HAT_PITCH,
                              recipe.HAT_RADIUS * space.scale, arm, centres)
    hat, frame = recipe.fit_hat(head, space, drop)
    hat.parent = arm
    hat.parent_type = 'BONE'
    hat.parent_bone = 'head'
    bpy.context.view_layer.update()
    hat.matrix_world = frame
    return [hat], frame

