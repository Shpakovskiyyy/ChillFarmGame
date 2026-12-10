"""Last hand-tuned corrections, applied in final Blender centimetres after the pose and height match."""

from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

# Pinky axis of each hand, (x, z) at its root and tip, picked on front close-ups.
PINKIES = {
    "Fisher": (((40.17, 56.39), (44.17, 53.14)), ((-42.07, 57.11), (-46.09, 53.84))),
    "Beekeeper": (((38.77, 61.99), (40.64, 55.42)), ((-39.50, 62.97), (-42.00, 56.44))),
}

# The fisher is built first; its finished torso supplies the replacement hands.
DONOR = str(Path(__file__).resolve().parent / "out" / "Fisher" / "Fisher.blend")


def smooth(value):
    value = min(1., max(0., value))
    return value * value * (3 - 2 * value)


def slim_pinky(mesh, root, tip, *, girth=.70, shorten=.10, reach=4.4):
    """Draw one finger in towards its own axis, fading out where it joins the palm."""
    base = Vector((root[0], 0., root[1]))
    along = Vector((tip[0], 0., tip[1])) - base
    length = along.length
    along /= length
    across = Vector((-along.z, 0., along.x))

    def local(co):
        offset = co - base
        return offset.dot(along) / length, offset.dot(across)

    keys = [tuple(round(c, 3) for c in v.co) for v in mesh.vertices]
    places = {key: v.co.copy() for key, v in zip(keys, mesh.vertices)}
    links = {key: set() for key in places}
    for a, b in mesh.edge_keys:
        links[keys[a]].add(keys[b])
        links[keys[b]].add(keys[a])

    def inside(co):
        t, d = local(co)
        return -.05 < t < 1.6 and abs(d) < reach + 1.2

    # Flood from the tip so a neighbouring finger inside the same cylinder stays untouched.
    target = Vector((tip[0], 0., tip[1]))
    seed = min(places, key=lambda k: (Vector((places[k].x, 0., places[k].z)) - target).length)
    region, front = {seed}, [seed]
    while front:
        for other in links[front.pop()]:
            if other not in region and inside(places[other]):
                region.add(other)
                front.append(other)

    middle = [places[k] for k in region if .45 < local(places[k])[0] < .85]
    if not middle:
        raise RuntimeError("No pinky found at the given axis")
    depth = (min(p.y for p in middle) + max(p.y for p in middle)) / 2
    sides = [local(p)[1] for p in middle]
    centre = (min(sides) + max(sides)) / 2

    for key, v in zip(keys, mesh.vertices):
        if key not in region:
            continue
        t, d = local(v.co)
        weight = smooth(t / .55) * (1 - smooth((abs(d) - reach) / 1.2))
        # The axis eases onto the finger's own centre so the root stays continuous.
        shift = (d - centre) * (girth - 1) * weight
        v.co += across * shift
        v.co.y += (v.co.y - depth) * (girth - 1) * weight
        v.co -= along * (shorten * length * max(0., t - .4) * weight)
    print(f"PINKY at {tip}: {len(region)} points, width {max(sides) - min(sides):.2f} cm")


# Front-projected cleanups of ragged scan paint: part, x range, z range, median window (cm).
SMUDGES = {
    "Beekeeper": (("Torso", (11.5, 18.), (80., 93.), .9), ("Torso", (-18., -11.5), (80., 93.), .9)),
    "Carpenter": (("Torso", (-10., 10.), (105., 117.), .8), ("Head", (-13., 9.5), (131., 146.), .8)),
}


