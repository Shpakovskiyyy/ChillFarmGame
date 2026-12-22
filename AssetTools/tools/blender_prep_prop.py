"""Prop mode of blender_prep.py: a Hunyuan3D .glb -> a game-ready static mesh FBX for Unreal.

  blender -b -P tools/blender_prep.py -- prop <in.glb> <out_root> <Category> <Name> [options]

    --height M       target height in metres (default per category)
    --tris N         triangle budget (default per category)
    --colours K      flat colours in the texture (default per category)
    --texture PX     texture size (default 512)
    --fitted 1       keep the texture's own colours: no palette list and no snapping

Categories (AssetPipeline.md): Trees, Rocks, Bushes, Props, Structures. Each sets the defaults above, the palette the
texture snaps to (Docs/ConceptStyle.md in ChillFarmGame), the smoothing angle and the collision shape.

Steps: weld UV seams, drop tiny loose parts, merge close vertices, fill holes, decimate to the budget,
Z up with the front at -Y, origin at the centre of the base (the trunk's foot for trees), scaled to the
height in centimetres; the texture is smoothed, cut to K flat colours (snapped to the palette where close)
and shrunk; a UCX_ collision hull (trees: a box round the lower trunk; rocks: a convex hull; bushes and
props and structures: a box); shading smooth by angle. Writes <out_root>/<Category>/SM_<Name>.fbx, a .blend, previews and
SM_<Name>.json (triangles, size, colours).
"""
import json, math, os
import bpy, bmesh
import numpy as np
from mathutils import Vector

CATEGORIES = {
    # height and footprint in m (the footprint caps the widest side, so a bush stays about one tile;
    # 0 = no cap), triangle budget, flat colours, smoothing angle, collision shape
    'Trees':  dict(height=4.5, footprint=0.0, tris=4500, colours=6, smooth=60, collision='trunk'),
    'Rocks':  dict(height=1.2, footprint=1.8, tris=1000, colours=4, smooth=30, collision='hull'),
    'Bushes': dict(height=0.9, footprint=1.3, tris=2000, colours=5, smooth=60, collision='box'),
    'Props':  dict(height=0.8, footprint=1.0, tris=600,  colours=6, smooth=40, collision='box'),
    'Structures': dict(height=3.0, footprint=0.0, tris=5000, colours=8, smooth=35, collision='box'),
}

# sRGB, from ConceptStyle.md. A cluster within SNAP_DISTANCE of one of these takes its exact value.
PALETTE = {
    'Trees':  ['3C5435', '55613F', '787D5B', '82937E', '3E2B1B', '61422E', '74563A'],
    'Rocks':  ['A4AA94', 'DAC29C', 'CABC9F', 'ECE1CD', 'C09F83'],
    'Bushes': ['36462C', '4C5C38', '6E7850', '3E2B1B', '61422E', 'A29761', 'C3A677'],
    'Props':  ['3E2B1B', '61422E', '74563A', 'C37F48', 'D9BD9C', 'A4AA94', 'ECE1CD'],
    # the meadow village rows: timber, granite, roof, rust cloth, cream
    'Structures': ['4A3424', '83683C', 'B08A55', '677B84', '8E9088', 'B0AD9C', 'D1CFB1', 'A8492F', 'C0602C', 'EFE6CF'],
}
SNAP_DISTANCE = 40.0  # in 0..255 RGB units

# Categories whose texture uses only these colours: every texel takes the nearest one. No shadow tones,
# since the toon post-process shades; the generator's painted shading and the colours it invents for
# sides it never saw would otherwise survive as blotches. Other categories fit their own colours (k-means)
# and snap to PALETTE.
STRICT = {
    'Trees':  ['3C5435', '55613F', '787D5B', '3E2B1B', '61422E'],
    'Rocks':  ['CABC9F', 'DAC29C', 'ECE1CD'],
    'Bushes': ['36462C', '4C5C38', '6E7850', '61422E'],
}


def log(*parts):
    print('[prop]', *parts)


def parse(args):
    src, out_root, category, name = os.path.abspath(args[0]), os.path.abspath(args[1]), args[2], args[3]
    if category not in CATEGORIES:
        raise SystemExit(f'Unknown category {category}; use one of {", ".join(CATEGORIES)}')
    opts = dict(CATEGORIES[category], texture=512, fitted=0)
    keys = {'--height': ('height', float), '--footprint': ('footprint', float), '--tris': ('tris', int),
            '--colours': ('colours', int), '--texture': ('texture', int),
            '--fitted': ('fitted', int)}
    i = 4
    while i < len(args):
        key, cast = keys[args[i]]
        opts[key] = cast(args[i + 1])
        i += 2
    return src, out_root, category, name, opts


