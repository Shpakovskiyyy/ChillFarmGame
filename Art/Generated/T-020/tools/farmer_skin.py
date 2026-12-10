"""Match forearm and hand albedo to cheek samples while preserving cuff texels."""

from collections import defaultdict

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform


# Median sRGB from unobstructed cheek / central face samples of the source atlas.
CHEEK_SRGB = {
    "YoungFarmer": (245, 186, 135),
    "GirlFarmer": (247, 195, 142),
    "BeardedFarmer": (240, 181, 127),
    "Fisher": (246, 193, 137),
    "Beekeeper": (247, 204, 160),
    "Carpenter": (245, 195, 149),
}

# The search starts upstream of the cuff. Below the second level the whole
# section is exposed skin. Values are in cm along the forearm from the cut.
CUFF_RANGE = {
    "YoungFarmer": (-16.0, -7.0),
    "GirlFarmer": (-15.0, -6.0),
    "BeardedFarmer": (-17.0, -5.0),
    "Fisher": (-15.0, -6.0),
    "Beekeeper": (-2.05, 0.0),
    "Carpenter": (-17.0, -8.0),
}


def image_node(material):
    if not material or not material.node_tree:
        return None
    return next((n for n in material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None)


def source_image(material, cache):
    if material not in cache:
        image = image_node(material).image
        width, height = image.size
        pixels = np.empty(width * height * 4, dtype=np.float32)
        image.pixels.foreach_get(pixels)
        cache[material] = pixels.reshape(height, width, 4)
    return cache[material]


def sample_texture(pixels, uv):
    height, width = pixels.shape[:2]
    x, y = np.array(uv) * (width, height) - 0.5
    i, j = int(np.floor(x)), int(np.floor(y))
    off_x, off_y = x - i, y - j
    low = (1 - off_x) * pixels[j % height, i % width, :3] + off_x * pixels[j % height, (i + 1) % width, :3]
    high = ((1 - off_x) * pixels[(j + 1) % height, i % width, :3]
            + off_x * pixels[(j + 1) % height, (i + 1) % width, :3])
    return low * (1 - off_y) + high * off_y


def packed_texture(name, pixels):
    height, width = pixels.shape[:2]
    image = bpy.data.images.new(name + ".png", width, height, alpha=False)
    image.colorspace_settings.name = "sRGB"
    image.pixels.foreach_set(np.ascontiguousarray(pixels).ravel())
    image.update()
    image.pack()
    return image


def uniform_skin(torso, name):
    col = np.array(CHEEK_SRGB[name], dtype=np.float32) / 255
    material = bpy.data.materials.new(f"M_{name}_Skin")
    material.use_nodes = True
    linear = ((col + .055) / 1.055) ** 2.4
    material.diffuse_color = (*linear, 1)
    nodes = material.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = .68
    tex = nodes.new("ShaderNodeTexImage")
    pixels = np.ones((8, 8, 4), dtype=np.float32)
    pixels[:, :, :3] = col
    tex.image = packed_texture(material.name + "_BaseColor", pixels)
    nodes.active = tex
    material.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    torso.data.materials.append(material)
    return len(torso.data.materials) - 1


def skin_factor(rgb, height, name, distal):
    r, g, b = np.moveaxis(rgb, -1, 0)
    # Hue separates the green sleeve from Carpenter's warm skin. For the
    # pale sleeves, the R-G difference separates fabric from exposed skin.
    if name == "Carpenter":
        score = (r - g) / np.maximum(r - b, .025)
        purity = np.clip((score - .36) / .105, 0, 1) * np.clip((r - g - .10) / .043, 0, 1)
    else:
        cutoff = .143 if name == "Beekeeper" else .135
        purity = np.clip((r - g - cutoff) / .038, 0, 1)
    return np.maximum(purity, np.clip((height - distal + .35) / .35, 0, 1))


def texture_at_hit(hit, face, torso, layer, cache):
    material = torso.data.materials[face.material_index]
    if not image_node(material):
        col = np.array(material.diffuse_color[:3])
        return np.maximum(0, np.minimum(1, col)) ** (1 / 2.2)
    loops = list(face.loops)
    for i in range(1, len(loops) - 1):
        tri = (loops[0], loops[i], loops[i + 1])
        a, b, c = [loop.vert.co for loop in tri]
        if (b - a).cross(c - a).length_squared < 1e-10:
            continue
        uv = [Vector((*loop[layer].uv, 0)) for loop in tri]
        if len(loops) > 3:
            weights = barycentric_transform(hit, a, b, c, Vector((1, 0, 0)),
                                            Vector((0, 1, 0)), Vector((0, 0, 1)))
            if min(weights) < -.001:
                continue
        return sample_texture(source_image(material, cache), barycentric_transform(hit, a, b, c, *uv)[:2])
    return np.ones(3)


def cuff_profile(bm, torso, name, frame, tree, uv, cache, proximal, distal):
    """Locate the distal edge of the continuous cuff for each radial direction."""
    angles = np.linspace(-np.pi, np.pi, 72, endpoint=False)
    levels = np.arange(distal, proximal - .01, -.15)
    boundary = []
    for angle in angles:
        radial = frame.across * np.cos(angle) + frame.front * np.sin(angle)
        fabric = 0
        for level in levels:
            origin = frame.centre + frame.along * level + radial * 12
            point, normal, face, _ = tree.ray_cast(origin, -radial, 12)
            if point is None or normal.dot(radial) < .15:
                fabric = 0
                continue
            rgb = texture_at_hit(point, bm.faces[face], torso, uv, cache)
            fabric = fabric + 1 if skin_factor(rgb, level, name, 5.) < .36 else 0
            if fabric == 4:
                boundary.append(level + .52)
                break
        else:
            boundary.append(proximal)
    boundary = np.array(boundary)
    # Isolated rays can catch folds of the collar or the edge of a scan seam.
    local = np.stack([np.roll(boundary, d) for d in (-2, -1, 0, 1, 2)])
    boundary = .75 * np.median(local, axis=0) + .25 * boundary
    return angles, boundary


def painted_mask(face, uv_layer, coords, original, name, proximal, distal, profile):
    height, width = original.shape[:2]
    loops = list(face.loops)
    for i in range(1, len(loops) - 1):
        tri = (loops[0], loops[i], loops[i + 1])
        uv = np.array([tuple(loop[uv_layer].uv) for loop in tri]) * (width, height) - .5
        a, b = uv[1:] - uv[0]
        determinant = a[0] * b[1] - a[1] * b[0]
        if abs(determinant) < 1e-8:
            continue
        lo = np.floor(uv.min(axis=0) - 1.5).astype(int)
        hi = np.ceil(uv.max(axis=0) + 1.5).astype(int)
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1))
        x0, y0 = x - uv[0, 0], y - uv[0, 1]
        w1 = (x0 * b[1] - y0 * b[0]) / determinant
        w2 = (a[0] * y0 - a[1] * x0) / determinant
        d1 = 1.3 * np.linalg.norm(b) / abs(determinant)
        d2 = 1.3 * np.linalg.norm(a) / abs(determinant)
        d0 = 1.3 * np.linalg.norm(a - b) / abs(determinant)
        inside = (w1 >= -d1) & (w2 >= -d2) & (1 - w1 - w2 >= -d0)
        t0, t1, t2 = (np.array(coords[loop.vert]) for loop in tri)
        world = t0 + w1[..., None] * (t1 - t0) + w2[..., None] * (t2 - t0)
        levels = world[..., 1]
        inside &= levels >= proximal
        xx, yy = x[inside] % width, y[inside] % height
        selected = world[inside]
        angles = np.arctan2(selected[:, 2], selected[:, 0])
        cuff = np.interp(angles, profile[0], profile[1], period=2 * np.pi)
        gate = np.clip((selected[:, 1] - cuff + .16) / .30, 0, 1)
        amount = gate * skin_factor(original[yy, xx, :3], levels[inside], name, distal)
        yield yy, xx, amount


