"""Splits the fused crown of a generated tree into leaf pads for the game's see-through effect.

  blender -b -P tools/blender_tree_pads.py -- <in_dir> <out_root> [Name ...]

Reads <in_dir>/SM_<Name>.blend (written by the prop mode of blender_prep.py) and writes the split tree to
<out_root>/Trees/ as .fbx, .blend and .json, plus three pictures in <out_root>/check/: the tree, its pads in
random colours, and the tree with the pads nearest the camera removed.

A generated tree is one closed mesh. Steps:
  1. every face is wood or leaf, by the hue of its texture colour; blend colours follow their neighbours;
  2. each connected piece of foliage is divided into pads that grow over the surface and prefer to meet in the
     creases between clumps;
  3. every pad, and the wood, becomes a closed shell of its own: the cut edges are capped inwards, so nothing
     looks hollow once a neighbour fades. Normals are kept, so the whole crown shows no seams;
  4. each corner carries its pad's centre and radius in UV2 and UV3, in the encoding of the game's TreePadSetup
     (CENTER_Z_MARKER and so on must match TreePadSetup.h). Wood carries the zero record.
The game's own bake only touches the tree families it knows by name and leaves these meshes alone.
"""
import colorsys, heapq, json, math, os, random, sys
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

# TreePadSetup.h
CENTER_Z_MARKER, CENTER_Z_LIMIT, RADIUS_MARKER, RADIUS_LIMIT = 8192, 2048, 4096, 512

# Hue in degrees: below WOOD_HUE is wood, above LEAF_HUE leaf, between them a blend that follows its neighbours.
WOOD_HUE, LEAF_HUE = 50.0, 67.5
OVERRIDES = {
    'Birch': {'96A74D': 'blend', '5D5B38': 'wood', 'C7C075': 'wood', 'F0D69C': 'wood'},
    'BirchYoung': {'CDC97C': 'wood', '9F8E64': 'wood', 'EFDAA8': 'wood'},
    'Juniper': {'567853': 'blend', '7E7445': 'wood'},
    'Spruce': {'565240': 'wood'},
    'SnowSpruce': {'BDDFF1': 'leaf', 'F6FBFD': 'leaf', '8EB6AB': 'leaf'},
}
BARE = {'HoneyTree', 'SkeletonTree'}     # no crown: all wood

PAD_SHARE = 0.17                         # wanted pad radius, as a share of the crown's widest side
PAD_MIN, PAD_MAX = 28.0, 140.0           # cm
MAX_PADS = 26
CREASE_COST = 5.0                        # how much dearer it is to grow across a crease
RADIUS_MARGIN = 1.08                     # simplified LODs move rim vertices a little past the true radius
GAP = 0.005                              # cm between a pad's rim and its neighbour's

CAP_STEP, CAP_DEPTH = 4.0, 28.0           # cm: a cap edge that would show through the leaves sinks in these steps
CAP_CLEAR = 0.5                          # cm: caps must stay this far below the leaves, or they flicker

# Colour toning, multiplied into saturation and value.
LEAF_TONE, WOOD_TONE = (0.86, 0.94), (0.74, 0.92)


def log(*parts):
    print('[pads]', *parts, flush=True)


def kind_of(hex_colour, name):
    override = OVERRIDES.get(name, {}).get(hex_colour)
    if override:
        return override
    r, g, b = (int(hex_colour[i:i + 2], 16) / 255 for i in (0, 2, 4))
    hue = colorsys.rgb_to_hsv(r, g, b)[0] * 360
    return 'wood' if hue < WOOD_HUE else 'leaf' if hue > LEAF_HUE else 'blend'


def read_texture(image):
    w, h = image.size
    px = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(px)
    return px.reshape(h, w, 4)


def components(faces, neighbours, allowed):
    """Connected groups of faces; allowed(a, b) says whether two neighbours belong together."""
    seen, groups = set(), []
    for start in faces:
        if start in seen:
            continue
        seen.add(start)
        stack, group = [start], []
        while stack:
            f = stack.pop()
            group.append(f)
            for g in neighbours[f]:
                if g not in seen and allowed(f, g):
                    seen.add(g)
                    stack.append(g)
        groups.append(group)
    return groups