# ---------------------------------------------------------------- mesh clean-up

def import_single_mesh(src):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=src)
    scene = bpy.context.scene
    scene.unit_settings.scale_length = 0.01      # centimetres, as UE reads FBX numbers (see blender_prep.py)
    scene.unit_settings.length_unit = 'CENTIMETERS'
    meshes = [o for o in scene.objects if o.type == 'MESH']
    obj = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.select_all(action='DESELECT')
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.join()
    for o in list(scene.objects):
        if o is not obj:
            bpy.data.objects.remove(o, do_unlink=True)
    obj.parent = None
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return obj


def triangle_count(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def clean(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    size = max(max(v.co[i] for v in bm.verts) - min(v.co[i] for v in bm.verts) for i in range(3))

    # glTF splits vertices along UV seams; weld them (UVs live on face corners and survive).
    before = len(bm.verts)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    welded = before - len(bm.verts)

    # Loose parts: keep every island with at least 0.5% of the faces (leaf pads may be islands of their own).
    bm.faces.ensure_lookup_table()
    seen, islands = set(), []
    for start in bm.faces:
        if start.index in seen:
            continue
        stack, island = [start], []
        seen.add(start.index)
        while stack:
            f = stack.pop()
            island.append(f)
            for e in f.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        stack.append(g)
        islands.append(island)
    total = len(bm.faces)
    small = [f for island in islands if len(island) < total * 0.005 for f in island]
    if small:
        bmesh.ops.delete(bm, geom=small, context='FACES')

    # Close vertices (0.05% of the size), then holes up to 64 sides.
    before = len(bm.verts)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=size * 0.0005)
    merged = before - len(bm.verts)
    boundary = [e for e in bm.edges if e.is_boundary]
    filled = bmesh.ops.holes_fill(bm, edges=boundary, sides=64)['faces'] if boundary else []
    bmesh.ops.triangulate(bm, faces=filled)
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    log(f'clean: welded {welded} seam verts, removed {len(islands) - sum(1 for i in islands if len(i) >= total * 0.005)} '
        f'of {len(islands)} islands ({len(small)} faces), merged {merged} verts, filled {len(filled)} hole faces')


def decimate(obj, budget):
    """Collapse decimation, repeated: it keeps UV seams and so can stop short of the ratio asked for."""
    start = triangle_count(obj)
    for _ in range(4):
        tris = triangle_count(obj)
        if tris <= budget:
            break
        mod = obj.modifiers.new('Decimate', 'DECIMATE')
        mod.decimate_type = 'COLLAPSE'
        mod.ratio = budget / tris * 0.98
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)
    log(f'decimate: {start} -> {triangle_count(obj)} triangles (budget {budget})')


def place(obj, category, height_cm, footprint_cm):
    """Front -Y and Z up (glTF import already does both), base on Z = 0, origin at the centre of the base,
    uniformly scaled to the height, or smaller when the widest side would pass the footprint."""
    verts = np.empty(len(obj.data.vertices) * 3, np.float32)
    obj.data.vertices.foreach_get('co', verts)
    verts = verts.reshape(-1, 3)
    lo, hi = verts.min(0), verts.max(0)
    scale = height_cm / max(hi[2] - lo[2], 1e-6)
    if footprint_cm > 0:
        scale = min(scale, footprint_cm / max(hi[0] - lo[0], hi[1] - lo[1], 1e-6))
    if category == 'Trees':
        # The trunk's foot: the vertices in the lowest 5%, not the middle of the crown.
        foot = verts[verts[:, 2] < lo[2] + (hi[2] - lo[2]) * 0.05]
        centre_xy = foot[:, :2].mean(0)
    else:
        centre_xy = (lo[:2] + hi[:2]) / 2
    verts[:, :2] -= centre_xy
    verts[:, 2] -= lo[2]
    verts *= scale
    obj.data.vertices.foreach_set('co', verts.ravel())
    obj.data.update()
    size = verts.max(0) - verts.min(0)
    log(f'place: scaled x{scale:.1f}, size {size[0]:.0f} x {size[1]:.0f} x {size[2]:.0f} cm')
    return size


# ---------------------------------------------------------------- texture

def find_base_texture(obj):
    for slot in obj.material_slots:
        mat = slot.material
        if not mat or not mat.use_nodes:
            continue
        for node in mat.node_tree.nodes:
            if node.type == 'TEX_IMAGE' and node.image:
                return mat, node.image
    return None, None


