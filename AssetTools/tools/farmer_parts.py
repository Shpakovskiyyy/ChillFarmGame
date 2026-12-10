"""Separation and local skinning for the three source scans."""

from collections import Counter
import math

import bmesh
from mathutils import Vector


def smooth(value):
    value = min(1., max(0., value))
    return value * value * (3 - 2 * value)


CHARACTERS = {
    "Carpenter": dict(
        height=168.0,
        spine={"pelvis": (0, -.19, .035), "spine_01": (0, -.055, .048), "spine_02": (0, .075, .051),
               "spine_03": (0, .20, .046), "neck_01": (0, .355, .025), "head": (0, .415, .032),
               "head_end": (0, .975, .022)},
        side={"clavicle": (.055, .315, .028), "upperarm": (.177, .260, .036),
              "lowerarm": (.342, .101, .025), "hand": (.477, -.024, .027),
              "hand_end": (.566, -.258, .053), "thigh": (.123, -.240, .032),
              "calf": (.168, -.522, .023), "foot": (.182, -.788, .025),
              "ball": (.199, -.956, .197), "ball_end": (.205, -.964, .284)},
        arm=((.215, .237), (.085, .186), (.035, .202), (-.022, .269), (-.103, .328), (-.22, .375)),
        neck=(.372, .372, .18, None), neck_tilt=.13, waist=-.085, waist_cut=True, shoe_cut=-.755, trouser_join=-.349,
        eyes=((-0.089, .574), (.077, .574)), eye_half=(.033, .045),
        hat=("headband", .48, .630, 21.), hip_back={"r": 3.0, "l": 3.0},
        back_carry=(-.5, 24., -18., 46.), rod_carry=(51., -30.), axe_carry=(-24.08, 2.62, -.70, 100.)),
    "Fisher": dict(
        height=140.0,
        spine={"pelvis": (0, -.205, .054), "spine_01": (0, -.077, .069), "spine_02": (0, .059, .071),
               "spine_03": (0, .185, .052), "neck_01": (0, .330, .035), "head": (0, .389, .040),
               "head_end": (0, .975, .025)},
        side={"clavicle": (.055, .285, .035), "upperarm": (.165, .257, .046),
              "lowerarm": (.359, .099, .035), "hand": (.496, -.041, .047),
              "hand_end": (.563, -.271, .070), "thigh": (.128, -.248, .049),
              "calf": (.190, -.543, .043), "foot": (.231, -.813, .038),
              "ball": (.241, -.958, .190), "ball_end": (.247, -.968, .286)},
        arm=((.210, .247), (.06, .225), (.012, .237), (-.036, .285), (-.108, .350), (-.23, .401)),
        neck=(.353, .353, .18, None), waist=-.161, waist_cut=True, shoe_cut=-.767,
        eyes=((-0.098, .604), (.083, .604)), eye_half=(.036, .050),
        hat=("scarf", .47, .644, 23.), hip_back={"r": 5.0, "l": 2.0},
        back_carry=(4., 20., -10., 46.), rod_carry=(48., 0.), axe_carry=(-10.91, 3.41, -3.59, 105.)),
    "Beekeeper": dict(
        height=148.0,
        spine={"pelvis": (0, -.204, .045), "spine_01": (0, -.072, .053), "spine_02": (0, .058, .042),
               "spine_03": (0, .202, .024), "neck_01": (0, .349, .024), "head": (0, .403, .035),
               "head_end": (0, .975, .023)},
        side={"clavicle": (.054, .310, .031), "upperarm": (.158, .269, .038),
              "lowerarm": (.365, .078, .033), "hand": (.489, -.063, .045),
              "hand_end": (.557, -.286, .071), "thigh": (.121, -.243, .036),
              "calf": (.143, -.596, .022), "foot": (.164, -.826, .033),
              "ball": (.173, -.951, .194), "ball_end": (.177, -.966, .281)},
        arm=((.225, .232), (.119, .205), (.025, .241), (-.040, .276), (-.101, .347), (-.245, .381)),
        neck=(.384, .384, .18, None), neck_tilt=.16, waist=-.543, waist_cut=True, shoe_cut=-.812, trouser_join=-.583,
        eyes=((-0.091, .620), (.082, .620)), eye_half=(.037, .051),
        hat=("veil", .514, .659, 14.), hip_back={"r": 1.0, "l": 1.0},
        back_carry=(6., 22., 0., 46.), rod_carry=(48., -30.), axe_carry=(2.49, -8.52, 34.68, -15.)),
}


def is_braid(x, y, front, colour):
    if not (-.285 < x < -.088 and -.053 < y < .416 and front > .085):
        return False
    r, g, b = colour
    centre = -.189 - .023 * smooth((y - .14) / .31)
    tied = .123 < y < .188 and abs(x - centre) < .076 and front > .157 and r > 154 and g > 120
    hair = r > 1.17 * g and g > 1.19 * b and r < 156
    return tied or hair



def classify(name, obj, space, colours, config, is_forearm):
    """Use coloured regions where the original apron and braid are fused to cloth."""
    slots, mutable = [], []
    neck, waist, shoe = config["neck"][0], config["waist"], config["shoe_cut"]
    for poly, colour in zip(obj.data.polygons, colours):
        x, y = space.raw_xy(poly.center)
        front = -space.raw_back(poly.center)
        r, g, b = colour
        alter = False
        neck_level = y + config.get("neck_tilt", 0.) * (front - .06)
        bun = name == "Beekeeper" and front < -.076 and y > .345 and abs(r - b) < 21 and r < 190
        if neck_level >= neck or bun:
            slot = "Head"
        elif name == "Fisher" and is_braid(x, y, front, colour):
            slot, alter = "Head", True
        elif name == "Fisher" and waist <= y < -.076 and not is_forearm(x, y):
            slot = "Discard"
        elif y >= waist or is_forearm(x, y):
            slot = "Torso"
            alter = name == "Fisher" and -.29 < x < -.082 and -.06 < y < neck and front > .071
        elif y < shoe:
            slot = "Feet"
        elif name == "Beekeeper" and y >= config["trouser_join"]:
            slot = "Discard"
        elif name == "Carpenter" and -.346 < y < waist and abs(x) < .286:
            slot = "Torso" if r > 125 and r > g * 1.39 and b < .47 * g else "Legs"
            alter = True
        else:
            slot = "Legs"
        slots.append(slot)
        mutable.append(alter)

    edge_faces = {}
    for poly in obj.data.polygons:
        for edge in poly.edge_keys:
            edge_faces.setdefault(edge, []).append(poly.index)
    neighbours = [[] for _ in slots]
    for pair in edge_faces.values():
        for i in pair:
            neighbours[i].extend(j for j in pair if i != j)
    for _ in range(5):
        snapshot = slots.copy()
        for i, alter in enumerate(mutable):
            if alter and neighbours[i]:
                slot, count = Counter(snapshot[j] for j in neighbours[i]).most_common(1)[0]
                if count >= 2:
                    slots[i] = slot

    # Eliminate isolated label islands that a texture speck would otherwise export as loose triangles.
    remaining = set(range(len(slots)))
    while remaining:
        start = remaining.pop()
        region = [start]
        border = Counter()
        for i in region:
            for j in neighbours[i]:
                if slots[j] != slots[start]:
                    border[slots[j]] += 1
                elif j in remaining:
                    remaining.remove(j)
                    region.append(j)
        if border and len(region) < 70:
            replacement = border.most_common(1)[0][0]
            for i in region:
                slots[i] = replacement

    if name == "Carpenter":
        for f in obj.data.polygons:
            if slots[f.index] == "Legs" and space.raw_xy(f.center)[1] >= config["trouser_join"]:
                slots[f.index] = "Discard"
    rigid = {"head": set(), "pelvis": set()}
    return slots, rigid