def classify(name, colours, face_colour, neighbours, centres, height):
    n = len(face_colour)
    if name in BARE:
        return np.zeros(n, bool)
    kinds = [kind_of(c, name) for c in colours]
    log(name, 'colours', dict(zip(colours, kinds)))
    state = [kinds[c] for c in face_colour]
    # Blends take the majority of their decided neighbours, from the rim inwards.
    for _ in range(200):
        changes = {}
        for f in range(n):
            if state[f] != 'blend':
                continue
            near = [state[g] for g in neighbours[f] if state[g] != 'blend']
            if near:
                changes[f] = 'leaf' if near.count('leaf') * 2 >= len(near) else 'wood'
        if not changes:
            break
        for f, s in changes.items():
            state[f] = s
    leaf = np.array([s == 'leaf' for s in state])
    # Specks: a small patch inside the other kind joins it. Twice, since the first pass can free others.
    for _ in range(2):
        for group in components(range(n), neighbours, lambda a, b: leaf[a] == leaf[b]):
            limit = 0.012 * n
            low = centres[group][:, 2].mean() < 0.12 * height
            if len(group) < limit or (leaf[group[0]] and low and len(group) < 0.05 * n):
                if any(leaf[g] != leaf[f] for f in group for g in neighbours[f]):
                    leaf[group] = not leaf[group[0]]
    return leaf


def split_component(group, count, neighbours, centres, normals, areas, rng):
    """Divides a connected group of faces into count connected pads."""
    if count <= 1:
        return [group]
    pts, weight = centres[group], areas[group]
    # Weighted k-means for well spread seeds.
    seeds = [pts[rng.choice(len(pts), p=weight / weight.sum())]]
    for _ in range(1, count):
        d = np.min(((pts[:, None] - np.array(seeds)[None]) ** 2).sum(-1), axis=1) * weight
        seeds.append(pts[np.argmax(d)])
    seeds = np.array(seeds)
    for _ in range(15):
        label = np.argmin(((pts[:, None] - seeds[None]) ** 2).sum(-1), axis=1)
        for j in range(count):
            if (label == j).any():
                seeds[j] = np.average(pts[label == j], axis=0, weights=weight[label == j])
    inside = set(group)
    owner = {}
    # Grow over the surface; crossing a crease costs more, so pads meet there. One re-centring pass.
    starts = [group[int(np.argmin(((pts - s) ** 2).sum(-1)))] for s in seeds]
    for turn in range(3):
        owner, queue = {}, [(0.0, s, j) for j, s in enumerate(starts)]
        heapq.heapify(queue)
        while queue:
            cost, f, j = heapq.heappop(queue)
            if f in owner:
                continue
            owner[f] = j
            for g in neighbours[f]:
                if g not in inside or g in owner:
                    continue
                step = centres[g] - centres[f]
                length = float(np.linalg.norm(step))
                # Concave: the neighbour rises above this face's plane.
                crease = max(0.0, float(np.dot(step, normals[f] - normals[g])) / max(length, 1e-4))
                heapq.heappush(queue, (cost + length * (1 + CREASE_COST * crease), g, j))
        pads = [[f for f in group if owner.get(f) == j] for j in range(count)]
        pads = [p for p in pads if p]
        if turn < 2:
            starts = []
            for p in pads:
                c = np.average(centres[p], axis=0, weights=areas[p])
                starts.append(p[int(np.argmin(((centres[p] - c) ** 2).sum(-1)))])
            count = len(starts)
    return pads