def box_blur(img, radius):
    """Separable box blur with cumulative sums; img is H x W x C."""
    out = img
    for axis in (0, 1):
        pad = [(0, 0)] * 3
        pad[axis] = (radius + 1, radius)
        c = np.cumsum(np.pad(out, pad, mode='edge'), axis=axis)
        n = out.shape[axis]
        hi = np.take(c, np.arange(2 * radius + 1, 2 * radius + 1 + n), axis=axis)
        lo = np.take(c, np.arange(0, n), axis=axis)
        out = (hi - lo) / (2 * radius + 1)
    return out


def kmeans(samples, k, iterations=12, seed=1):
    rng = np.random.default_rng(seed)
    # k-means++ start, so a small but distinct colour (the trunk) gets its own cluster.
    centres = [samples[rng.integers(len(samples))]]
    for _ in range(1, k):
        d = np.min(((samples[:, None, :] - np.array(centres)[None]) ** 2).sum(-1), axis=1)
        centres.append(samples[rng.choice(len(samples), p=d / d.sum())])
    centres = np.array(centres)
    for _ in range(iterations):
        labels = np.argmin(((samples[:, None, :] - centres[None]) ** 2).sum(-1), axis=1)
        for j in range(k):
            members = samples[labels == j]
            if len(members):
                centres[j] = members.mean(0)
    return centres


def flatten_texture(mat, image, category, colours, size, fitted):
    if image.size[0] != size:
        image.scale(size, size)
    w, h = image.size
    px = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(px)
    px = px.reshape(h, w, 4)
    rgb = px[:, :, :3] * 255.0

    smooth = box_blur(rgb, 3)
    flat = smooth.reshape(-1, 3)
    if category in STRICT and not fitted:
        names = STRICT[category]
        centres = np.array([[int(c[i:i + 2], 16) for i in (0, 2, 4)] for c in names], np.float32)
        labels = np.argmin(((flat[:, None, :] - centres[None]) ** 2).sum(-1), axis=1).reshape(h, w)
        return finish_texture(mat, image, px, centres, names, labels, len(names), 'palette only')

    # Fit on a sample of the painted pixels only (the generator leaves unused texture space near black).
    flat = smooth.reshape(-1, 3)
    used = flat[flat.sum(1) > 30]
    rng = np.random.default_rng(1)
    sample = used[rng.choice(len(used), min(len(used), 20000), replace=False)]
    centres = kmeans(sample, colours)

    # Snap clusters to the palette, closest pairs first, each palette colour at most once, so distinct
    # tones (lit top, shaded side) stay distinct instead of folding into one colour.
    palette = np.array([[int(c[i:i + 2], 16) for i in (0, 2, 4)] for c in PALETTE[category]], np.float32)
    distances = np.sqrt(((centres[:, None, :] - palette[None]) ** 2).sum(-1))
    names = ['%02X%02X%02X (kept)' % tuple(int(v) for v in c) for c in centres]
    taken_c, taken_p = set(), set()
    for flat_index in np.argsort(distances, axis=None):
        j, p = divmod(int(flat_index), len(palette))
        if fitted or distances[j, p] >= SNAP_DISTANCE:
            break
        if j in taken_c or p in taken_p:
            continue
        taken_c.add(j)
        taken_p.add(p)
        centres[j] = palette[p]
        names[j] = PALETTE[category][p]

    labels = np.argmin(((flat[:, None, :] - centres[None]) ** 2).sum(-1), axis=1).reshape(h, w)
    return finish_texture(mat, image, px, centres, names, labels, colours, 'fitted')


def finish_texture(mat, image, px, centres, names, labels, count, how):
    h, w = labels.shape
    # Majority filter: each texel takes the most common colour around it, which removes small blotches.
    for _ in range(2):
        one_hot = (labels[:, :, None] == np.arange(count)[None, None]).astype(np.float32)
        labels = np.argmax(box_blur(one_hot, 2), axis=2)
    px[:, :, :3] = centres[labels] / 255.0
    image.pixels.foreach_set(px.ravel())
    image.update()
    image.name = f'T_{mat.name[2:] if mat.name.startswith("M_") else mat.name}_BaseColor'
    image.pack()
    used = sorted(set(names[j] for j in np.unique(labels)))
    log(f'texture: {w} x {h}, {how}, {len(used)} colours: {", ".join(used)}')
    return used


# ---------------------------------------------------------------- collision, shading, export

