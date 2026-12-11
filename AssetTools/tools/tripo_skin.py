"""Recolour the source atlas with a geometry-gated skin mask."""
import bpy
import numpy as np
from mathutils.kdtree import KDTree


def base_colour(material):
    bsdf = next(node for node in material.node_tree.nodes if node.type == 'BSDF_PRINCIPLED')
    node = bsdf.inputs['Base Color'].links[0].from_node
    material.node_tree.nodes.active = node
    return node


def image_pixels(image):
    width, height = image.size
    pixels = np.empty((height, width, 4), dtype=np.float32)
    image.pixels.foreach_get(pixels.ravel())
    return pixels


def save_image(name, pixels, path):
    height, width = pixels.shape[:2]
    image = bpy.data.images.new(name, width, height, alpha=True)
    image.pixels.foreach_set(np.ascontiguousarray(pixels).ravel())
    image.filepath_raw = str(path)
    image.file_format = 'PNG'
    image.save()
    return image


def ramp(value, low, high):
    t = np.clip((value - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def spatial_mask(body, space, recipe, settings, shape):
    """Rasterize all islands and project vertex eligibility into their UV triangles."""
    mesh = body.data
    height, width = shape
    mask = np.zeros(shape, dtype=np.float32)
    areas = np.zeros(shape, dtype=bool)
    covered = np.zeros(shape, dtype=bool)
    ankles = np.zeros(shape, dtype=np.float32) if settings.get('bright_ankle_skin') else None
    mesh.calc_loop_triangles()
    uv = np.empty(len(mesh.loops) * 2, dtype=np.float32)
    mesh.uv_layers.active.data.foreach_get('uv', uv)
    uv = uv.reshape((-1, 2)) * (width, height) - .5

    coords = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get('co', coords)
    coords = coords.reshape((-1, 3))
    xx, back, zz = coords.T / space.scale
    h = zz + space.low
    front = -back - space.offset.y
    x = abs(xx)
    wrist = recipe.C['side']['hand'][0]
    upper = np.interp(h, [p[0] for p in recipe.C['arm']][::-1], [p[1] for p in recipe.C['arm']][::-1])
    hand = np.zeros(len(x), dtype=np.float32)
    for side, sign in (('l', 1), ('r', -1)):
        elbow = space.final(recipe.JOINTS[f'lowerarm_{side}'])
        joint = space.final(recipe.JOINTS[f'hand_{side}'])
        axis = np.array((joint - elbow).normalized())
        cuff = joint if settings.get('sleeves') else elbow
        along = (coords - cuff) @ axis - settings['skin_cuff']
        hand = np.maximum(hand, ramp(along, -1.05, 2.45) * (xx * sign > 0) * ramp(x - upper, -.006, .033))
    neck = recipe.C['neck'][0]
    face = ramp(h, neck - .043, neck + .023) * ramp(front, -.129, -.065)
    throat_low = settings.get('throat_low', neck - .115)
    collar = ramp(h, throat_low, neck - .025)
    throat = ramp(h, throat_low, throat_low + .045) * (1 - ramp(x, .018 + .047 * collar, .064 + .051 * collar))
    throat *= ramp(front, -.11, -.035)
    face = np.maximum(face, throat)
    # Ears can sit behind the front of the neck. The warm-colour test below rejects hair.
    face = np.maximum(face, ramp(h, neck + .06, neck + .12) * ramp(front, -.162, -.077))
    ankle_top = settings.get('ankle_top', -.70)
    ankle = ramp(h, settings['shoe'] - .060, settings['shoe'] + .004) * (1 - ramp(h, ankle_top - .03, ankle_top + .012))
    if settings.get('tall_boots'):
        ankle *= 0
    eligible = np.maximum(face, hand) if ankles is not None else np.maximum(np.maximum(face, hand), ankle)
    reference = (x > wrist + .045) & (h < -.085) & (h > -.42)

    for tri in mesh.loop_triangles:
        ids = list(tri.vertices)
        values = eligible[ids]
        coords = uv[list(tri.loops)]
        (ax, ay), (bx, by), (cx, cy) = coords
        lo = np.maximum(np.floor(coords.min(axis=0)).astype(int), 0)
        hi = np.minimum(np.ceil(coords.max(axis=0)).astype(int) + 1, (width, height))
        if np.any(hi <= lo):
            continue
        left, bottom = lo
        right, top = hi
        det = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if abs(det) < 1e-8:
            continue
        vv, uu = np.ogrid[bottom:top, left:right]
        u = ((uu - ax) * (cy - ay) - (vv - ay) * (cx - ax)) / det
        v = ((bx - ax) * (vv - ay) - (by - ay) * (uu - ax)) / det
        w = 1 - u - v
        inside = (u >= -.001) & (v >= -.001) & (w >= -.001)
        patch = np.s_[bottom:top, left:right]
        covered[patch] |= inside
        if max(values) > .001:
            region = mask[patch]
            weight = w * values[0] + u * values[1] + v * values[2]
            np.maximum(region, np.where(inside, weight, 0), out=region)
        if ankles is not None and max(ankle[ids]) > .001:
            region = ankles[patch]
            a, b, c = ankle[ids]
            np.maximum(region, np.where(inside, w * a + u * b + v * c, 0), out=region)
        if all(reference[ids]):
            areas[patch] |= inside

    return mask, areas, covered, ankles


def neighbours(values, operation):
    height, width = values.shape
    padded = np.pad(values, 1)
    return operation([padded[y:y + height, x:x + width] for y in range(3) for x in range(3)])


def pad_islands(pixels, covered):
    """Fill all unused texels from the closest island edge in pixel space."""
    border = covered & ~neighbours(covered, np.logical_and.reduce)
    ys, xs = np.nonzero(border)
    tree = KDTree(len(ys))
    for i, (y, x) in enumerate(zip(ys.tolist(), xs.tolist())):
        tree.insert((x, y, 0), i)
    tree.balance()
    empty_y, empty_x = np.nonzero(~covered)
    nearest = np.fromiter((tree.find((x, y, 0))[1] for y, x in zip(empty_y.tolist(), empty_x.tolist())),
                          dtype=np.intp, count=len(empty_y))
    pixels[empty_y, empty_x] = pixels[ys[nearest], xs[nearest]]
    print(f'PADDING: {len(empty_y):,} gutter texels filled from {len(ys):,} island-edge texels', flush=True)


def atlas_closeups(out, name, previous, corrected, covered):
    folder = out / 'renders'
    before_path = folder / 'uv_fringe_before.png'
    after_path = folder / 'uv_fringe_after.png'
    # Keep before and after framed on the same strong orange fringe from the draft.
    location_file = folder / 'uv_fringe_crop.txt'
    if before_path.is_file() and not location_file.is_file():
        return
    if location_file.is_file():
        y, x = map(int, location_file.read_text().split())
    else:
        fringe = neighbours(covered, np.logical_or.reduce) & ~covered
        orange = previous[..., 0] - previous[..., 2]
        change = np.maximum(0, corrected[..., 2] - previous[..., 2]) * orange * fringe
        size = 32
        h, w = change.shape
        scores = change[:h // size * size, :w // size * size].reshape(h // size, size, w // size, size)
        y, x = np.unravel_index(scores.sum(axis=(1, 3)).argmax(), (h // size, w // size))
        y, x = int(y * size + size // 2), int(x * size + size // 2)
        location_file.write_text(f'{y} {x}\n', encoding='utf-8')
    y = min(max(y, 30), corrected.shape[0] - 30)
    x = min(max(x, 30), corrected.shape[1] - 30)
    for pixels, path in ((previous, before_path), (corrected, after_path)):
        if path == before_path and path.is_file():
            continue
        crop = pixels[y - 30:y + 30, x - 30:x + 30].repeat(8, axis=0).repeat(8, axis=1)
        bpy.data.images.remove(save_image(f'{name}_UVFringe', crop, path))


def recolour(body, space, recipe, settings, out):
    name = recipe.PREFIX
    material = body.data.materials[0]
    material.name = f'M_Tripo{name}'
    node = base_colour(material)
    raw = image_pixels(node.image)
    rgb = raw[..., :3] * 255
    red, green, blue = rgb.transpose((2, 0, 1))
    spatial, palm, covered, ankles = spatial_mask(body, space, recipe, settings, red.shape)
    # The Tripo skin shares a warm hue with leather and cloth. Skin also needs a valid atlas region.
    colour = (ramp(red, 139, 193) * ramp(green, 76, 115) * ramp(red - blue, 50, 93)
              * ramp(red - green, 21, 42) * ramp(green - blue, 23, 54)
              * (1 - ramp(blue / np.maximum(red, 1), .47, .61)))
    mask = spatial * colour
    if ankles is not None:
        # Fisher's orange is skin at the upper ankle. The adjacent gold cuff
        # has a lower red value even where the height ranges overlap.
        ankle_skin = ankles * ramp(red, 180, 218) * ramp(red - blue, 95, 137)
        np.maximum(mask, ankle_skin, out=mask)
        spatial = np.maximum(spatial, ankles)
    # Fix partially sampled edge texels before extending their final colour.
    # Keep the original spatial gate so colour cannot spread into cloth islands.
    edge = covered & ~neighbours(covered, np.logical_and.reduce)
    edge = neighbours(edge, np.logical_or.reduce) & covered
    strongest = neighbours(neighbours(mask, np.maximum.reduce), np.maximum.reduce)
    np.maximum(mask, np.where(edge, np.minimum(spatial, strongest) * ramp(red - blue, 35, 83), 0), out=mask)
    sample = rgb[palm & (colour > .75)]
    if not len(sample):
        raise RuntimeError(f'{name}: skin palette could not be sampled from the hands')
    anchor = np.median(sample, axis=0)
    target = np.array(settings['skin'], dtype=np.float32)
    print(f'SKIN {name}: palm RGB {anchor.round().astype(int).tolist()} -> {settings["skin"]}; '
          f'{int((mask > .5).sum())} atlas texels', flush=True)
    tone = np.clip(target + (rgb - anchor) * .79, 0, 255)
    raw[..., :3] = (rgb + (tone - rgb) * mask[..., None]) / 255
    pad_islands(raw, covered)
    base_path = out / f'T_Tripo{name}_BaseColor.png'
    if base_path.is_file():
        draft = bpy.data.images.load(str(base_path), check_existing=False)
        atlas_closeups(out, name, image_pixels(draft), raw, covered)
        bpy.data.images.remove(draft)
    base = save_image(f'T_Tripo{name}_BaseColor', raw, base_path)
    base.pack()
    raw[..., :3] = (.105 + .9 * mask[..., None] * np.array([.92, .18, .77])).clip(0, 1)
    debug = save_image(f'{name}_SkinMask', raw, out / 'renders' / 'skin_mask_atlas.png')
    node.image = base
    return node, base, debug