def make_pads(leaf, neighbours, centres, normals, areas, rng):
    faces = [int(f) for f in np.flatnonzero(leaf)]
    if not faces:
        return []
    span = centres[faces].max(0) - centres[faces].min(0)
    radius = float(np.clip(PAD_SHARE * max(span), PAD_MIN, PAD_MAX))
    groups = components(faces, neighbours, lambda a, b: leaf[b])
    big = [g for g in groups if len(g) >= 0.01 * len(faces)] or [max(groups, key=len)]
    wanted = [max(1, round(areas[g].sum() / (math.pi * radius ** 2 * 1.5))) for g in big]
    if sum(wanted) > MAX_PADS:
        scale = MAX_PADS / sum(wanted)
        wanted = [max(1, round(w * scale)) for w in wanted]
    pads = [p for g, w in zip(big, wanted) for p in split_component(g, w, neighbours, centres, normals, areas, rng)]
    # Crumbs join the nearest pad.
    middles = np.array([centres[p].mean(0) for p in pads])
    for g in groups:
        if not any(g is b for b in big):
            pads[int(np.argmin(((middles - centres[g].mean(0)) ** 2).sum(-1)))].extend(g)
    small = 0.015 * len(faces)
    while len(pads) > 1 and min(map(len, pads)) < small:
        i = min(range(len(pads)), key=lambda k: len(pads[k]))
        crumb = pads.pop(i)
        middles = np.array([centres[p].mean(0) for p in pads])
        pads[int(np.argmin(((middles - centres[crumb].mean(0)) ** 2).sum(-1)))].extend(crumb)
    return pads


def boundary_loops(tris):
    """Rim of a face set as ordered vertex loops, running the way a cap has to be wound."""
    edges = {}
    for t in tris:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            edges[(a, b)] = edges.get((a, b), 0) + 1
    following = {}
    for (a, b) in edges:
        if (b, a) not in edges:
            following.setdefault(b, []).append(a)
    loops = []
    while following:
        start = next(iter(following))
        loop, at = [start], start
        while True:
            options = following.get(at)
            if not options:
                break
            nxt = options.pop()
            if not options:
                del following[at]
            if nxt == start:
                break
            loop.append(nxt)
            at = nxt
        if len(loop) >= 3:
            loops.append(loop)
    return loops


DIRECTIONS = [Vector((math.cos(i * math.tau / 14) * math.cos(tilt), math.sin(i * math.tau / 14) * math.cos(tilt), math.sin(tilt)))
              for tilt in (-0.2, 0.2, 0.6, 0.95, 1.25) for i in range(14)] + [Vector((0, 0, 1))]


def cap_shows(surface, a, b, tip):
    """Whether a cap triangle can be seen from outside the closed tree, from any side it faces."""
    normal = np.cross(b - a, tip - a)
    size = np.linalg.norm(normal)
    if size < 1e-6:
        return False
    normal = normal / size
    facing = [d for d in DIRECTIONS if d.dot(Vector(normal)) > 0.05]
    for u, v in ((.45, .45), (.75, .2), (.2, .75), (.3, .3), (.6, .1), (.1, .6), (0, 0), (.9, .07), (.07, .9), (.6, .37), (.37, .6)):
        at = Vector(a * u + b * v + tip * (1 - u - v) + normal * CAP_CLEAR)
        if any(surface.ray_cast(at, d)[0] is None for d in facing):
            return True
    return False