def despeckle(obj, number, across, up, window, *, density=14):
    """Median-filter what the front camera sees in a rectangle and project it back onto those faces."""
    import numpy as np
    from mathutils.bvhtree import BVHTree
    from mathutils.geometry import barycentric_transform
    from farmer_parts import atlas_sample, texture_material

    mesh = obj.data
    layer = mesh.uv_layers.active.data
    points = [v.co.copy() for v in mesh.vertices]
    mesh.calc_loop_triangles()
    faces = [(tuple(t.vertices), tuple(t.loops), t.material_index) for t in mesh.loop_triangles]
    tree = BVHTree.FromPolygons(points, [f[0] for f in faces], all_triangles=True)
    samplers, flat = {}, {}
    for i, material in enumerate(mesh.materials):
        nodes = material.node_tree.nodes
        if any(n.type == "TEX_IMAGE" for n in nodes):
            samplers[i] = atlas_sample(obj, i)
        else:
            colour = nodes["Principled BSDF"].inputs["Base Color"].default_value
            flat[i] = [c * 12.92 if c <= .0031308 else 1.055 * c ** (1 / 2.4) - .055 for c in colour[:3]] + [1.]
    margin = window
    x0, x1, z0, z1 = across[0] - margin, across[1] + margin, up[0] - margin, up[1] + margin
    nx, nz = int((x1 - x0) * density), int((z1 - z0) * density)
    image = np.zeros((nz, nx, 4), dtype=np.float32)
    seen = np.zeros((nz, nx), dtype=bool)
    depth = np.zeros((nz, nx), dtype=np.float32)
    for j in range(nz):
        z = z0 + (j + .5) / density
        for i in range(nx):
            x = x0 + (i + .5) / density
            hit, _, index, _ = tree.ray_cast((x, -200, z), (0, 1, 0))
            if hit is None:
                continue
            corners, loops, material = faces[index]
            if material in flat:
                image[j, i] = flat[material]
            else:
                uv = [Vector((*layer[k].uv, 0)) for k in loops]
                at = barycentric_transform(hit, *(points[k] for k in corners), *uv)
                image[j, i] = samplers[material](at.xy)
            seen[j, i], depth[j, i] = True, hit.y
    half = max(1, int(window * density / 2))
    clean = image.copy()
    for j in range(nz):
        for i in range(nx):
            if not seen[j, i]:
                continue
            rows = slice(max(0, j - half), j + half + 1)
            cols = slice(max(0, i - half), i + half + 1)
            near = seen[rows, cols] & (np.abs(depth[rows, cols] - depth[j, i]) < 2.5)
            clean[j, i] = np.median(image[rows, cols][near], axis=0)
    # Bleed into pixels beside the silhouette so edge faces do not pick up black.
    for _ in range(density):
        for dj, di in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            grow = ~seen & np.roll(seen, (dj, di), (0, 1))
            clean[grow] = np.roll(clean, (dj, di), (0, 1))[grow]
            seen |= grow
    clean[..., 3] = 1.
    index = texture_material(obj, f"M_{obj.name}_Clean{number}", (180, 140, 100), clean)
    layer = mesh.uv_layers.active.data
    count = 0
    for p in mesh.polygons:
        c = p.center
        if p.material_index == index or p.normal.y > -.15:
            continue
        if not (across[0] < c.x < across[1] and up[0] < c.z < up[1]):
            continue
        hit = tree.ray_cast((c.x, -200, c.z), (0, 1, 0))[0]
        if hit is None or c.y - hit.y > .8:
            continue
        p.material_index = index
        for k in p.loop_indices:
            co = mesh.vertices[mesh.loops[k].vertex_index].co
            layer[k].uv = ((co.x - x0) * density / nx, (co.z - z0) * density / nz)
        count += 1
    print(f"CLEAN {obj.name} {across} {up}: {count} faces")