def weights(name, obj, space, slots, config, arm_edge):
    """Use a continuous field at cuffs, knees and every modular boundary."""
    seen = [set() for _ in obj.data.vertices]
    for poly, slot in zip(obj.data.polygons, slots):
        for i in poly.vertices:
            seen[i].add(slot)
    group_names = {group.index: group.name for group in obj.vertex_groups}
    groups = {group.name: group for group in obj.vertex_groups}
    neck = config["neck"][0]
    for v in obj.data.vertices:
        x, y = space.raw_xy(v.co)
        front = -space.raw_back(v.co)
        on = seen[v.index]
        keep = {group_names[g.group]: g.weight for g in v.groups if g.weight > 1e-5}
        if on == {"Torso"} and -.07 < y < .14 and abs(x) < arm_edge(y):
            # A wrist-side triangle must not pull the pocket or the edge of the tunic.
            t = smooth((.145 - y) / .097) * smooth((arm_edge(y) - abs(x)) / .028)
            removed = 0.
            for bone in keep:
                if bone.startswith(("upperarm_", "lowerarm_", "hand_")):
                    removed += keep[bone] * t
                    keep[bone] *= 1 - t
            keep["spine_02"] = keep.get("spine_02", 0.) + removed
        if y > -.11 and "Torso" in on:
            pelvis_share = sum(w for bone, w in keep.items()
                               if bone.startswith(("thigh_", "calf_", "foot_", "ball_")))
            if pelvis_share:
                keep = {bone: w for bone, w in keep.items()
                        if not bone.startswith(("thigh_", "calf_", "foot_", "ball_"))}
                keep["pelvis"] = keep.get("pelvis", 0.) + pelvis_share
        side = "l" if x >= 0 else "r"
        if "Head" in on and name == "Fisher" and y < neck and x < -.078 and front > .074:
            t = smooth((y + .022) / .385)
            keep = {"head": t, "spine_03": 1 - t}
        elif "Head" in on:
            keep = {"head": 1.}
        elif (name == "Beekeeper" and y > neck - .10 and abs(x) < .23) or (y > neck - .077 and abs(x) < .21):
            if name == "Beekeeper":
                neck_level = y + config["neck_tilt"] * (front - .06)
                t = smooth((neck_level - neck + .046) / .051)
                across = 1 - smooth((abs(x) - .081) / .110)
            else:
                t = smooth((y - neck + .077) / .077)
                across = 1 - smooth((abs(x) - .087) / .123)
            if name == "Carpenter":
                t = smooth((y - neck + .040) / .037)
                across = 1 - smooth((abs(x) - .055) / .102)
            influence = t * across
            if name == "Carpenter" and "head" in keep:
                moved = keep.pop("head")
                keep["neck_01"] = keep.get("neck_01", 0.) + moved
            keep = {n: (1 - influence) * w for n, w in keep.items()}
            keep["head"] = keep.get("head", 0.) + influence
        elif "Torso" in on and -.35 < y < .225 and abs(x) > arm_edge(y):
            # Weight the splayed forearms continuously through the scan's sleeve rolls.
            elbow = config["side"]["lowerarm"][0]
            wrist = config["side"]["hand"][0]
            forearm = smooth((abs(x) - elbow + .087) / .169)
            hand = smooth((abs(x) - wrist + .047) / .103)
            arm = {f"hand_{side}": hand, f"lowerarm_{side}": (1 - hand) * forearm,
                   f"upperarm_{side}": (1 - hand) * (1 - forearm)}
            amount = smooth((.225 - y) / .128)
            keep = {n: (1 - amount) * w + amount * arm.get(n, 0.) for n, w in keep.items()}
            keep.update({n: amount * w for n, w in arm.items() if n not in keep})
        elif (name in {"Carpenter", "Beekeeper"} and y < -.065 and abs(x) < .41) or (
                name == "Fisher" and "Legs" in on and y < -.12 and abs(x) < .37):
            start = {"Carpenter": -.10, "Beekeeper": -.10, "Fisher": -.16}[name]
            span = {"Carpenter": .29, "Beekeeper": .48, "Fisher": .21}[name]
            thigh = smooth((start - y) / span)
            width = max(.035, .12 - .25 * max(0, -y - .18))
            if name == "Beekeeper":
                # The knee-length cloth is wider than a trouser leg. Spread the opposing
                # thigh influences across the front panel to avoid folding its centre into itself.
                t = smooth((y - config["waist"] + .11) / .11)
                width += (.17 - width) * t
            left = smooth((x + width) / (2 * width))
            knee = config["side"]["calf"][1]
            ankle = config["side"]["foot"][1]
            calf = smooth((knee + .111 - y) / .231)
            foot = smooth((ankle + .067 - y) / .129)
            ball = smooth((front - .114) / .143) * smooth((-.86 - y) / .12)
            keep = {"pelvis": (1 - thigh) * (1 - calf),
                    "thigh_l": thigh * left * (1 - calf), "thigh_r": thigh * (1 - left) * (1 - calf),
                    f"calf_{side}": calf * (1 - foot), f"foot_{side}": calf * foot * (1 - ball),
                    f"ball_{side}": calf * foot * ball}
            if name == "Fisher" and "Torso" in on:
                keep = {"pelvis": 1.}
        elif name == "Fisher" and "Torso" in on and y < -.055 and not abs(x) > arm_edge(y):
            keep = {"pelvis": 1.}
        keep = dict(sorted(keep.items(), key=lambda item: -item[1])[:4])
        total = sum(keep.values())
        for g in list(v.groups):
            obj.vertex_groups[g.group].remove([v.index])
        for bone, amount in keep.items():
            if amount > 0:
                groups[bone].add([v.index], amount / total, "REPLACE")


def braid_rims(rim, z):
    """Split the neck loop at the two points where the braid leaves the neckline."""
    first = next(i for i, v in enumerate(rim) if v.co.z >= z)
    ordered = rim[first:] + rim[:first]
    deepest = min(range(len(ordered)), key=lambda i: ordered[i].co.z)
    a = deepest
    b = deepest
    while ordered[a].co.z < z:
        a -= 1
    while b < len(ordered) - 1 and ordered[b].co.z < z:
        b += 1
    if ordered[b].co.z < z:
        ordered.append(ordered[0])
        b += 1
    contact = ordered[a:b + 1]
    neck = ordered[:a + 1] + ordered[b:]
    if neck[-1] == neck[0]:
        neck.pop()
    return contact, neck


def mirror_samples(bm, uv):
    """Sample the clean vest panel across the centreline."""
    from mathutils.bvhtree import BVHTree
    from mathutils.geometry import barycentric_transform

    faces = [f for f in bm.faces if len(f.verts) == 3 and f.calc_center_median().x > .1]
    bm.verts.index_update()
    points = [v.co.copy() for v in bm.verts]
    tree = BVHTree.FromPolygons(points, [[v.index for v in f.verts] for f in faces], all_triangles=True)

    def sample(x, z):
        hit, _, index, _ = tree.ray_cast((-x, -100, z), (0, 1, 0))
        if hit is None:
            return None, None
        face = faces[index]
        coord = barycentric_transform(hit, *(v.co for v in face.verts),
                                      *(Vector((*loop[uv].uv, 0)) for loop in face.loops))
        return hit.y, coord.xy.copy()

    return sample


def atlas_sample(obj, material_index=0):
    import numpy as np

    source = next(n.image for n in obj.data.materials[material_index].node_tree.nodes if n.type == "TEX_IMAGE")
    width, height = source.size
    atlas = np.empty(width * height * 4, dtype=np.float32)
    source.pixels.foreach_get(atlas)
    atlas = atlas.reshape((height, width, 4))

    def pixel(coord):
        u, v = coord
        return atlas[int(v % 1 * (height - 1)), int(u % 1 * (width - 1))]

    return pixel


def texture_material(obj, name, colour, pixels):
    import bpy
    from headwear import paint

    nz, nx, _ = pixels.shape
    image = bpy.data.images.new(name, nx, nz)
    image.pixels.foreach_set(pixels.reshape(-1))
    image.update()
    image.pack()
    material = paint(name, colour)
    nodes = material.node_tree.nodes
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    texture.extension = "EXTEND"
    nodes.active = texture
    material.node_tree.links.new(texture.outputs["Color"], nodes["Principled BSDF"].inputs["Base Color"])
    index = len(obj.data.materials)
    obj.data.materials.append(material)
    return index


def edge_texture(obj, rim, uv, name, colour):
    """Continue the colors on the scan edge into the fabric extension."""
    import numpy as np

    pixel = atlas_sample(obj)
    fill = np.array((*[c / 255 for c in colour], 1.))
    colours = [pixel(v.link_loops[0][uv].uv) for v in rim]
    row = np.array([.15 * colours[i - 1] + .7 * c + .15 * colours[(i + 1) % len(rim)]
                    for i, c in enumerate(colours)])
    row = np.concatenate((row, row[:1]))
    texels = np.empty((48, len(row), 4), dtype=np.float32)
    for j in range(len(texels)):
        t = smooth(j / (len(texels) - 1))
        texels[j] = row * (1 - t) + fill * t
    return texture_material(obj, name, colour, texels)