def make_box(name, lo, hi):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector(((lo[i] + hi[i]) / 2 + v.co[i] * (hi[i] - lo[i]) for i in range(3)))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def make_collision(obj, kind, name):
    verts = np.empty(len(obj.data.vertices) * 3, np.float32)
    obj.data.vertices.foreach_get('co', verts)
    verts = verts.reshape(-1, 3)
    lo, hi = verts.min(0), verts.max(0)
    ucx = f'UCX_SM_{name}_00'
    if kind == 'trunk':
        # The character walks under the crown: only the trunk below 30% of the height collides.
        trunk = verts[verts[:, 2] < hi[2] * 0.3]
        tlo, thi = trunk.min(0), trunk.max(0)
        tlo[2], thi[2] = 0.0, hi[2] * 0.3
        col = make_box(ucx, tlo, thi)
    elif kind == 'hull':
        mesh = bpy.data.meshes.new(ucx)
        bm = bmesh.new()
        step = max(1, len(verts) // 400)
        for co in verts[::step]:
            bm.verts.new(co)
        result = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=[v for v in result['geom_interior']], context='VERTS')
        bm.to_mesh(mesh)
        bm.free()
        col = bpy.data.objects.new(ucx, mesh)
        bpy.context.scene.collection.objects.link(col)
        # UE caps a convex element's vertices; keep it small.
        mod = col.modifiers.new('Decimate', 'DECIMATE')
        mod.ratio = min(1.0, 60 / max(1, sum(len(p.vertices) - 2 for p in mesh.polygons)))
        bpy.context.view_layer.objects.active = col
        bpy.ops.object.modifier_apply(modifier=mod.name)
    else:
        col = make_box(ucx, lo, hi)
    col.display_type = 'WIRE'
    log(f'collision: {kind}, {len(col.data.vertices)} verts')
    return col


def shade(obj, angle):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.shade_auto_smooth(angle=math.radians(angle))
    # Bake the smoothing in, so the FBX carries it without a modifier.
    for mod in list(obj.modifiers):
        bpy.ops.object.modifier_apply(modifier=mod.name)


def previews(obj, out_dir, name, height_cm):
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_WORKBENCH'
    scn.display.shading.light = 'STUDIO'
    scn.display.shading.color_type = 'TEXTURE'
    scn.display.shading.show_specular_highlight = False
    scn.render.resolution_x = scn.render.resolution_y = 512
    scn.world = bpy.data.worlds.new('W')
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    scn.collection.objects.link(cam)
    scn.camera = cam
    target = bpy.data.objects.new('Target', None)
    scn.collection.objects.link(target)
    target.location = (0, 0, height_cm * 0.5)
    cam.constraints.new('TRACK_TO').target = target
    cam.data.lens = 50
    cam.data.clip_start, cam.data.clip_end = height_cm * 0.01, height_cm * 30
    reach = max(obj.dimensions) * 2.2
    for view, d in (('front', (0, -1, 0.15)), ('threequarter', (0.8, -1, 0.5)), ('side', (1, 0, 0.15))):
        cam.location = Vector(d).normalized() * reach + target.location
        scn.render.filepath = os.path.join(out_dir, f'preview_SM_{name}_{view}.png')
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)
    bpy.data.objects.remove(target, do_unlink=True)


def run(args):
    src, out_root, category, name, opts = parse(args)
    out_dir = os.path.join(out_root, category)
    os.makedirs(out_dir, exist_ok=True)
    log(f'{name} ({category}) from {src}: {opts}')

    obj = import_single_mesh(src)
    raw_tris = triangle_count(obj)
    clean(obj)
    decimate(obj, opts['tris'])
    size = place(obj, category, opts['height'] * 100.0, opts['footprint'] * 100.0)

    obj.name = obj.data.name = f'SM_{name}'
    mat, image = find_base_texture(obj)
    colours = []
    if mat:
        mat.name = f'M_{name}'
        colours = flatten_texture(mat, image, category, opts['colours'], opts['texture'], opts['fitted'])
    else:
        log('texture: none found')

    shade(obj, opts['smooth'])
    col = make_collision(obj, opts['collision'], name)

    bpy.ops.file.pack_all()
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, f'SM_{name}.blend'))
    col.hide_render = True
    previews(obj, out_dir, name, size[2])

    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    col.select_set(True)
    fbx = os.path.join(out_dir, f'SM_{name}.fbx')
    bpy.ops.export_scene.fbx(
        filepath=fbx, use_selection=True, object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
        mesh_smooth_type='FACE', path_mode='COPY', embed_textures=True)

    report = dict(name=f'SM_{name}', category=category, source=src, raw_triangles=raw_tris,
                  triangles=triangle_count(obj), size_cm=[round(float(v), 1) for v in size],
                  colours=colours, collision=opts['collision'], options=opts)
    with open(os.path.join(out_dir, f'SM_{name}.json'), 'w') as f:
        json.dump(report, f, indent=2)
    log(f'exported {fbx}: {report["triangles"]} triangles')