def repaint_uv(obj, label, select, refine):
    """Reuse the scan atlas layout and recolour texels on the selected cloth faces."""
    import numpy as np
    from farmer_parts import texture_material

    mesh = obj.data
    layer = mesh.uv_layers.active.data
    mesh.calc_loop_triangles()
    points = np.array([tuple(v.co) for v in mesh.vertices])
    regions = {}
    source = {}
    for tri in mesh.loop_triangles:
        face = mesh.polygons[tri.polygon_index]
        index = face.material_index
        if not select(face, mesh.materials[index].name):
            continue
        if index not in source:
            source[index] = next((node.image for node in mesh.materials[index].node_tree.nodes
                                  if node.type == "TEX_IMAGE"), None)
        if source[index]:
            regions.setdefault(index, []).append(tri)
    for index, triangles in regions.items():
        image = source[index]
        width, height = image.size
        atlas = np.empty((height, width, 4), dtype=np.float32)
        image.pixels.foreach_get(atlas.reshape(-1))
        clean = atlas.copy()
        margin = np.full((height, width), -2., dtype=np.float32)
        for tri in triangles:
            ids = list(tri.vertices)
            uv = np.array([tuple(layer[i].uv) for i in tri.loops]) * (width, height) - .5
            edge1, edge2 = uv[1:] - uv[0]
            determinant = edge1[0] * edge2[1] - edge1[1] * edge2[0]
            if abs(determinant) < 1.e-6:
                continue
            x0, y0 = np.maximum(0, np.floor(uv.min(axis=0)).astype(int) - 2)
            x1, y1 = np.minimum((width, height), np.ceil(uv.max(axis=0)).astype(int) + 3)
            if x1 <= x0 or y1 <= y0:
                continue
            rows = slice(y0, y1)
            cols = slice(x0, x1)
            yy, xx = np.ogrid[y0:y1, x0:x1]
            u = ((xx - uv[0, 0]) * edge2[1] - (yy - uv[0, 1]) * edge2[0]) / determinant
            v = ((yy - uv[0, 1]) * edge1[0] - (xx - uv[0, 0]) * edge1[1]) / determinant
            weights = np.stack((1 - u - v, u, v), axis=-1)
            # Pad chart edges for bilinear filtering, preferring the nearest triangle.
            score = weights.min(axis=-1)
            near = (score >= -.24) & (score > margin[rows, cols])
            if not near.any():
                continue
            barycentric = np.maximum(weights[near], 0.)
            barycentric /= barycentric.sum(axis=1, keepdims=True)
            xyz = barycentric @ points[ids]
            rgb = atlas[rows, cols, :3][near]
            clean[rows, cols, :3][near] = refine(xyz, rgb)
            margin[rows, cols][near] = score[near]
        filename = f"M_{label}_{index}"
        material = texture_material(obj, filename, (128, 112, 90), clean)
        for tri in triangles:
            mesh.polygons[tri.polygon_index].material_index = material
        print(f"PAINT {filename}: {len(triangles)} faces")


def ease(values):
    values = values.clip(0., 1.)
    return values * values * (3 - 2 * values)


def fisher_sleeves(obj):
    import numpy as np

    def select(face, material):
        x, _, z = face.center
        return material in {"M_Fisher", "M_Fisher_VestRepair"} and 11.7 < abs(x) < 21.3 and 71 < z < 94.8

    def sharpen(points, rgb):
        x, _, z = points.T
        across = np.abs(x)
        r, g, b = rgb.T
        warmth = r - b
        # The scanned edge is a mixture of blue wool and warm linen. Preserve
        # already clean cloth and bias only its intermediate shades.
        linen = ease((warmth + .075 + .027 * (across - 14.7)) / .228)
        shade = ease((z - 75.) / 17.)
        blue = np.stack((.260 + .071 * shade, .330 + .083 * shade, .405 + .081 * shade), axis=1)
        cream = np.stack((.838 + .128 * shade, .726 + .161 * shade, .553 + .208 * shade), axis=1)
        target = blue * (1 - linen[:, None]) + cream * linen[:, None]
        blend = ease((warmth + .19) / .084) * ease((.316 - warmth) / .097)
        blend *= ease((across - 11.9) / 1.9) * ease((21.1 - across) / 2.5)
        blend *= ease((z - 71.2) / 3.4) * ease((94.8 - z) / 2.0)
        return rgb + (target - rgb) * (.88 * blend[:, None])

    repaint_uv(obj, "Fisher_SleeveSeam", select, sharpen)