def planar_patch_material(obj, name, space, across_bounds, z_bounds, colour, pixel, *, axis=0, z_shear=0.):
    """Project a local atlas without interpolating across the original UV chart boundaries."""
    import numpy as np

    offset = 0. if axis == 0 else space.offset.y
    x0, x1 = ((x - offset) * space.scale for x in across_bounds)
    z0, z1 = (space.final((0, z, 0)).z for z in z_bounds)
    nx, nz = 192, 256
    pixels = np.empty((nz, nx, 4), dtype=np.float32)
    for j in range(nz):
        z = z0 + (j + .5) * (z1 - z0) / nz
        for i in range(nx):
            x = x0 + (i + .5) * (x1 - x0) / nx
            pixels[j, i] = pixel(x, z)
    index = texture_material(obj, name, colour, pixels)

    def apply(face, uv):
        face.material_index = index
        for loop in face.loops:
            p = loop.vert.co
            loop[uv].uv = ((p[axis] - x0) / (x1 - x0), (p.z + z_shear * p.y - z0) / (z1 - z0))

    return apply


def mirrored_patch_material(obj, name, sample, space, x_bounds, z_bounds, colour):
    pixel = atlas_sample(obj)
    fallback = (*[c / 255 for c in colour], 1.)

    def project(x, z):
        _, coord = sample(x, z)
        return pixel(coord) if coord is not None else fallback

    return planar_patch_material(obj, name, space, x_bounds, z_bounds, colour, project)


def clean_beekeeper_slits(bm, obj, uv, space):
    """Rebuild the recessed cloth color and soften both scanned slit edges."""
    from mathutils.bvhtree import BVHTree
    from mathutils.geometry import barycentric_transform

    s = space.scale
    pixel = atlas_sample(obj)
    bm.verts.index_update()
    points = [v.co.copy() for v in bm.verts]
    for sign, side in ((-1, "R"), (1, "L")):
        faces = [f for f in bm.faces if len(f.verts) == 3 and .19 * s < f.calc_center_median().x * sign < .392 * s]
        tree = BVHTree.FromPolygons(points, [[v.index for v in f.verts] for f in faces], all_triangles=True)

        def scan(y, z):
            hit, _, index, _ = tree.ray_cast((sign * 30, y, z), (-sign, 0, 0))
            if hit is None:
                return None, None
            face = faces[index]
            coord = barycentric_transform(hit, *(points[l.vert.index] for l in face.loops),
                                          *(Vector((*l[uv].uv, 0)) for l in face.loops))
            return sign * hit.x, pixel(coord.xy)

        def window(y, z):
            raw_y = y / s + space.offset.y
            _, raw_z = space.raw_xy(Vector((0, 0, z)))
            tail = smooth((-.36 - raw_z) / .16)
            front = 1 - smooth((abs(raw_y + .104 + .007 * tail) - .022) / .028)
            back = 1 - smooth((abs(raw_y - .083 - .009 * tail) - .023) / .029)
            return max(front, back) * smooth((-.302 - raw_z) / .041) * smooth((raw_z + .550) / .010)

        def project(y, z):
            _, colour = scan(y, z)
            if colour is None:
                return (.745, .515, .16, 1.)
            strength = window(y, z) * (1 - smooth((float(colour[0]) - .48) / .30))
            left, right = scan(y - .040 * s, z)[1], scan(y + .040 * s, z)[1]
            if left is not None and right is not None and strength:
                lining = (left + right) * .5 * .99
                lining[3] = 1.
                return colour * (1 - strength) + lining * strength
            return colour

        patch = planar_patch_material(obj, f"M_Beekeeper_Slit_{side}", space,
                                     (-.169, .15), (-.565, -.302), (189, 131, 41), project, axis=1)
        region = [f for f in faces if window(f.calc_center_median().y, f.calc_center_median().z) > 0]
        for v in {v for f in region for v in f.verts}:
            x, y, z = v.co
            strength = window(y, z)
            a, b = scan(y - .040 * s, z)[0], scan(y + .040 * s, z)[0]
            if a is not None and b is not None:
                toward = max(0., .5 * (a + b) - sign * x - .38)
                v.co.x += sign * .88 * toward * strength
        for f in region:
            patch(f, uv)