def visible_caps(out_v, out_f, is_cap, height):
    """The caps that show as more than a hairline on the closed tree, found by drawing it from 50 sides."""
    levels = 12
    to_linear = lambda c: c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    ramp = [to_linear(k / (levels - 1)) for k in range(levels)]
    colours = np.zeros((len(out_f), 4), np.float32)
    colours[:, 3] = 1
    for i, f in enumerate(is_cap, 1):
        colours[f, :3] = ramp[i % levels], ramp[i // levels % levels], ramp[i // levels ** 2]
    mesh = bpy.data.meshes.new('Probe')
    mesh.from_pydata([tuple(v) for v in out_v], [], out_f)
    layer = mesh.color_attributes.new('Id', 'FLOAT_COLOR', 'CORNER')
    layer.data.foreach_set('color', np.repeat(colours, 3, 0).ravel())
    mesh.color_attributes.active_color = layer
    scene = bpy.data.scenes.new('Probe')
    probe, cam = bpy.data.objects.new('Probe', mesh), bpy.data.objects.new('ProbeCam', bpy.data.cameras.new('ProbeCam'))
    scene.collection.objects.link(probe)
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.render_aa = 'OFF'
    shading = scene.display.shading
    shading.light, shading.color_type, shading.show_backface_culling = 'FLAT', 'VERTEX', True
    scene.view_settings.view_transform = 'Standard'
    side = 640
    scene.render.resolution_x = scene.render.resolution_y = side
    span = float(np.ptp(np.array(out_v), axis=0).max())
    cam.data.type, cam.data.ortho_scale, cam.data.clip_end = 'ORTHO', span * 1.25, span * 10
    target = Vector(np.array(out_v).min(0) + np.ptp(np.array(out_v), axis=0) / 2)
    path = os.path.join(bpy.app.tempdir, 'probe.png')
    scene.render.filepath = path
    found = set()
    for tilt in (-0.15, 0.15, 0.5, 0.85, 1.2):
        for i in range(10):
            turn = (i + tilt) * math.tau / 10
            view = Vector((math.cos(turn) * math.cos(tilt), math.sin(turn) * math.cos(tilt), math.sin(tilt)))
            cam.location = target + view * span * 3
            cam.rotation_euler = (-view).to_track_quat('-Z', 'Y').to_euler()
            bpy.ops.render.render(write_still=True, scene=scene.name)
            image = bpy.data.images.load(path)
            px = np.empty(side * side * 4, np.float32)
            image.pixels.foreach_get(px)
            bpy.data.images.remove(image)
            digits = np.rint(px.reshape(side, side, 4)[:, :, :3] * (levels - 1)).astype(int)
            ids = digits[:, :, 0] + digits[:, :, 1] * levels + digits[:, :, 2] * levels ** 2
            ids[px.reshape(side, side, 4)[:, :, 3] < 0.5] = 0
            # A 2 x 2 block of cap pixels is a patch; the cut between two pads is thinner.
            solid = (ids[1:, 1:] > 0) & (ids[:-1, 1:] > 0) & (ids[1:, :-1] > 0) & (ids[:-1, :-1] > 0)
            for part in (ids[1:, 1:], ids[:-1, 1:], ids[1:, :-1], ids[:-1, :-1]):
                found.update(np.unique(part[solid]).tolist())
    bpy.data.scenes.remove(scene)
    bpy.data.objects.remove(probe)
    bpy.data.objects.remove(cam)
    bpy.data.meshes.remove(mesh)
    return {is_cap[i - 1] for i in found if 0 < i <= len(is_cap)}


def split_tree(name, in_dir, out_root):
    bpy.ops.wm.open_mainfile(filepath=os.path.join(in_dir, f'SM_{name}.blend'))
    with open(os.path.join(in_dir, f'SM_{name}.json')) as f:
        report = json.load(f)
    obj, col = bpy.data.objects[f'SM_{name}'], bpy.data.objects[f'UCX_SM_{name}_00']
    mesh = obj.data
    mesh.calc_loop_triangles()
    nl, nt = len(mesh.loops), len(mesh.loop_triangles)
    co = np.empty(len(mesh.vertices) * 3, np.float32); mesh.vertices.foreach_get('co', co); co = co.reshape(-1, 3).astype(float)
    tri_v = np.empty(nt * 3, np.int32); mesh.loop_triangles.foreach_get('vertices', tri_v); tri_v = tri_v.reshape(-1, 3)
    tri_l = np.empty(nt * 3, np.int32); mesh.loop_triangles.foreach_get('loops', tri_l); tri_l = tri_l.reshape(-1, 3)
    uv = np.empty(nl * 2, np.float32); mesh.uv_layers[0].data.foreach_get('uv', uv); uv = uv.reshape(-1, 2)
    corner_n = np.array([c.vector[:] for c in mesh.corner_normals], np.float32)
    material = mesh.materials[0]
    image = next(node.image for node in material.node_tree.nodes if node.type == 'TEX_IMAGE' and node.image)

    p = co[tri_v]
    cross = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    doubled = np.linalg.norm(cross, axis=1)
    areas, normals = np.maximum(doubled / 2, 1e-6), cross / np.maximum(doubled, 1e-9)[:, None]
    centres = p.mean(1)

    colours = [c.split()[0] for c in report['colours']]
    table = np.array([[int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)] for c in colours])
    px = read_texture(image)
    h, w = px.shape[:2]
    votes = np.zeros((nt, len(colours)))
    for a, b, c in ((1/3, 1/3, 1/3), (.6, .2, .2), (.2, .6, .2), (.2, .2, .6)):
        at = uv[tri_l[:, 0]] * a + uv[tri_l[:, 1]] * b + uv[tri_l[:, 2]] * c
        texel = px[(at[:, 1] * h).astype(int) % h, (at[:, 0] * w).astype(int) % w, :3]
        votes[np.arange(nt), ((texel[:, None] - table[None]) ** 2).sum(-1).argmin(1)] += 1
    face_colour = votes.argmax(1)

    by_edge = {}
    for f, t in enumerate(tri_v):
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            by_edge.setdefault((min(a, b), max(a, b)), []).append(f)
    neighbours = [set() for _ in range(nt)]
    for fs in by_edge.values():
        for f in fs:
            neighbours[f].update(g for g in fs if g != f)

    height = co[:, 2].max()
    rng = np.random.default_rng(7)
    leaf = classify(name, colours, face_colour, neighbours, centres, height)
    pads = make_pads(leaf, neighbours, centres, normals, areas, rng)
    wood = [int(f) for f in np.flatnonzero(~leaf)]
    crown_mid = centres[leaf].mean(0) if leaf.any() else None

    vertex_n = np.zeros_like(co)
    for k in range(3):
        np.add.at(vertex_n, tri_v[:, k], cross)
    vertex_n /= np.maximum(np.linalg.norm(vertex_n, axis=1), 1e-9)[:, None]
    surface = BVHTree.FromPolygons([tuple(v) for v in co], [tuple(int(i) for i in t) for t in tri_v])
    dropped, is_cap = 0, []

    # ---- rebuild: one closed shell per part
    out_v, out_f, out_uv, out_n, out_part, caps = [], [], [], [], [], 0
    records = []
    for part, faces in enumerate([wood] + pads):
        if not faces:
            records.append((0, 0, 0, 0))
            continue
        middle = centres[faces].mean(0)
        index, tris = {}, [[int(v) for v in tri_v[f]] for f in faces]
        loops = boundary_loops(tris) if pads else []
        rim = {v for loop in loops for v in loop}
        first = len(out_v)
        for t in tris:
            for v in t:
                if v not in index:
                    index[v] = len(out_v)
                    at = co[v]
                    if v in rim:
                        to = middle - at
                        at = at + to / max(np.linalg.norm(to), 1e-6) * GAP
                    out_v.append(at)
        for f, t in zip(faces, tris):
            out_f.append([index[v] for v in t])
            out_uv.append(uv[tri_l[f]])
            out_n.append(corner_n[tri_l[f]])
            out_part.append(part)
        # Caps take one texel of the part's darkest common colour, away from any colour border.
        kinds, amounts = np.unique(face_colour[faces], return_counts=True)
        common = [k for k, a in zip(kinds, amounts) if a >= 0.08 * len(faces)] or [kinds[amounts.argmax()]]
        shade = min(common, key=lambda k: table[k].sum())
        sample = max((f for f in faces if face_colour[f] == shade), key=lambda f: (votes[f].max(), areas[f]))
        cap_uv = uv[tri_l[sample]].mean(0)
        for loop in loops:
            ring = np.array([out_v[index[v]] for v in loop])
            centre = ring.mean(0)
            reach = float(np.linalg.norm(ring - centre, axis=1).mean())
            if part == 0:
                apex = centre
            else:
                inward = crown_mid - middle
                inward[2] *= 0.6
                apex = centre + inward / max(np.linalg.norm(inward), 1e-6) * min(0.3 * reach, 0.5 * np.linalg.norm(inward))
            # A cap spans its rim in straight lines, which can rise above the curved leaves. Sink the rim's
            # copies there, away from the rim itself, until nothing shows.
            count = len(loop)
            depth = np.zeros(count)
            for _ in range(int(CAP_DEPTH / CAP_STEP) + 1):
                sunk = ring - vertex_n[loop] * depth[:, None]
                bad = [i for i in range(count) if cap_shows(surface, sunk[i], sunk[(i + 1) % count], apex)]
                if not bad:
                    break
                for i in {j % count for i in bad for j in (i, i + 1)}:
                    depth[i] = min(depth[i] + CAP_STEP, CAP_DEPTH)
            sunk = ring - vertex_n[loop] * depth[:, None]
            at_rim = []
            for i, v in enumerate(loop):
                if depth[i] == 0:
                    at_rim.append(index[v])
                else:
                    at_rim.append(len(out_v))
                    out_v.append(sunk[i])
            tip = len(out_v)
            out_v.append(apex)
            # One normal for the whole cap, or the fan shows as spikes.
            spokes = ring - apex
            facing = np.cross(spokes, np.roll(spokes, -1, 0)).sum(0)
            facing /= max(np.linalg.norm(facing), 1e-6)
            for i in range(count):
                j = (i + 1) % count
                if np.linalg.norm(np.cross(sunk[j] - sunk[i], apex - sunk[i])) < 1e-6:
                    continue
                if cap_shows(surface, sunk[i], sunk[j], apex):
                    dropped += 1                                 # a small gap inside beats a dark notch outside
                    continue
                out_f.append([at_rim[i], at_rim[j], tip])
                out_uv.append(np.repeat(cap_uv[None], 3, 0))
                out_n.append(np.repeat(facing[None], 3, 0))
                out_part.append(part)
                is_cap.append(len(out_f) - 1)
                caps += 1
        if part == 0:
            records.append((0, 0, 0, 0))
        else:
            own = np.array(out_v[first:]) * (1, -1, 1)          # Unreal's Y points the other way
            centre = np.round((own.min(0) + own.max(0)) / 2)
            radius = math.ceil(float(np.linalg.norm(own - centre, axis=1).max()) * RADIUS_MARGIN)
            if radius > RADIUS_LIMIT or abs(centre[2]) > CENTER_Z_LIMIT:
                raise SystemExit(f'{name}: pad {part} outside the encoding (radius {radius})')
            records.append((float(centre[0]), float(centre[1]), float(centre[2]), float(radius)))

    # What still shows goes. Removing one cap can uncover another, hence the rounds.
    for _ in range(10):
        gone = visible_caps(out_v, out_f, is_cap, height) if is_cap else set()
        if not gone:
            break
        dropped += len(gone)
        caps -= len(gone)
        kept = [i for i in range(len(out_f)) if i not in gone]
        moved = {old: new_index for new_index, old in enumerate(kept)}
        out_f, out_uv, out_n, out_part = ([values[i] for i in kept] for values in (out_f, out_uv, out_n, out_part))
        is_cap = [moved[i] for i in is_cap if i in moved]

    new = bpy.data.meshes.new(f'SM_{name}')
    new.from_pydata([tuple(v) for v in out_v], [], out_f)
    new.materials.append(material)
    corners = np.array(out_uv, np.float32).reshape(-1, 2)
    part_of = np.repeat(np.array(out_part), 3)
    rec = np.array(records)
    # FBX import turns V into 1 - V, so V is written the other way round.
    xy = np.stack([rec[part_of, 0], 1 - rec[part_of, 1]], 1)
    zr = np.stack([CENTER_Z_MARKER + rec[part_of, 2], 1 - (-RADIUS_MARKER - rec[part_of, 3])], 1)
    for layer, data in (('UVMap', corners), ('Spare', np.zeros_like(corners)), ('PadXY', xy), ('PadZRadius', zr)):
        new.uv_layers.new(name=layer).data.foreach_set('uv', data.astype(np.float32).ravel())
    new.polygons.foreach_set('use_smooth', [True] * len(new.polygons))
    new.normals_split_custom_set([tuple(v) for v in np.array(out_n).reshape(-1, 3)])
    marks = np.zeros(len(out_f), bool)
    marks[is_cap] = True
    new.attributes.new('cap', 'BOOLEAN', 'FACE').data.foreach_set('value', marks)      # for blender_check_tree_caps.py
    new.update()
    if len(new.polygons) != len(out_f):
        raise SystemExit(f'{name}: lost faces')
    obj.data = new
    new.name = f'SM_{name}'

    # ---- colours: a calmer, less neon version of the generator's
    if name not in BARE:
        for c in colours:
            kind = kind_of(c, name)
            sat, val = LEAF_TONE if kind != 'wood' else WOOD_TONE
            rgb = np.array([int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)])
            hue, s, v = colorsys.rgb_to_hsv(*rgb)
            if s < 0.4:                                          # birch bark and snow stay as they are
                continue
            hit = np.abs(px[:, :, :3] - rgb).max(-1) < 0.012
            px[hit, :3] = colorsys.hsv_to_rgb(hue, s * sat, v * val)
        image.pixels.foreach_set(px.ravel())
        image.update()
        image.pack()

    out_dir, check = os.path.join(out_root, 'Trees'), os.path.join(out_root, 'check')
    os.makedirs(out_dir, exist_ok=True)
    os.makedirs(check, exist_ok=True)
    image.filepath_raw = os.path.join(out_dir, f'T_{name}_BaseColor.png')
    image.file_format = 'PNG'
    image.save()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, f'SM_{name}.blend'))
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True); col.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=os.path.join(out_dir, f'SM_{name}.fbx'), use_selection=True, object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
        mesh_smooth_type='FACE', path_mode='COPY', embed_textures=True)
    report.update(triangles=len(out_f), cap_triangles=caps, source_triangles=nt,
                  pads=[dict(centre=r[:3], radius=r[3], triangles=int((np.array(out_part) == i + 1).sum()))
                        for i, r in enumerate(records[1:])], wood_triangles=int((np.array(out_part) == 0).sum()))
    with open(os.path.join(out_dir, f'SM_{name}.json'), 'w') as f:
        json.dump(report, f, indent=2)
    pictures(obj, col, name, np.array(out_part), records, check, height)
    log(f'{name}: {nt} -> {len(out_f)} triangles ({caps} caps, {dropped} left out), {len(pads)} pads, wood {report["wood_triangles"]}, '
        f'radius {[int(r[3]) for r in records[1:]]}')