def finish_fisher_collar(obj):
    """Replace the chipped cut with a continuous vest shoulder and keep the weighted neck insert."""
    import numpy as np
    from farmer_parts import texture_material

    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    uv = bm.loops.layers.uv.active
    closure = bm.faces.layers.int["ModuleClosure"]
    neck = mesh.materials.find("M_SK_Fisher_Torso_SkinNeck")
    lining = mesh.materials.find("M_Fisher_Torso_NeckClosure")
    height, slope = 94.20, .105

    def level(co):
        return co.z + slope * co.y

    faces = [f for f in bm.faces if f.material_index != neck and any(level(v.co) > height for v in f.verts)]
    edges = {e for f in faces for e in f.edges}
    verts = {v for f in faces for v in f.verts}
    bmesh.ops.bisect_plane(bm, geom=[*verts, *edges, *faces], dist=1.e-5,
                           plane_co=(0, 0, height), plane_no=(0, slope, 1))
    trim = [f for f in bm.faces if f.material_index != neck and level(f.calc_center_median()) > height + .0001]
    bmesh.ops.delete(bm, geom=trim, context="FACES")
    rim = [e for e in bm.edges if e.is_boundary and all(abs(level(v.co) - height) < .02 for v in e.verts)]
    bmesh.ops.remove_doubles(bm, verts=list({v for e in rim for v in e.verts}), dist=.027)
    rim = [e for e in bm.edges if e.is_boundary and all(abs(level(v.co) - height) < .02 for v in e.verts)]
    lids = bmesh.ops.holes_fill(bm, edges=rim, sides=0)["faces"]

    if lids:
        main_lid = max(lids, key=lambda face: face.calc_area())
        outer = set(main_lid.verts)
        for v in {v for lid in lids if lid != main_lid for v in lid.verts} - outer:
            v.co.z -= .34
    for v in bm.verts:
        x, _, z = v.co
        if x < -11.9 and 92.4 < z < 96.2:
            v.co.z -= max(0., z - 92.9) * smooth((-x - 11.9) / 5.2)

    # Keep blue wool behind the neck and continue the cream placket underneath its front.
    x0, x1, y0, y1 = -22., 22., -14., 14.
    x, y = np.meshgrid(np.linspace(x0, x1, 352), np.linspace(y0, y1, 224))
    cream = ease((-y - 4.2) / 3.2) * ease((5.95 - np.abs(x)) / 1.65)
    pixels = np.ones((*x.shape, 4), dtype=np.float32)
    pixels[..., :3] = np.array((78, 101, 121)) / 255.
    pixels[..., :3] += (np.array((218, 187, 141)) / 255. - pixels[..., :3]) * cream[..., None]
    material = texture_material(obj, "M_Fisher_ShoulderCap", (78, 101, 121), pixels)
    remnants = [f for f in bm.faces if f.material_index == lining
                and (f.calc_center_median().y > -.8 or abs(f.calc_center_median().x) > 5.2)]
    for face in [*lids, *remnants]:
        face.material_index = material
        face[closure] = 1
        face.smooth = True
        for loop in face.loops:
            x, y, _ = loop.vert.co
            loop[uv].uv = ((x - x0) / (x1 - x0), (y - y0) / (y1 - y0))
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    remaining = sum(e.is_boundary and any(abs(level(v.co) - height) < .02 for v in e.verts) for e in bm.edges)
    print(f"FISHER COLLAR: {len(trim)} chipped faces trimmed, {len(lids)} lids, {remaining} open edges")
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def finish_fisher_braid(obj):
    """Relax the short, folded edges at the braid contact while keeping its woven lobes."""
    mesh = obj.data
    closure = mesh.attributes["ModuleClosure"].data
    outward = {}
    caps = set()
    for face in mesh.polygons:
        ids = tuple(face.vertices)
        if closure[face.index].value:
            caps.update(ids)
        else:
            for i, index in enumerate(ids):
                outward.setdefault(index, set()).update((ids[i - 1], ids[(i + 1) % len(ids)]))
    seam = {i for i in caps & outward.keys()
            if -20.5 < mesh.vertices[i].co.x < -5.3 and 70.0 < mesh.vertices[i].co.z < 101.3}
    positions = [v.co.copy() for v in mesh.vertices]
    original = [co.copy() for co in positions]
    for _ in range(7):
        updates = {}
        for i in seam:
            neighbours = outward[i] & seam
            if len(neighbours) < 2:
                neighbours = outward[i]
            target = sum((positions[j] for j in neighbours), Vector()) / len(neighbours)
            delta = positions[i].lerp(target, .32) - original[i]
            updates[i] = original[i] + delta.normalized() * min(delta.length, .66)
        for i, co in updates.items():
            positions[i] = co
    for i in seam:
        mesh.vertices[i].co = positions[i]
    mesh.update()

    def select(face, material):
        x, y, z = face.center
        contact = closure[face.index].value or sum(i in seam for i in face.vertices) >= 2
        return material == "M_Fisher" and contact and -20.6 < x < -5.3 and y < -2. and 69.5 < z < 98.6

    def repaint(points, rgb):
        import numpy as np

        _, _, z = points.T
        tie = ease((z - 78.9) / 1.15) * ease((85.1 - z) / 1.2)
        bright = ease((rgb[:, 0] - .44) / .16) * (1 - tie)
        return rgb + (np.array((.365, .240, .130)) - rgb) * bright[:, None]

    round_contact = [f.index for f in mesh.polygons
                     if select(f, mesh.materials[f.material_index].name) and f.center.z < 97.]
    repaint_uv(obj, "Fisher_BraidEdge", select, repaint)
    for index in round_contact:
        closure[index].value = 0