def repaint_forearms(bm, torso, name, frames, hand_layer, skin_index, paint_layer):
    cache = {}
    uv = bm.loops.layers.uv.active
    positions = {}
    profiles = {}
    bm.faces.ensure_lookup_table()
    bm.faces.index_update()
    tree = BVHTree.FromBMesh(bm)
    active = defaultdict(list)
    proximal, distal = CUFF_RANGE[name]
    for side, frame in frames.items():
        local = {v: frame.xyz(v.co) * frame.fit.scale for v in bm.verts}
        positions[side] = {v: tuple(co) for v, co in local.items()}
        profile = cuff_profile(bm, torso, name, frame, tree, uv, cache, proximal, distal)
        profiles[side] = profile
        for face in bm.faces:
            if face[hand_layer] or not all(abs(local[v].x) < 11 and abs(local[v].z) < 10
                                           and -22 < local[v].y < 1 for v in face.verts):
                continue
            heights = [local[v].y for v in face.verts]
            if min(heights) >= distal:
                face.material_index = skin_index
                face[paint_layer] = 1
            elif max(heights) >= proximal and image_node(torso.data.materials[face.material_index]):
                active[face.material_index].append((face, side))

    col = np.array(CHEEK_SRGB[name], dtype=np.float32) / 255
    for old_index, candidates in active.items():
        material = torso.data.materials[old_index]
        original = source_image(material, cache)
        mask = np.zeros(original.shape[:2], dtype=np.float32)
        touched = []
        for face, side in candidates:
            changed = False
            for y, x, amount in painted_mask(face, uv, positions[side], original, name, proximal, distal, profiles[side]):
                np.maximum.at(mask, (y, x), amount)
                changed |= np.any(amount > 0)
            if changed:
                touched.append(face)
        if not touched:
            continue
        painted = original.copy()
        painted[..., :3] += mask[..., None] * (col - painted[..., :3])
        update = material.copy()
        update.name = material.name + "_Forearm"
        node = image_node(update)
        node.image = packed_texture(update.name + "_BaseColor", painted)
        update.node_tree.nodes.active = node
        torso.data.materials.append(update)
        index = len(torso.data.materials) - 1
        for face in touched:
            face.material_index = index
            face[paint_layer] = 1
        print(f"{name}: painted {len(touched)} cuff transition faces", flush=True)