def pictures(obj, col, name, part, records, out_dir, height):
    scn = bpy.context.scene
    col.hide_render = True
    scn.render.engine = 'BLENDER_WORKBENCH'
    shading = scn.display.shading
    shading.light, shading.show_specular_highlight, shading.show_backface_culling = 'STUDIO', False, True
    scn.view_settings.view_transform = 'Standard'
    scn.render.resolution_x = scn.render.resolution_y = 460
    target = Vector((0, 0, height * 0.5))
    view = Vector((0.8, -1, 0.75)).normalized()                  # near the game camera's tilt
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    scn.collection.objects.link(cam)
    scn.camera = cam
    cam.location = target + view * max(obj.dimensions) * 2.1
    cam.rotation_euler = (-view).to_track_quat('-Z', 'Y').to_euler()
    cam.data.clip_start, cam.data.clip_end = 1, height * 40

    def shoot(kind):
        scn.render.filepath = os.path.join(out_dir, f'{name}_{kind}.png')
        bpy.ops.render.render(write_still=True)

    shading.color_type = 'TEXTURE'
    shoot('1whole')
    rnd = random.Random(3)
    tints = [(0.35, 0.2, 0.1, 1)] + [(*colorsys.hsv_to_rgb((i * 0.381) % 1, rnd.uniform(.5, .9), rnd.uniform(.6, 1)), 1) for i in range(len(records))]
    layer = obj.data.color_attributes.new('Check', 'FLOAT_COLOR', 'CORNER')
    layer.data.foreach_set('color', np.array(tints)[np.repeat(part, 3)].ravel())
    obj.data.color_attributes.active_color = layer
    shading.color_type = 'VERTEX'
    shoot('2pads')
    if len(records) > 2:
        order = sorted(range(1, len(records)), key=lambda i: -Vector((records[i][0], -records[i][1], records[i][2])).dot(view))
        gone = set(order[:max(1, round(len(order) * 0.35))])
        import bmesh
        bm = bmesh.new(); bm.from_mesh(obj.data); bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if part[f.index] in gone], context='FACES')
        bm.to_mesh(obj.data); bm.free()
    shading.color_type = 'TEXTURE'
    shoot('3open')


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--') + 1:]
    for tree in args[2:]:
        split_tree(tree, os.path.abspath(args[0]), os.path.abspath(args[1]))