def carpenter_trouser_join(obj):
    import numpy as np

    def select(face, material):
        _, y, z = face.center
        return 51.0 < z < 60.5 and y < -1.1 and (
            material == "M_Carpenter" or material.startswith("M_Carpenter_TrouserJoin"))

    def repaint(points, rgb):
        _, y, z = points.T
        r = rgb[:, 0]
        blend = ease((z - 51.7) / 4.75) * ease((-y - 1.0) / 2.4)
        blend *= 1 - ease((r - .400) / .146)
        # Match the extension at the join and ease out above the orange knee patches.
        return rgb + (np.array((106, 71, 27)) / 255. - rgb) * blend[:, None]

    repaint_uv(obj, "Carpenter_TrouserBlend", select, repaint)


def beekeeper_cuffs(obj):
    import numpy as np

    def select(face, material):
        x, _, z = face.center
        q = (abs(x) - 32.) * .65 - (z - 79.) * .76
        return material == "M_Beekeeper" and abs(x) > 21.5 and 71.5 < z < 96.5 and q < 6.8

    def repaint(points, rgb):
        x, _, z = points.T
        across = np.abs(x)
        q = (across - 32.) * .65 - (z - 79.) * .76
        r, g, b = rgb.T
        # Keep the cloth brightness and fold shading. Match its chroma to
        # cream on the sleeve and the cooler linen on the rolled cuff.
        ratio = b / np.maximum(r, .01)
        cuff = ease((q - .7) / 2.8) * ease((ratio - .76) / .12)
        target = np.stack((r, r * (.904 + .050 * cuff), r * (.778 + .113 * cuff)), axis=1)
        cloth = ease((g - .655) / .134) * ease((b - .535) / .105)
        blend = .83 * cloth * ease((across - 21.7) / 3.0) * ease((96.3 - z) / 3.4)
        blend *= ease((6.4 - q) / 1.65)
        return rgb + (target - rgb) * blend[:, None]

    repaint_uv(obj, "Beekeeper_Linen", select, repaint)

    def apron_side(face, material):
        x, y, z = face.center
        limit = 19.2 - 1.45 * smooth((z - 80.) / 5.)
        return material == "M_Beekeeper" and 12. < abs(x) < limit and -.6 < y < 10.3 and 73. < z < 86.8

    def remove_bleed(points, rgb):
        x, y, z = points.T
        across = np.abs(x)
        r, g, b = rgb.T
        limit = 19.2 - 1.45 * ease((z - 80.) / 5.)
        opacity = ease((b - .30) / .30) * ease((.232 - (r - g)) / .119)
        opacity *= ease((across - 12.3) / 2.05) * ease((limit - across) / 1.4)
        opacity *= ease((y + .6) / 2.2) * ease((10.3 - y) / 2.6)
        opacity *= ease((z - 73.3) / 4.1) * ease((86.7 - z) / 1.8)
        return rgb + (np.array((.773, .565, .228)) - rgb) * (.96 * opacity[:, None])

    repaint_uv(obj, "Beekeeper_ApronSide", apron_side, remove_bleed)