def plug_braid(bm, rim, slot, uv, space, edge_uv, sample, closure, spine, patch):
    """Cap braid and torso contact separately, copying vest depth and UVs from its clean side."""
    from mathutils.geometry import delaunay_2d_cdt

    crease = space.final((0, CHARACTERS["Fisher"]["neck"][0] - .004, 0)).z
    contact, neck = braid_rims(rim, crease)
    if len(contact) < 12 or len(neck) < 12:
        raise RuntimeError("The Fisher contact could not be separated from the neckline")
    deform = bm.verts.layers.deform.active
    if slot == "Torso":
        around = {face for vertex in contact for face in vertex.link_faces}
        rim_vertices = set(contact)
        panel = set(around)
        for _ in range(3):
            panel |= {face for f in panel for v in f.verts for face in v.link_faces
                      if -.32 < space.raw_xy(face.calc_center_median())[0] < -.061
                      and -space.raw_back(face.calc_center_median()) > .085}
        # Retain the original sleeve paint beyond the braid weld.
        panel = around | {face for face in panel if space.raw_xy(face.calc_center_median())[0] > -.242}
        for v in {v for face in panel for v in face.verts}:
            x, y = space.raw_xy(v.co)
            mirrored, _ = sample(v.co.x, v.co.z)
            if mirrored is None or x >= -.067:
                continue
            strength = smooth((.358 - y) / .013)
            if v not in rim_vertices and any(f not in panel for f in v.link_faces):
                strength *= .28
            v.co.y += (mirrored - v.co.y) * strength
            for group, amount in list(v[deform].items()):
                v[deform][group] = amount * (1 - strength)
            v[deform][spine] = v[deform].get(spine, 0.) + strength
        for face in panel:
            patch(face, uv)
    centre = sum((v.co for v in contact), Vector()) / len(contact)
    cap_uv = {}
    for a, b in zip(contact, contact[1:]):
        edge = bm.edges.get((a, b))
        if edge in edge_uv:
            i, j, u, v = edge_uv[edge]
            cap_uv[i], cap_uv[j] = u, v
    original = contact
    contact = []
    for source in original:
        at = source.co.lerp(centre, .015)
        if slot == "Torso":
            mirrored, _ = sample(at.x, at.z)
            if mirrored is not None:
                at.y = mirrored
        else:
            at.y -= .32
        point = bm.verts.new(at)
        for group, amount in source[deform].items():
            point[deform][group] = amount
        if source in cap_uv:
            cap_uv[point] = cap_uv[source]
        contact.append(point)
    for i, source in enumerate(original):
        j = (i + 1) % len(original)
        face = bm.faces.new((source, original[j], contact[j], contact[i]))
        face[closure] = int(slot == "Head")
        face.smooth = True
        if slot == "Torso":
            patch(face, uv)
        else:
            for loop in face.loops:
                loop[uv].uv = cap_uv.get(loop.vert, next(iter(cap_uv.values())))
    coords = [Vector((v.co.x, v.co.z + .021 * v.co.y)) for v in contact]
    default_uv = next(iter(cap_uv.values()))
    points = coords.copy()
    for z in range(math.ceil(min(p.y for p in coords)), math.floor(max(p.y for p in coords)), 2):
        for x in range(math.ceil(min(p.x for p in coords)), math.floor(max(p.x for p in coords)), 2):
            points.append(Vector((x + .25 * (z % 3), z + .18)))
    outline = list(range(len(contact)))
    area = sum(coords[i - 1].cross(p) for i, p in enumerate(coords))
    vertices, _, triangles, origins, _, _ = delaunay_2d_cdt(points, [], [outline], 1, 1e-6)
    mapping = {}
    for i in {i for tri in triangles for i in tri}:
        point = vertices[i]
        from_rim = [j for j in origins[i] if j < len(contact)]
        if from_rim:
            mapping[i] = contact[from_rim[0]]
            continue
        nearest = min(range(len(coords)), key=lambda j: (point - coords[j]).length_squared)
        source = contact[nearest]
        y = source.co.y - (.35 if slot == "Head" else 0.)
        if slot == "Torso":
            mirrored, _ = sample(point.x, point.y - .021 * y)
            if mirrored is not None:
                y = mirrored
        v = bm.verts.new((point.x, y, point.y - .021 * y))
        for group, amount in source[deform].items():
            v[deform][group] = amount
        mapping[i] = v
        cap_uv[v] = cap_uv.get(source, default_uv)
    for indices in triangles:
        corners = [mapping[i] for i in (indices if area > 0 else indices[::-1])]
        if len(set(corners)) != 3 or bm.faces.get(corners):
            continue
        face = bm.faces.new(corners)
        face[closure] = int(slot == "Head")
        face.material_index = 0
        face.smooth = True
        if slot == "Torso":
            patch(face, uv)
        else:
            for loop in face.loops:
                loop[uv].uv = cap_uv.get(loop.vert, default_uv)
    face = bm.faces.new(neck)
    face[closure] = 1
    candidates = [edge_uv[edge][2] for edge in face.edges if edge in edge_uv]
    pin = candidates[len(candidates) // 2] if candidates else default_uv
    for loop in face.loops:
        loop[uv].uv = pin
    bmesh.ops.triangulate(bm, faces=[face])
    print(f"BRAID {slot}: {len(triangles)} contact triangles, {len(neck)} neckline vertices")


def extend_trousers(name, bm, obj, rims, space, deform, pelvis, uv):
    """Continue both knees into a single trouser shell, then close the waistband."""
    from mathutils.bvhtree import BVHTree

    from headwear import paint

    s = space.scale
    scan = BVHTree.FromBMesh(bm)
    if name == "Carpenter":
        join, waist = -.302, -.093
        thigh_depth, thigh_width = .119, .117
        waist_width, waist_depth, centre_y = .222, .135, .008
        thickness, thigh_x, spread = .119, .111, .107
        cloth, band = (106, 71, 27), (96, 65, 26)
    else:
        join, waist = -.378, -.158
        thigh_depth, thigh_width = .129, .128
        waist_width, waist_depth, centre_y = .241, .135, .012
        thickness, thigh_x, spread = .128, .126, .124
        cloth, band = (110, 93, 52), (101, 83, 44)
    crotch = space.final((0, join, 0)).z
    top = space.final((0, waist, 0)).z
    material = len(obj.data.materials)
    obj.data.materials.append(paint(f"M_{name}_TrouserCloth", cloth))
    waistband = len(obj.data.materials)
    obj.data.materials.append(paint(f"M_{name}_Waistband", band))
    thighs = []
    for rim in rims:
        centre = sum((v.co for v in rim), Vector()) / len(rim)
        sign = math.copysign(1, centre.x)
        angles = [math.atan2((v.co.y - centre.y) / (thigh_depth * s), (v.co.x - centre.x) / (thigh_width * s))
                  % math.tau for v in rim]
        directions = [(v.co - centre).xy.normalized().to_3d() for v in rim]
        slopes = []
        for v, direction in zip(rim, directions):
            origin = v.co + 1.15 * direction - Vector((0, 0, 1.55))
            hit, _, _, _ = scan.ray_cast(origin, -direction, 3.8)
            slope = 0. if hit is None else (v.co - hit).dot(direction)
            slopes.append(max(-.32, min(.42, slope)) if name == "Carpenter" else max(-.59, min(.63, slope)))
        side = "L" if sign > 0 else "R"
        knee = edge_texture(obj, rim, uv, f"M_{name}_TrouserJoin_{side}", cloth)
        previous = rim
        previous_t = 0.
        for t, width in ((.073, 1.), (.17, .995), (.32, .978), (.49, .928), (.68, .864),
                         (.85, .803), (1., .745)):
            ring = []
            for v, a, direction, slope in zip(rim, angles, directions, slopes):
                target = Vector((sign * thigh_x * s + spread * s * math.cos(a),
                                 centre_y * s + thickness * s * math.sin(a),
                                 crotch + .009 * s * sign * math.cos(a)))
                at = centre.lerp(v.co, width).lerp(target, smooth(t))
                at.z = v.co.z + (target.z - v.co.z) * t
                at += direction * slope * min(1.6, (at.z - v.co.z) / 1.55) * (1 - smooth(t / .49))
                ring.append(pelvis_vertex(bm, at, v, deform, pelvis, .72 * smooth(t)))
            if t <= .49:
                join_rows(bm, previous, ring, knee, uv=uv, levels=(previous_t / .49, t / .49))
            else:
                join_rows(bm, previous, ring, material)
            previous, previous_t = ring, t
        thighs.append((sign, previous, angles))
    thighs.sort(key=lambda t: t[0])

    def arcs(ring, angle, start, end):
        # The paths are ordered by the boundary itself to keep the knee's
        # exact vertex count and connect all the skinning weights at its cut.
        def near(ref):
            return min(range(len(angle)), key=lambda i: abs((angle[i] - ref + math.pi) % math.tau - math.pi))

        a, b = near(start), near(end)
        winding = sum((angle[(i + 1) % len(angle)] - v + math.pi) % math.tau - math.pi
                      for i, v in enumerate(angle))
        step = 1 if winding > 0 else -1
        ordered = [ring[(a + step * j) % len(ring)] for j in range(len(ring))]
        cut = ordered.index(ring[b])
        return ordered[:cut + 1], ordered[cut:] + [ordered[0]]

    _, right, angles_r = thighs[0]
    _, left, angles_l = thighs[1]
    near_r, outer_r = arcs(right, angles_r, -.94, .94)
    near_l, outer_l = arcs(left, angles_l, 2.20, 4.08)
    near_l.reverse()

    # Build the crotch bridge across the two facing arcs, stitching the
    # unequal scan edge counts at their relative positions on the arc.
    i = j = 0
    while i < len(near_r) - 1 or j < len(near_l) - 1:
        next_r = (i + 1) / (len(near_r) - 1)
        next_l = (j + 1) / (len(near_l) - 1)
        if abs(next_r - next_l) < .001:
            vertices = (near_r[i], near_r[i + 1], near_l[j + 1], near_l[j])
            i, j = i + 1, j + 1
        elif next_r < next_l:
            vertices = (near_r[i], near_r[i + 1], near_l[j])
            i += 1
        else:
            vertices = (near_r[i], near_l[j + 1], near_l[j])
            j += 1
        bm.faces.new(vertices).material_index = material

    rim = outer_r + outer_l
    for i in (len(rim) - 1, len(outer_r) - 1):
        a, b = rim[i], rim[(i + 1) % len(rim)]
        _, mid = bmesh.utils.edge_split(bm.edges.get((a, b)), a, .5)
        mid.co.y += math.copysign(.012 * s, mid.co.y - centre_y * s)
        mid.co.z += .022 * s
        mid[deform][pelvis] = 1.
        for group in list(mid[deform].keys()):
            if group != pelvis:
                del mid[deform][group]
        rim.insert(i + 1, mid)

    previous = rim
    for t, width in ((.12, .98), (.39, 1.02), (.68, 1.), (.79, .973),
                     (.83, .991), (.88, 1.005), (.97, .996), (1., .965)):
        ring = []
        for source in rim:
            a = math.atan2((source.co.y - centre_y * s) / (thickness * s), source.co.x / ((thigh_x + spread) * s))
            target = Vector((width * waist_width * s * math.cos(a),
                             centre_y * s + width * waist_depth * s * math.sin(a), top))
            at = source.co.lerp(target, t)
            ring.append(pelvis_vertex(bm, at, source, deform, pelvis, smooth(t)))
        join_rows(bm, previous, ring, waistband if t >= .83 else material)
        previous = ring
    lid = bm.faces.new(previous)
    lid.material_index = waistband
    bmesh.ops.triangulate(bm, faces=[lid])


def repair_fisher_trousers(obj, space):
    """Replace the fused tassel contact with the opposite trouser panel."""
    from mathutils.geometry import delaunay_2d_cdt

    bm = bmesh.new()
    bm.from_mesh(obj.data)
    uv = bm.loops.layers.uv.active
    sample = mirror_samples(bm, uv)
    low = space.final((0, -.439, 0)).z
    high = space.final((0, -.113, 0)).z
    inside = -.045 * space.scale
    depth = space.final((0, 0, .118)).y
    wall = ((2, low), (2, high), (1, depth), (0, inside))
    # Cut only faces near the repair, to preserve the rest of the scan.
    for dim, value in wall:
        faces = [f for f in bm.faces if any(v.co.x < inside + 2.2 and v.co.y < depth + 2.2
                                            and low - 2.2 < v.co.z < high + 2.2 for v in f.verts)]
        geom = set(faces) | {e for f in faces for e in f.edges} | {v for f in faces for v in f.verts}
        centre, normal = Vector(), Vector()
        centre[dim] = value
        normal[dim] = 1
        bmesh.ops.bisect_plane(bm, geom=list(geom), dist=1e-5, plane_co=centre, plane_no=normal)

    old_border = {e for e in bm.edges if e.is_boundary}
    faces = [f for f in bm.faces if (p := f.calc_center_median()).x < inside and p.y < depth
             and low < p.z < high]
    bmesh.ops.delete(bm, geom=faces, context="FACES")
    outline = [e for e in bm.edges if e.is_boundary and e not in old_border]
    holes = bmesh.ops.holes_fill(bm, edges=outline, sides=0)["faces"]
    for cap in holes:
        rim = list(cap.verts)
        coords = [Vector((v.co.x, v.co.z)) for v in rim]
        pts = coords.copy()
        for z in range(math.ceil(min(p.y for p in coords)), math.floor(max(p.y for p in coords))):
            for x in range(math.ceil(min(p.x for p in coords)), math.floor(max(p.x for p in coords))):
                pts.append(Vector((x + .23 * (z % 3), z + .19)))
        area = sum(coords[i - 1].cross(p) for i, p in enumerate(coords))
        vertices, _, triangles, origins, _, _ = delaunay_2d_cdt(
            pts, [], [list(range(len(coords)))], 1, 1e-6)
        pins = {}
        for v in rim:
            loop = next((loop for loop in v.link_loops if loop.face != cap), None)
            if loop:
                pins[v] = loop[uv].uv.copy()
        from mathutils.kdtree import KDTree

        pixel = atlas_sample(obj)
        fallback = (151 / 255, 110 / 255, 53 / 255, 1.)
        nearest_seam = KDTree(len(rim))
        colours = []
        for i, (v, point) in enumerate(zip(rim, coords)):
            nearest_seam.insert((point.x, point.y, 0), i)
            _, donor = sample(point.x, point.y)
            outer = pixel(pins[v]) if v in pins else pixel(donor) if donor is not None else fallback
            inner = pixel(donor) if donor is not None else outer
            _, level = space.raw_xy(v.co)
            # Ignore sash pixels around the upper corners of the patch.
            colours.append((outer - inner).clip(-.15, .15) if level < -.161 and outer[0] < .81 else 0.)
        nearest_seam.balance()

        def project(x, z):
            _, donor = sample(x, z)
            if donor is None:
                return fallback
            close = nearest_seam.find_n((x, z, 0), min(4, len(rim)))
            corrections = [(colours[i], 1 / max(.04, distance) ** 2) for _, i, distance in close]
            shift = sum(colour * amount for colour, amount in corrections) / sum(w for _, w in corrections)
            return (pixel(donor) + shift * (1 - smooth(close[0][2] / 5.2))).clip(0, 1)

        patch = planar_patch_material(obj, "M_Fisher_TrouserRepair", space,
                                      (-.345, -.035), (-.445, -.108), (151, 110, 53), project)
        bm.faces.remove(cap)
        model = {}
        for i in {i for tri in triangles for i in tri}:
            point = vertices[i]
            border = [j for j in origins[i] if j < len(rim)]
            if border:
                model[i] = rim[border[0]]
                continue
            idx = min(range(len(coords)), key=lambda j: (point - coords[j]).length_squared)
            nearest = rim[idx]
            y, coord = sample(point.x, point.y)
            if y is None:
                y = nearest.co.y
            else:
                ref_y, _ = sample(nearest.co.x, nearest.co.z)
                if ref_y is not None:
                    y += (nearest.co.y - ref_y) * (1 - smooth((point - coords[idx]).length / 3.4))
            v = bm.verts.new((point.x, y, point.y))
            model[i] = v
            pins[v] = coord if coord is not None else pins.get(nearest, Vector((.5, .5)))
        for tri in triangles:
            face = bm.faces.new([model[i] for i in (tri if area > 0 else tri[::-1])])
            patch(face, uv)
    print(f"FISHER trousers: rebuilt {len(holes)} contact opening(s)")
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bm.to_mesh(obj.data)
    bm.free()


def fisher_sash_source(obj, space, is_forearm):
    """Keep the original two rope turns, knot and three hanging ends."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    uv = bm.loops.layers.uv.active
    pixel = atlas_sample(obj)
    z = space.final((0, -.149, 0)).z
    bmesh.ops.bisect_plane(bm, geom=[*bm.verts, *bm.edges, *bm.faces],
                           dist=1e-6, plane_co=(0, 0, z), plane_no=(0, 0, 1))
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    sample = mirror_samples(bm, uv)
    band, knot = [], set()
    for face in bm.faces:
        p = face.calc_center_median()
        x, level = space.raw_xy(p)
        if not -.423 < level < -.076 + 1e-6 or is_forearm(x, level):
            continue
        if level >= -.149:
            band.append(face)
        if not -.343 < x < -.065 or not -.423 < level < -.122 or -space.raw_back(p) < .099:
            continue
        coord = sum((loop[uv].uv for loop in face.loops), Vector((0, 0))) / len(face.loops)
        red, green, blue, _ = pixel(coord)
        mirrored, _ = sample(p.x, p.z)
        protrusion = (mirrored - p.y) / space.scale if mirrored is not None else -space.raw_back(p) - .084
        rope = red > .73 and green > .53 and blue > .31
        if protrusion > .053 or (rope and protrusion > .017):
            knot.add(face)
    # Keep the three substantial tassel surfaces and reject texture flecks.
    connected = []
    remaining = set(knot)
    while remaining:
        group = [remaining.pop()]
        for face in group:
            for edge in face.edges:
                adjacent = [f for f in edge.link_faces if f in remaining]
                remaining.difference_update(adjacent)
                group.extend(adjacent)
        if len(group) >= 14:
            connected.extend(group)

    cuts = []
    for group in (band, connected):
        points, faces, verts = [], [], {}
        for face in group:
            ids, texels = [], []
            for loop in face.loops:
                v = loop.vert
                if v not in verts:
                    verts[v] = len(points)
                    points.append(v.co.copy())
                ids.append(verts[v])
                texels.append(loop[uv].uv.copy())
            faces.append((ids, texels))
        cuts.append((points, faces))
    bm.free()
    print(f"FISHER sash: retained {sum(len(faces) for _, faces in cuts)} source triangles")
    return cuts


def graft_fisher_sash(bm, obj, space, uv, deform, pelvis, source, closure):
    from headwear import paint

    thigh = obj.vertex_groups["thigh_r"].index
    lining = len(obj.data.materials)
    obj.data.materials.append(paint("M_Fisher_RopeLining", (200, 154, 96)))
    for piece, (points, faces) in enumerate(source):
        verts, inside = [], []
        for point in points:
            co = point.copy()
            _, level = space.raw_xy(co)
            blend = .91 * smooth((-.158 - level) / .205)
            if piece:
                co.y += .30 * smooth((level + .153) / .025)
            for row, at in ((verts, co), (inside, co + Vector((0, .66, 0))) if piece else (None, None)):
                if row is None:
                    continue
                v = bm.verts.new(at)
                v[deform][pelvis] = 1 - blend
                if blend:
                    v[deform][thigh] = blend
                row.append(v)
        piece_faces = []
        backs = dict(zip(verts, inside))
        for indices, texels in faces:
            face = bm.faces.new([verts[j] for j in indices])
            piece_faces.append(face)
            for loop, coord in zip(face.loops, texels):
                loop[uv].uv = coord
            if piece:
                back = bm.faces.new([inside[j] for j in reversed(indices)])
                back[closure] = 1
                back.material_index = lining
        if piece:
            edges = {e for face in piece_faces for e in face.edges if e.is_boundary}
            for edge in edges:
                a, b = edge.verts
                backing = bm.faces.new((a, b, backs[b], backs[a]))
                backing[closure] = 1
                backing.material_index = lining
    z = space.final((0, -.076, 0)).z
    seam = {v for e in bm.edges if e.is_boundary for v in e.verts if abs(v.co.z - z) < .002}
    bmesh.ops.remove_doubles(bm, verts=list(seam), dist=.002)


def overlap_fisher_waist(bm, rim, deform, pelvis):
    centre = sum((v.co for v in rim), Vector()) / len(rim)
    inner = []
    for v in rim:
        point = centre.lerp(v.co, .94)
        point.z = v.co.z + 2.45
        inner.append(pelvis_vertex(bm, point, v, deform, pelvis, 1.))
    return inner


def fisher_waist_material(obj, rim, uv):
    import numpy as np

    fill = np.array((.615, .465, .24, 1.))
    samplers = {i: atlas_sample(obj, i) for i in range(len(obj.data.materials))
                if any(n.type == "TEX_IMAGE" for n in obj.data.materials[i].node_tree.nodes)}
    colours = []
    for v in rim:
        samples = [samplers[l.face.material_index](l[uv].uv) for l in v.link_loops
                   if l.face.material_index in samplers]
        cloth = [c for c in samples if .38 < c[0] < .80 and .23 < c[1] < .64 and .06 < c[2] < .34]
        colours.append(np.mean(cloth, axis=0) if cloth else fill)
    row = np.array([.22 * colours[i - 1] + .56 * c + .22 * colours[(i + 1) % len(rim)]
                    for i, c in enumerate(colours + colours[:1])])
    texels = np.stack([row * (1 - t) + fill * t for t in (0., .18, .38, .55, .7, .82, .93, 1.)])
    return texture_material(obj, "M_Fisher_WaistOverlap", (157, 119, 61), texels.astype(np.float32))


def fisher_neck_insert(bm, obj, space, deform):
    """Continue the neck into the head so it stays covered through the turn."""
    from headwear import Geometry, angles, paint

    head = obj.vertex_groups["head"].index
    neck = obj.vertex_groups["neck_01"].index
    ring = Geometry()
    rows = []
    level, front, rx, ry = .353, .038, .094, .087
    colour = (222, 164, 104)
    for height, radius in ((-.027, .76), (-.013, .98), (.001, 1.), (.014, .91), (.037, .72)):
        rows.append([space.final((rx * radius * math.cos(a), level + height, front - ry * radius * math.sin(a)))
                     for a in angles(40)])
    ring.skin(rows, 0, capped=True)
    index = len(obj.data.materials)
    obj.data.materials.append(paint(f"M_{obj.name}_SkinNeck", colour))
    verts = []
    for co in ring.vertices:
        v = bm.verts.new(co)
        t = smooth((space.raw_xy(co)[1] - level + .025) / .025)
        if t:
            v[deform][head] = t
        if t < 1:
            v[deform][neck] = 1 - t
        verts.append(v)
    for ids in ring.faces:
        bm.faces.new([verts[j] for j in ids]).material_index = index


def relax_rim(rim, amount=.46, passes=5):
    """Round scan chatter along a cut loop, including both copies of a shared rim."""
    for _ in range(passes):
        points = [v.co.copy() for v in rim]
        for i, v in enumerate(rim):
            a, b = points[i - 1], points[(i + 1) % len(rim)]
            v.co = points[i].lerp((a + b) * .5, amount)


def join_rows(bm, previous, ring, material, *, uv=None, levels=None):
    for i, v in enumerate(previous):
        j = (i + 1) % len(previous)
        face = bm.faces.new((v, previous[j], ring[j], ring[i]))
        face.material_index = material
        if uv is not None:
            u, w = (i + .5) / (len(ring) + 1), (i + 1.5) / (len(ring) + 1)
            low, high = levels
            for loop, coord in zip(face.loops, ((u, low), (w, low), (w, high), (u, high))):
                loop[uv].uv = coord


def pelvis_vertex(bm, coordinate, source, deform, pelvis, blend):
    v = bm.verts.new(coordinate)
    if blend < 1:
        for group, amount in source[deform].items():
            v[deform][group] = amount * (1 - blend)
    v[deform][pelvis] = v[deform].get(pelvis, 0.) + blend
    return v


def carpenter_seat_scan(obj, space):
    """Sample the original trouser seat under the apron straps in the repainted scan."""
    from mathutils.bvhtree import BVHTree
    from mathutils.geometry import barycentric_transform

    mesh = obj.data
    coords = [v.co.copy() for v in mesh.vertices]
    uv = mesh.uv_layers.active.data
    pixel = atlas_sample(obj)
    faces = []
    texels = []
    for p in mesh.polygons:
        _, level = space.raw_xy(p.center)
        if -.43 < level < -.082 and space.raw_back(p.center) > .040:
            uv_tri = [uv[i].uv.copy() for i in p.loop_indices]
            c = pixel(sum(uv_tri, Vector((0, 0))) / 3)
            if c[0] < .51 or c[0] - c[1] < .158:
                faces.append(tuple(p.vertices))
                texels.append([Vector((*at, 0)) for at in uv_tri])
    tree = BVHTree.FromPolygons(coords, faces, all_triangles=True)

    def sample(x, z):
        hit, _, i, _ = tree.ray_cast((x, 65, z), (0, -1, 0))
        if hit is None:
            return None, None
        at = barycentric_transform(hit, *(coords[v] for v in faces[i]), *texels[i])
        return hit.y, pixel(at.xy)

    return sample


def finish_carpenter_seat(bm, obj, space, uv, sample, apron):
    """Project the scan's rounded seat and seam onto the closed trouser waist."""
    import numpy as np

    scale = space.scale
    base = np.array((106 / 255, 71 / 255, 27 / 255, 1.), dtype=np.float32)

    def scan_amount(x, z):
        _, level = space.raw_xy(Vector((0, 0, z)))
        width = .144 + .065 * smooth((-.09 - level) / .205)
        across = 1 - smooth((abs(x) / scale - width + .037) / .040)
        return smooth((level + .350) / .04) * across

    def project(x, z):
        _, colour = sample(x, z)
        if colour is None:
            return base
        # Sample across a fraction of a scan triangle so the centre stitch
        # stays soft at the working texture resolution.
        nearby = [sample(x + dx, z + dz)[1] for dx, dz in ((-.29, 0), (.29, 0), (0, -.29), (0, .29))]
        cloth = (2 * colour + sum(c if c is not None else colour for c in nearby)) / 6
        _, level = space.raw_xy(Vector((0, 0, z)))
        across = 1 - smooth((abs(x) / scale - .058) / .070)
        fade = smooth((level + .327) / .055) * smooth((-.106 - level) / .051)
        stitch = 1 - smooth((abs(x) - .70) / 2.15)
        variation = np.clip(cloth - base, -.044, .044)
        return base + variation * (fade * across * (.25 + .75 * stitch))

    patch = planar_patch_material(obj, "M_Carpenter_ScanSeat", space,
                                  (-.245, .245), (-.369, -.082), (106, 71, 27), project)

    cloth_faces = {i for i, mat in enumerate(obj.data.materials)
                   if mat.name == "M_Carpenter_TrouserCloth"}
    transition = []
    for v in bm.verts:
        x, level = space.raw_xy(v.co)
        depth = abs(level - CHARACTERS["Carpenter"]["trouser_join"])
        if depth < .027:
            anchor = Vector((math.copysign(.147 * scale, x), -.019 * scale, v.co.z))
            direction = (v.co - anchor).normalized()
            transition.append((v, direction, .46 * (1 - smooth(depth / .027))))
    for _ in range(5):
        for v, direction, blend in transition:
            average = sum((e.other_vert(v).co for e in v.link_edges), Vector()) / len(v.link_edges)
            v.co += direction * (average - v.co).dot(direction) * blend
    for v in bm.verts:
        x, level = space.raw_xy(v.co)
        if not -.348 < level < -.088:
            continue
        rear = smooth((space.raw_back(v.co) - .056) / .070)
        if rear:
            probes = [sample(v.co.x + dx, v.co.z + dz)[0]
                      for dx, dz in ((0, 0), (-.46, 0), (.46, 0), (0, -.51), (0, .51))]
            depths = [d for d in probes if d is not None]
            if depths:
                target = sum(depths) / len(depths)
                v.co.y += (target - v.co.y) * rear * scan_amount(v.co.x, v.co.z) * len(depths) / len(probes)
        behind = space.raw_back(v.co) > .115 and abs(x) < .180
        if level > -.343 and not behind:
            angle_weight = 1 - smooth((abs(v.co.y / scale - .008) - .045) / .094)
            height_weight = smooth((level + .318) / .125) * smooth((-.049 - level) / .052)
            v.co.x *= 1 - .13 * smooth((abs(x) - .143) / .075) * angle_weight * height_weight
            origin = Vector((0, .008 * scale, v.co.z))
            direction = (v.co - origin).normalized()
            hit, cloth, _, _ = apron.ray_cast(origin + 48 * direction, -direction)
            if hit:
                limit = (cloth - origin).dot(direction) - 1.64
                if (v.co - origin).length > limit > .095 * scale:
                    v.co = origin + limit * direction
    for face in bm.faces:
        p = face.calc_center_median()
        _, level = space.raw_xy(p)
        if face.material_index in cloth_faces and -.355 < level < -.087 and space.raw_back(p) > .082:
            patch(face, uv)


def finish_braid_seam(bm, uv, closure, patch):
    """Fill the short remaining chains where the scan doubles back on itself."""
    remaining = {edge for edge in bm.edges if edge.is_boundary}
    while remaining:
        first = remaining.pop()
        chain = list(first.verts)
        for end in (1, 0):
            if end == 0:
                chain.reverse()
            while True:
                at = chain[-1]
                following = [e for e in at.link_edges if e in remaining]
                if len(following) != 1:
                    break
                edge, = following
                remaining.remove(edge)
                other = edge.other_vert(at)
                if other in chain:
                    break
                chain.append(other)
        if not 3 <= len(chain) <= 7 or bm.faces.get(chain):
            continue
        colour = next((loop[uv].uv.copy() for loop in chain[0].link_loops), Vector((.5, .5)))
        face = bm.faces.new(chain)
        face[closure] = int(patch is None)
        if patch is not None:
            patch(face, uv)
        else:
            for loop in face.loops:
                loop[uv].uv = colour
        bmesh.ops.triangulate(bm, faces=[face])


def clean_carpenter_collar(bm, obj, uv, space):
    """Continue the olive collar and skin across the damaged edge by the open placket."""
    sample = mirror_samples(bm, uv)
    pixel = atlas_sample(obj)

    def project(x, z):
        _, at = sample(min(-.012 * space.scale, x - .004 * space.scale), z)
        return pixel(at) if at is not None else (.855, .62, .40, 1.)

    patch = planar_patch_material(obj, "M_Carpenter_CollarBlend", space,
                                  (-.160, .016), (.242, .387), (114, 110, 50), project)
    for v in bm.verts:
        x, z = space.raw_xy(v.co)
        front = -space.raw_back(v.co)
        if -.147 < x < -.014 and .260 < z < .366 and front > .066:
            donor, _ = sample(v.co.x, v.co.z)
            if donor is not None:
                blend = smooth((x + .147) / .031) * smooth((-.014 - x) / .033)
                blend *= smooth((z - .260) / .038) * smooth((.366 - z) / .027)
                v.co.y += (donor - v.co.y) * .44 * blend
    for f in bm.faces:
        p = f.calc_center_median()
        x, z = space.raw_xy(p)
        if -.133 < x < .002 and .265 < z < .371 and -space.raw_back(p) > .072:
            patch(f, uv)


def clean_beekeeper_collar(bm, obj, uv, space, slot):
    from headwear import paint

    pixel = atlas_sample(obj)
    index = len(obj.data.materials)
    obj.data.materials.append(paint(f"M_Beekeeper_{slot}_CollarLining", (228, 171, 113)))
    for f in bm.faces:
        p = f.calc_center_median()
        x, level = space.raw_xy(p)
        if abs(x) > .195 or not .329 < level < .421:
            continue
        coords = sum((l[uv].uv for l in f.loops), Vector((0, 0))) / len(f.loops)
        r, g, b, _ = pixel(coords)
        grey = abs(r - b) < .16 and r < .83
        if grey and (slot == "Torso" or -space.raw_back(p) > .041 and level < .394):
            f.material_index = index
    if slot == "Torso":
        top = space.final((0, .380, 0)).z
        for v in bm.verts:
            x, level = space.raw_xy(v.co)
            back = space.raw_back(v.co)
            if abs(x) > .189 or level < .343:
                continue
            tuck = smooth((level - .343) / .047) * smooth((back - .009) / .070)
            v.co.x *= 1 - .13 * tuck
            v.co.y -= 2.45 * tuck
            v.co.z -= max(0., v.co.z - top) * tuck
    return index



def cap_parts(name, parts, space, *, fisher_sash=None, carpenter_seat=None):
    """Finish cut rims using recessed end caps and an inset trouser waist."""
    for slot, obj in parts.items():
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        uv = bm.loops.layers.uv.active
        deform = bm.verts.layers.deform.active
        closure = bm.faces.layers.int.new("ModuleClosure")
        pelvis = obj.vertex_groups["pelvis"].index
        neck_lining = 0
        if name == "Beekeeper" and slot in {"Head", "Torso"}:
            neck_lining = clean_beekeeper_collar(bm, obj, uv, space, slot)
        if name == "Carpenter" and slot in {"Head", "Torso"}:
            from headwear import paint

            neck_lining = len(obj.data.materials)
            obj.data.materials.append(paint(f"M_Carpenter_{slot}_NeckLining", (225, 169, 117)))
        if name == "Beekeeper" and slot == "Legs":
            for v in bm.verts:
                x, z = space.raw_xy(v.co)
                taper = smooth((z + .735) / .121)
                v.co.x += (.157 * space.scale * math.copysign(1, x) - v.co.x) * .20 * taper
                v.co.y += (.009 * space.scale - v.co.y) * .12 * taper
        if name == "Fisher" and slot == "Torso":
            graft_fisher_sash(bm, obj, space, uv, deform, pelvis, fisher_sash, closure)
        edges = [edge for edge in bm.edges if edge.is_boundary]
        edge_uv = {}
        for edge in edges:
            loop, = edge.link_loops
            edge_uv[edge] = (loop.vert, loop.link_loop_next.vert, loop[uv].uv.copy(),
                             loop.link_loop_next[uv].uv.copy())
        sample = patch = None
        lining = 0
        if name == "Fisher" and slot == "Torso":
            sample = mirror_samples(bm, uv)
            patch = mirrored_patch_material(obj, "M_Fisher_VestRepair", sample, space,
                                            (-.35, -.034), (-.083, .366), (77, 102, 122))
        if slot == "Torso" and name in {"Carpenter", "Beekeeper"}:
            import headwear

            rgb = (187, 111, 34) if name == "Carpenter" else (189, 131, 41)
            obj.data.materials.append(headwear.paint(f"M_{name}_ApronLining", rgb))
            lining = len(obj.data.materials) - 1
        new_faces = bmesh.ops.holes_fill(bm, edges=edges, sides=0)["faces"]
        bm.normal_update()
        knee_rims = []
        for face in new_faces:
            rim = list(face.verts)
            centre = sum((v.co for v in rim), Vector()) / len(rim)
            x, y = space.raw_xy(centre)
            deep = len(rim) > 18 and slot == "Legs" and y > (-.47 if name != "Beekeeper" else -.65)
            if len(rim) > 12:
                ys = [space.raw_xy(v.co)[1] for v in rim]
                print(f"RIM {name}/{slot}: {len(rim)} verts, x={x:.3f}, y={y:.3f} ({min(ys):.3f} to {max(ys):.3f})")
            ankle = name in {"Fisher", "Carpenter", "TripoCarpenter"} and len(rim) > 12 and y < -.69
            if ankle:
                relax_rim(rim, amount=.52, passes=8)
            collar = name in {"Beekeeper", "Carpenter", "TripoCarpenter"} and y > .32 and slot in {"Head", "Torso"}
            if collar:
                relax_rim(rim, amount=.47, passes=9 if len(rim) > 15 else 3)
            if name == "Beekeeper" and slot == "Torso" and y < -.50:
                relax_rim(rim, amount=.5, passes=5)
            if name == "Fisher" and slot == "Head" and y > .19:
                for v in rim:
                    x, level = space.raw_xy(v.co)
                    front = -space.raw_back(v.co)
                    if x > .058 and front < .088 and level < .361:
                        v.co.x *= .86
                        v.co.z += .30
            braid = name == "Fisher" and slot in {"Head", "Torso"} and .19 < y < .33 and x < -.035
            if braid:
                bm.faces.remove(face)
                spine = obj.vertex_groups["spine_03"].index
                plug_braid(bm, rim, slot, uv, space, edge_uv, sample, closure, spine, patch)
                continue
            texture = [c for edge in face.edges if edge in edge_uv for c in edge_uv[edge][2:]]
            face_uv = next(iter(texture), Vector((.5, .5)))
            if deep and name in {"Beekeeper", "Carpenter"}:
                knee_rims.append(rim)
                bm.faces.remove(face)
                continue
            index = neck_lining if collar else lining if y < -.10 else 0
            if len(rim) <= 8:
                face[closure] = 1
                face.material_index = index
                for loop in face.loops:
                    loop[uv].uv = face_uv
                continue
            if slot in ("Head", "Feet") or (slot == "Torso" and y < .15):
                inset_z = .85 if slot in ("Head", "Torso") else -.65
            else:
                inset_z = -.70
            bm.faces.remove(face)
            inner = []
            for v in rim:
                contraction, depth = .90 if name == "Beekeeper" and y < -.50 else .96, inset_z
                if ankle:
                    contraction, depth = .90, -.45 if slot == "Feet" else .25
                if collar:
                    contraction, depth = (.86, .82) if slot == "Head" else (.84, 1.16)
                if name == "Beekeeper" and slot == "Torso" and y < -.50:
                    contraction, depth = .945, .68
                at = centre.lerp(v.co, contraction) + Vector((0, 0, depth))
                point = bm.verts.new(at)
                blend = .58 if collar and slot == "Torso" else 0.
                for group, amount in v[deform].items():
                    point[deform][group] = amount * (1 - blend)
                if blend:
                    group = obj.vertex_groups["head"].index
                    point[deform][group] = point[deform].get(group, 0.) + blend
                inner.append(point)
            waist_overlap = name == "Fisher" and slot == "Legs" and y > -.20
            if waist_overlap:
                bmesh.ops.delete(bm, geom=inner, context="VERTS")
                inner = overlap_fisher_waist(bm, rim, deform, pelvis)
                index = fisher_waist_material(obj, rim, uv)
                join_rows(bm, rim, inner, index, uv=uv, levels=(0., 1.))
            for i, v in enumerate(rim if not waist_overlap else ()):
                j = (i + 1) % len(rim)
                face = bm.faces.new((v, rim[j], inner[j], inner[i]))
                face[closure] = int(not (name == "Beekeeper" and slot in {"Head", "Torso"} and y > .32))
                face.material_index = index
                face.smooth = True
                a, b = face_uv, face_uv
                entry = edge_uv.get(bm.edges.get((v, rim[j])))
                if entry:
                    first, _, u, w = entry
                    a, b = (u, w) if first == v else (w, u)
                for loop, coord in zip(face.loops, (a, b, b, a)):
                    loop[uv].uv = coord
            face = bm.faces.new(inner)
            face[closure] = 1
            face.material_index = index
            for loop in face.loops:
                loop[uv].uv = Vector((.5, 1.)) if waist_overlap else face_uv
            bmesh.ops.triangulate(bm, faces=[face])
        if knee_rims:
            if len(knee_rims) != 2:
                raise RuntimeError(f"Expected two trouser rims, found {len(knee_rims)}")
            extend_trousers(name, bm, obj, knee_rims, space, deform, pelvis, uv)
            if name == "Carpenter":
                finish_carpenter_seat(bm, obj, space, uv, carpenter_seat, parts["Torso"])
        remaining = [edge for edge in bm.edges if edge.is_boundary]
        if remaining:
            filled = bmesh.ops.holes_fill(bm, edges=remaining, sides=0)["faces"]
            for face in filled:
                neighbour = next((f for edge in face.edges for f in edge.link_faces if f != face), None)
                face[closure] = 1
                face.material_index = neighbour.material_index if neighbour else 0
                pin = neighbour.loops[0][uv].uv.copy() if neighbour else Vector((.5, .5))
                for loop in face.loops:
                    loop[uv].uv = pin
            bmesh.ops.triangulate(bm, faces=filled)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
        if name == "Carpenter" and slot == "Torso":
            clean_carpenter_collar(bm, obj, uv, space)
        if name == "Beekeeper" and slot == "Torso":
            clean_beekeeper_slits(bm, obj, uv, space)
        if name == "Fisher" and slot in {"Head", "Torso"}:
            from headwear import paint

            idx = len(obj.data.materials)
            obj.data.materials.append(paint(f"M_Fisher_{slot}_NeckClosure", (221, 163, 106)))
            for f in bm.faces:
                if f[closure] and all(space.raw_xy(v.co)[1] > .319 for v in f.verts):
                    f.material_index = idx
            pixel = atlas_sample(obj)
            for v in bm.verts:
                x, z = space.raw_xy(v.co)
                front = -space.raw_back(v.co)
                if z > .326 and -.096 < x < .23 and -.125 < front < .125:
                    blue = [pixel(l[uv].uv) for l in v.link_loops if l.face.material_index == 0]
                    if blue and sum(b > 1.10 * r for r, g, b, a in blue) / len(blue) > .27:
                        strength = smooth((z - .326) / .018) * smooth((x + .096) / .06)
                        strength *= 1 - smooth((abs(x) - .115) / .080)
                        v.co.z += (1.3 if slot == "Head" else -2.05) * strength
                        v.co.x *= 1 - .21 * strength
            if slot == "Torso":
                fisher_neck_insert(bm, obj, space, deform)
        if name == "Fisher" and slot in {"Head", "Torso"}:
            bmesh.ops.dissolve_degenerate(bm, dist=.0017, edges=bm.edges[:])
            bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
            seam = {v for edge in bm.edges if edge.is_boundary for v in edge.verts}
            bmesh.ops.remove_doubles(bm, verts=list(seam), dist=.010)
            finish_braid_seam(bm, uv, closure, patch)
            seen = set()
            for face in list(bm.faces):
                key = frozenset(face.verts)
                if key in seen:
                    bm.faces.remove(face)
                else:
                    seen.add(key)
        if name == "Fisher" and slot == "Torso":
            micro_seam = [e for e in bm.edges if e.is_boundary and e.calc_length() < .32
                          and all(.29 < space.raw_xy(v.co)[1] < .38 for v in e.verts)]
            if micro_seam:
                bmesh.ops.collapse(bm, edges=micro_seam, uvs=True)
            left = [e for e in bm.edges if e.is_boundary]
            for f in bmesh.ops.holes_fill(bm, edges=left, sides=0)["faces"]:
                f[closure] = 1
                neighbour = next((other for e in f.edges for other in e.link_faces if other != f), None)
                if neighbour:
                    f.material_index = neighbour.material_index
                    for loop in f.loops:
                        loop[uv].uv = neighbour.loops[0][uv].uv
            left = [e for e in bm.edges if e.is_boundary]
            for f in bmesh.ops.triangle_fill(bm, edges=left, use_beauty=True)["geom"]:
                if isinstance(f, bmesh.types.BMFace):
                    f[closure] = 1
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        if name == "Beekeeper" and slot == "Torso":
            bm.normal_update()
            for f in bm.faces:
                p = f.calc_center_median()
                _, z = space.raw_xy(p)
                inward = p.x * f.normal.x + p.y * f.normal.y < 0
                if z < -.501 and (inward or f.normal.z < -.48):
                    f.material_index = lining
        if name == "Fisher" and slot == "Torso":
            bm.normal_update()
            repair = obj.data.materials.find("M_Fisher_VestRepair")
            # Refolding the contact onto the vest can turn narrow scan
            # triangles inside out in the reprojected patch.
            reflected = [f for f in bm.faces if f.material_index == repair and f.normal.y > .025]
            bmesh.ops.reverse_faces(bm, faces=reflected)
        remainder = sum(edge.is_boundary for edge in bm.edges)
        print(f"CAP {name}/{slot}: {len(edges)} boundary edges, {remainder} remaining")
        bm.to_mesh(obj.data)
        bm.free()



def smooth_sections(parts):
    """Match exterior corner normals at cut seams after baking the rest pose."""
    surfaces = {}
    per_part = {}
    for part in parts.values():
        mesh = part.data
        mesh.update()
        closure = mesh.attributes.get("ModuleClosure")
        is_closure = [bool(value.value) for value in closure.data] if closure else [False] * len(mesh.polygons)
        vertices = [tuple(round(c, 4) for c in v.co) for v in mesh.vertices]
        inner = {}
        for face, cap in zip(mesh.polygons, is_closure):
            face.use_smooth = True
            if face.area <= 1e-10:
                continue
            for i, index in enumerate(face.vertices):
                prev = mesh.vertices[face.vertices[i - 1]].co
                at = mesh.vertices[index].co
                next_co = mesh.vertices[face.vertices[(i + 1) % len(face.vertices)]].co
                weight = (prev - at).angle(next_co - at, 0)
                bucket, key = (inner, index) if cap else (surfaces, vertices[index])
                bucket[key] = bucket.get(key, Vector()) + face.normal * weight
        per_part[part] = vertices, inner, is_closure
    for part, (vertices, inner, is_closure) in per_part.items():
        mesh = part.data
        normals = [(0., 0., 0.)] * len(mesh.loops)
        mirrored = {}
        repair = {i for i, material in enumerate(mesh.materials) if material.name in (
            "M_Fisher_VestRepair", "M_Fisher_SleeveSeam_4")}
        if repair:
            from mathutils.bvhtree import BVHTree
            from mathutils.geometry import barycentric_transform

            source = [f for f in mesh.polygons if f.center.x > 3.8 and f.center.y < -3. and f.normal.y < -.24]
            points = [v.co.copy() for v in mesh.vertices]
            tree = BVHTree.FromPolygons(points, [tuple(f.vertices) for f in source], all_triangles=True)
            indices = {i for f in mesh.polygons if f.material_index in repair for i in f.vertices}
            for i in indices:
                x, _, z = points[i]
                hit, _, index, _ = tree.ray_cast((-x, -100, z), (0, 1, 0))
                if hit is None:
                    continue
                ids = source[index].vertices
                edge_normals = [surfaces.get(vertices[j], source[index].normal).normalized() for j in ids]
                normal = barycentric_transform(hit, *(points[j] for j in ids), *edge_normals)
                mirrored[i] = Vector((-normal.x, normal.y, normal.z)).normalized()
        for face, cap in zip(mesh.polygons, is_closure):
            for loop_index, index in zip(face.loop_indices, face.vertices):
                normal = inner.get(index, face.normal) if cap else surfaces.get(vertices[index], face.normal)
                normals[loop_index] = mirrored.get(index, normal.normalized()) if face.material_index in repair else normal.normalized()
        mesh.normals_split_custom_set(normals)