def even_hem_weights(obj, *, top, reach=3.0):
    """Let both layers of the long hem follow the legs together."""
    from mathutils.kdtree import KDTree

    mesh = obj.data
    low = [v for v in mesh.vertices if v.co.z < top + 6]
    tree = KDTree(len(low))
    for i, v in enumerate(low):
        tree.insert(v.co, i)
    tree.balance()
    before = [{g.group: g.weight for g in v.groups} for v in low]
    after = []
    for i, v in enumerate(low):
        total = {}
        for _, j, distance in tree.find_range(v.co, reach):
            share = 1 - distance / reach + .02
            for group, weight in before[j].items():
                total[group] = total.get(group, 0.) + weight * share
        scale = sum(total.values())
        blend = smooth((top + 6 - v.co.z) / 6)
        mixed = {g: before[i].get(g, 0.) * (1 - blend) + total.get(g, 0.) / scale * blend
                 for g in set(total) | set(before[i])}
        kept = sorted(mixed.items(), key=lambda item: -item[1])[:4]
        norm = sum(w for _, w in kept)
        after.append({g: w / norm for g, w in kept if w > 1e-5})
    for v, weights in zip(low, after):
        for group in [g.group for g in v.groups]:
            obj.vertex_groups[group].remove([v.index])
        for group, weight in weights.items():
            obj.vertex_groups[group].add([v.index], weight, "REPLACE")
    print(f"HEM {len(low)} points")


def relax_band(mesh, centre, half, *, passes=24):
    """Iron out a horizontal ridge without shrinking the cloth (Taubin smoothing)."""
    keys = [tuple(round(c, 3) for c in v.co) for v in mesh.vertices]
    places = {key: v.co.copy() for key, v in zip(keys, mesh.vertices)}
    links = {key: set() for key in places}
    for a, b in mesh.edge_keys:
        if keys[a] != keys[b]:
            links[keys[a]].add(keys[b])
            links[keys[b]].add(keys[a])
    band = {k: smooth(1.6 * (1 - abs(places[k].z - centre) / half)) for k in places
            if abs(places[k].z - centre) < half and links[k]}
    for step in range(passes * 2):
        factor = .6 if step % 2 == 0 else -.62
        moved = {k: places[k] + (sum((places[o] for o in links[k]), Vector()) / len(links[k]) - places[k])
                 * factor * weight for k, weight in band.items()}
        places.update(moved)
    for key, v in zip(keys, mesh.vertices):
        v.co = places[key]
    print(f"RELAX {len(band)} points around z={centre}")


def wrist_frame(arm, side):
    elbow = arm.matrix_world @ arm.data.bones[f"lowerarm_{side}"].head_local
    wrist = arm.matrix_world @ arm.data.bones[f"hand_{side}"].head_local
    return wrist, (wrist - elbow).normalized()


def cut_hand(bm, wrist, axis, offset, *, keep_hand, reach=34.):
    """Bisect across one forearm and delete either the hand or everything else."""
    sign = 1 if wrist.x > 0 else -1

    def near(v):
        return (v.co - wrist).length < reach and v.co.x * sign > abs(wrist.x) - 11

    faces = [f for f in bm.faces if all(near(v) for v in f.verts)]
    geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges}) + faces
    at = wrist + axis * offset
    cut = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=at, plane_no=axis, dist=1e-4,
                                 clear_outer=not keep_hand, clear_inner=False)["geom_cut"]
    loop = [e for e in cut if isinstance(e, bmesh.types.BMEdge) and e.is_valid]
    if keep_hand:
        hand = [f for f in bm.faces if all(near(v) and (v.co - at).dot(axis) > -1e-3 for v in f.verts)]
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f not in set(hand)], context="FACES")
        loop = [e for e in bm.edges if e.is_boundary and all(abs((v.co - at).dot(axis)) < .01 for v in e.verts)]
    else:
        loop = [e for e in loop if e.is_boundary]
    if len(loop) < 8:
        raise RuntimeError(f"Wrist cut found only {len(loop)} edges")
    return loop


def ring_measure(loop):
    length = sum(e.calc_length() for e in loop)
    centre = sum(((e.verts[0].co + e.verts[1].co) * .5 * e.calc_length() for e in loop), Vector()) / length
    return centre, length


def transplant_hands(parts, donor_blend, *, donor="Fisher"):
    """Swap the six-digit scan hands for the donor's clean left hand and its mirror image."""
    import numpy as np
    from farmer_parts import atlas_sample, texture_material

    obj = parts["Torso"]
    arm = obj.find_armature()
    existing = set(bpy.data.objects)
    with bpy.data.libraries.load(donor_blend, link=False) as (source, target):
        target.objects = [f"SK_{donor}_Torso"]
    other = target.objects[0]
    donor_arm = other.find_armature()
    donor_pixel = atlas_sample(other)
    skin_material = None

    for side in "lr":
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        uv = bm.loops.layers.uv.active
        deform = bm.verts.layers.deform.active
        wrist, axis = wrist_frame(arm, side)
        loop = cut_hand(bm, wrist, axis, -.4, keep_hand=False)
        centre, length = ring_measure(loop)

        hand = bmesh.new()
        hand.from_mesh(other.data)
        hand_uv = hand.loops.layers.uv.active
        hand_deform = hand.verts.layers.deform.active
        donor_wrist, donor_axis = wrist_frame(donor_arm, "l")
        donor_loop = cut_hand(hand, donor_wrist, donor_axis, .7, keep_hand=True)
        donor_centre, donor_length = ring_measure(donor_loop)
        names = {g.index: g.name for g in other.vertex_groups}
        if side == "r":
            for v in hand.verts:
                v.co.x = -v.co.x
            bmesh.ops.reverse_faces(hand, faces=hand.faces[:])
            donor_centre = Vector((-donor_centre.x, donor_centre.y, donor_centre.z))
            donor_axis = Vector((-donor_axis.x, donor_axis.y, donor_axis.z))
            names = {i: n[:-2] + "_r" if n.endswith("_l") else n for i, n in names.items()}

        colour = lambda edges, layer, pixel: np.median(
            [pixel(l[layer].uv) for e in edges for v in e.verts for l in v.link_loops], axis=0)
        ratio = colour(loop, uv, atlas_sample(obj)) / colour(donor_loop, hand_uv, donor_pixel)
        reach = lambda verts, at, along: max((v.co - at).dot(along) for v in verts)
        own = bmesh.new()
        own.from_mesh(obj.data)
        full = max((v.co - wrist).dot(axis) for v in own.verts
                   if (v.co - wrist).length < 34 and v.co.x * wrist.x > 0 and abs(v.co.x) > abs(wrist.x) - 11)
        own.free()
        scale = (length / donor_length + full / reach(hand.verts, donor_wrist if side == "l" else
                 Vector((-donor_wrist.x, donor_wrist.y, donor_wrist.z)), donor_axis)) / 2
        turn = donor_axis.rotation_difference(axis)
        target_centre = centre + axis * 1.3

        if skin_material is None:
            image = next(n.image for n in other.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE")
            width, height = image.size
            pixels = np.empty(width * height * 4, dtype=np.float32)
            image.pixels.foreach_get(pixels)
            pixels = pixels.reshape((height, width, 4))
            pixels[..., :3] = np.clip(pixels[..., :3] * ratio[:3], 0, 1)
            skin_material = texture_material(obj, "M_Carpenter_Hands", (225, 175, 130), pixels)

        groups = {g.name: g.index for g in obj.vertex_groups}
        copies = {}
        for v in hand.verts:
            offset = turn @ (v.co - donor_centre)
            along = offset.dot(axis)
            radial = offset - axis * along
            # The first few centimetres flare from the receiving wrist into the scaled palm.
            blend = smooth(along / 5.)
            girth = (length / donor_length) * (1 - blend) + scale * blend
            made = bm.verts.new(target_centre + axis * along * scale + radial * girth)
            for group, weight in v[hand_deform].items():
                if names[group] in groups:
                    made[deform][groups[names[group]]] = weight
            copies[v] = made
        for face in hand.faces:
            made = bm.faces.new([copies[v] for v in face.verts])
            made.material_index = skin_material
            made.smooth = True
            for a, b in zip(made.loops, face.loops):
                a[uv].uv = b[hand_uv].uv
        far = [bm.edges.get((copies[e.verts[0]], copies[e.verts[1]])) for e in donor_loop]
        bridge = bmesh.ops.bridge_loops(bm, edges=loop + far)["faces"]
        for face in bridge:
            face.material_index = 0
            face.smooth = True
        # One clean skin texel for the whole bridge: its corners come from unrelated atlas charts.
        clean = atlas_sample(obj)
        texels = [l[uv].uv.copy() for e in loop if e.is_valid for v in e.verts for l in v.link_loops
                  if l.face not in bridge and l.face.material_index == 0]
        middle = np.median([clean(t) for t in texels], axis=0)
        pin = min(texels, key=lambda t: float(((clean(t) - middle) ** 2).sum()))
        for face in bridge:
            for l in face.loops:
                l[uv].uv = pin
        band = {v for v in bm.verts if (v.co - target_centre).length < 14
                and -3.5 < (v.co - centre).dot(axis) < 5. and v.link_edges}
        for step in range(30):
            factor = .55 if step % 2 == 0 else -.57
            moved = {v: v.co + (sum((e.other_vert(v).co for e in v.link_edges), Vector()) / len(v.link_edges)
                                - v.co) * factor for v in band}
            for v, co in moved.items():
                v.co = co
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        print(f"HAND {side}: scale {scale:.3f}, wrist girth {length / donor_length:.3f}, "
              f"tint {ratio[:3].round(3)}, bridge {len(bridge)}")
        bm.to_mesh(obj.data)
        bm.free()
        hand.free()
    for extra in set(bpy.data.objects) - existing:
        bpy.data.objects.remove(extra)


def clear_hand_stains(obj):
    """Repaint stray dark scan triangles on the fingers with the skin beside them."""
    from farmer_parts import atlas_sample

    arm = obj.find_armature()
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    uv = bm.loops.layers.uv.active
    pixel = atlas_sample(obj)
    count = 0
    for side in "lr":
        wrist, axis = wrist_frame(arm, side)

        def stained(f):
            at = f.calc_center_median()
            if (at - wrist).length > 30 or (at - wrist).dot(axis) < 3 or abs(at.x) < abs(wrist.x) - 8:
                return False
            if f.material_index:
                material = obj.data.materials[f.material_index]
                shade = material.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value
                return shade[2] < .2
            r, g, b, _ = pixel(sum((l[uv].uv for l in f.loops), Vector((0, 0))) / len(f.loops))
            return b < .36

        bad = {f for f in bm.faces if stained(f)}
        for _ in range(4):
            for f in list(bad):
                good = next((n for e in f.edges for n in e.link_faces if n not in bad), None)
                if good:
                    f.material_index = good.material_index
                    for l in f.loops:
                        l[uv].uv = good.loops[0][uv].uv
                    bad.remove(f)
                    count += 1
    print(f"STAIN {obj.name}: {count} faces")
    bm.to_mesh(obj.data)
    bm.free()


def apply(name, parts):
    if name == "Carpenter":
        transplant_hands(parts, DONOR)
    for root, tip in PINKIES.get(name, ()):
        slim_pinky(parts["Torso"].data, root, tip)
    if name == "Fisher":
        finish_fisher_collar(parts["Torso"])
        finish_fisher_braid(parts["Head"])
        fisher_sleeves(parts["Torso"])
    if name in ("Fisher", "Beekeeper"):
        clear_hand_stains(parts["Torso"])
    if name == "Beekeeper":
        even_hem_weights(parts["Torso"], top=50.)
        beekeeper_cuffs(parts["Torso"])
    if name == "Carpenter":
        relax_band(parts["Legs"].data, 59.0, 6.5)
        parts["Legs"].data.update()
        carpenter_trouser_join(parts["Legs"])
    for obj in parts.values():
        obj.data.update()
    for number, (slot, across, up, window) in enumerate(SMUDGES.get(name, ())):
        despeckle(parts[slot], number, across, up, window)
