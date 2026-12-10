"""Shared helpers for the procedural Blender assets (ChillFarmGame Docs/BlenderAssetList.md).

Each family script (GrassTuft.py, PineUmbrella.py, ...) builds its variants into a `Geo` (vertices with a sway
weight and a phase, faces with a palette colour) and hands it to `export()`, which writes the same layout as
tools/blender_prep_prop.py, so tools/ue_import_props.py imports them unchanged:

  outputs/ue/props/<Category>/SM_<Name>.fbx   mesh + UCX_ hull + embedded T_<Name>_BaseColor
                              SM_<Name>.json  triangles, size, colours, seed
                              SM_<Name>.blend, preview_SM_<Name>_{front,threequarter,side}.png

Colours: every face takes one flat palette colour (Docs/ConceptStyle.md). They go into a 64 x 64 palette texture
(8 x 8 cells of 8 px) and each face's UVs point at the centre of its cell, so M_ToonProp's BaseColor texture works.
Vertex colour (linear): R = sway weight 0..1 (0 at the base), G = phase 0..1 (one value per blade or clump, so
the wind does not move everything in step), B = 0, A = 1.

Units: centimetres (1 tile = 100 cm). Origin at the centre of the base, Z up, front at -Y.

Run a family:  W:/Dev/Blender/blender.exe -b -P blender_assets/<Family>.py -- [variant names...]
"""
import json, math, os, random, sys
import bpy, bmesh
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_ROOT = os.path.join(ROOT, 'outputs', 'ue', 'props')
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from blender_prep_prop import make_collision, previews  # noqa: E402

GRID, CELL = 8, 8           # palette texture: GRID x GRID cells of CELL px
TEX = GRID * CELL


def log(*parts):
    print('[asset]', *parts, flush=True)


def variant_args():
    """Variant names given after '--' (none = all)."""
    return sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


# ---------------------------------------------------------------- geometry

class Geo:
    """Vertices (cm) with sway and phase; faces with a hex colour. `phase` is the value new vertices get."""

    def __init__(self):
        self.verts, self.sway, self.phases, self.faces = [], [], [], []
        self.phase = 0.0

    def v(self, co, sway=0.0):
        self.verts.append(Vector(co))
        self.sway.append(max(0.0, min(1.0, sway)))
        self.phases.append(self.phase)
        return len(self.verts) - 1

    def f(self, idx, colour):
        self.faces.append((tuple(idx), colour))

    def normal(self, idx):
        pts = [self.verts[i] for i in idx]
        n = Vector((0, 0, 0))
        for a, b in zip(pts, pts[1:] + pts[:1]):   # Newell's method, fine for non-planar quads
            n.x += (a.y - b.y) * (a.z + b.z)
            n.y += (a.z - b.z) * (a.x + b.x)
            n.z += (a.x - b.x) * (a.y + b.y)
        return n.normalized() if n.length > 1e-9 else Vector((0, 0, 1))

    def fc(self, idx, colour_fn):
        """Face whose colour depends on its normal."""
        self.f(idx, colour_fn(self.normal(idx)))


def star(n_spikes, r_out, r_in, rng, jitter=0.15, rot=0.0):
    """Closed star outline in XY, 2 * n_spikes points, alternating tip and notch."""
    pts = []
    for i in range(n_spikes * 2):
        a = rot + math.pi * i / n_spikes + rng.uniform(-0.25, 0.25) * math.pi / n_spikes
        r = (r_out if i % 2 == 0 else r_in) * (1 + rng.uniform(-jitter, jitter))
        pts.append((math.cos(a) * r, math.sin(a) * r))
    return pts


def organic_shape(n_spikes, rng, rot=0.0):
    """A shared, irregular outline for foliage: uneven spike spacing and lengths, some notches shallow so two
    spikes merge into a broad lobe, a lumpy low-frequency outline and a slight oval. Rings made from the
    same shape (organic_ring) line up point for point, so add_rings can bridge them."""
    m = n_spikes * 2
    step = math.pi / n_spikes
    angles = [rot + step * i + rng.uniform(-0.4, 0.4) * step for i in range(m)]
    p1, p2 = rng.uniform(0, math.tau), rng.uniform(0, math.tau)
    l1, l2 = rng.uniform(0.06, 0.16), rng.uniform(0.04, 0.1)
    lump = [1 + l1 * math.sin(2 * a + p1) + l2 * math.sin(3 * a + p2) for a in angles]
    length = []
    for i in range(m):
        if i % 2 == 0:
            length.append(rng.uniform(0.75, 1.15))                    # tip
        else:
            merged = rng.random() < 0.25
            length.append(rng.uniform(0.86, 0.95) if merged else rng.uniform(0.55, 0.8))   # notch
    return dict(angles=angles, lump=lump, length=length, oval=rng.uniform(0.85, 1.15))


def organic_ring(shape, radius, notch, z, z_jitter, rng, twist=0.0):
    """One ring of an organic_shape: notch (0..1) is how deep the notches cut on this ring (inner and top
    rings flatter); z_jitter lifts and drops points so the edge does not lie in one plane."""
    pts = []
    for i, (a, lp, ln) in enumerate(zip(shape['angles'], shape['lump'], shape['length'])):
        if i % 2 == 0:      # tip: its own length, evened out a little on the flatter rings
            k = 1 + (ln - 1) * max(notch, 0.5)
        else:               # notch: as deep as this ring allows
            k = 1 - (1 - ln) * notch
        r = radius * lp * k * rng.uniform(0.95, 1.05)
        a += twist
        pts.append((math.cos(a) * r * shape['oval'], math.sin(a) * r / shape['oval'],
                    z + rng.uniform(-z_jitter, z_jitter)))
    return pts


def add_rings(g, rings, colours, mat, sway_fn, bottom=True, cap=None):
    """Stack of closed rings (each a list of local (x, y, z), same length), bridged by quads.
    colours[k] colours the band between ring k and k + 1; `bottom` closes the first ring with a fan
    (normal down, colour colours[0]); `cap` = (local point, colour) closes the last ring with a fan."""
    ids = []
    for ring in rings:
        row = []
        for p in ring:
            w = mat @ Vector(p)
            row.append(g.v(w, sway_fn(w)))
        ids.append(row)
    n = len(rings[0])
    for k in range(len(rings) - 1):
        a, b = ids[k], ids[k + 1]
        for i in range(n):
            j = (i + 1) % n
            g.f((a[i], a[j], b[j], b[i]), colours[k])
    if bottom:
        c0 = sum((Vector(p) for p in rings[0]), Vector()) / n
        w = mat @ c0
        c = g.v(w, sway_fn(w))
        for i in range(n):
            g.f((c, ids[0][(i + 1) % n], ids[0][i]), colours[0])
    if cap:
        w = mat @ Vector(cap[0])
        c = g.v(w, sway_fn(w))
        last = ids[-1]
        for i in range(n):
            g.f((last[i], last[(i + 1) % n], c), cap[1])


def puff(g, rng, centre, r, h, up, colours, sway_fn, organic=False):
    """Spiky foliage clump: four star rings stacked into a puff, closed below and capped above.
    colours = (bottom band, middle band, top band and cap). Returns the world points of the widest ring
    (spike tips and notches), where berries or flowers can sit. organic: an irregular outline (organic_shape)
    instead of an even star, for tree crowns."""
    mat = frame_matrix(centre, up, rng.uniform(0, math.tau))
    if organic:
        n = rng.randint(5, 8)
        shape = organic_shape(n, rng, rng.uniform(0, 1))
        tw = 0.3 * math.pi / n
        zj = h * 0.05
        rings = [organic_ring(shape, r * 0.8, 0.5, 0.0, zj * 0.5, rng),
                 organic_ring(shape, r, 1.0, h * 0.42, zj, rng, tw),
                 organic_ring(shape, r * 0.86, 0.8, h * 0.62, zj, rng),
                 organic_ring(shape, r * 0.58, 0.6, h * 0.82, zj, rng, tw)]
        g.phase = rng.random()
        add_rings(g, rings, list(colours), mat, sway_fn, bottom=True,
                  cap=((rng.uniform(-0.2, 0.2) * r, rng.uniform(-0.2, 0.2) * r, h * rng.uniform(0.88, 1.08)),
                       colours[2]))
        return [mat @ Vector(q) for q in rings[1]]
    n = rng.randint(6, 8)
    rot = rng.uniform(0, 1)
    rings = [
        [(x, y, 0.0) for x, y in star(n, r * 0.8, r * 0.62, rng, 0.1, rot)],
        [(x, y, h * 0.42) for x, y in star(n, r, r * 0.66, rng, 0.15, rot + 0.5 * math.pi / n)],
        [(x, y, h * 0.62) for x, y in star(n, r * 0.88, r * 0.64, rng, 0.15, rot)],
        [(x, y, h * 0.82) for x, y in star(n, r * 0.6, r * 0.42, rng, 0.15, rot + 0.5 * math.pi / n)],
    ]
    g.phase = rng.random()
    add_rings(g, rings, list(colours), mat, sway_fn, bottom=True,
              cap=((rng.uniform(-0.1, 0.1) * r, rng.uniform(-0.1, 0.1) * r, h), colours[2]))
    return [mat @ Vector(q) for q in rings[1]]


def frames(path):
    """Parallel-transport frames (tangent, normal, binormal) along a polyline."""
    tangents = []
    for i in range(len(path)):
        a = path[max(0, i - 1)]
        b = path[min(len(path) - 1, i + 1)]
        tangents.append((b - a).normalized())
    up = Vector((1, 0, 0)) if abs(tangents[0].z) > 0.9 else Vector((0, 0, 1))
    n = tangents[0].cross(up).normalized()
    out = []
    for i, t in enumerate(tangents):
        if i:
            axis = tangents[i - 1].cross(t)
            if axis.length > 1e-6:
                ang = tangents[i - 1].angle(t)
                n = (Matrix.Rotation(ang, 3, axis.normalized()) @ n).normalized()
        out.append((t, n, t.cross(n).normalized()))
    return out


def add_tube(g, path, radii, sides, colour_fn, sway_fn, cap=True, twist=0.0):
    """Tube along a polyline of Vectors; open at the start (it sits in the ground or a parent branch),
    closed with a point at the end when `cap`. colour_fn takes the face normal."""
    rows = []
    for (p, r, (t, n, b)) in zip(path, radii, frames(path)):
        row = []
        for s in range(sides):
            a = twist + 2 * math.pi * s / sides
            w = p + (n * math.cos(a) + b * math.sin(a)) * r
            row.append(g.v(w, sway_fn(w)))
        rows.append(row)
    for k in range(len(rows) - 1):
        for s in range(sides):
            j = (s + 1) % sides
            g.fc((rows[k][s], rows[k][j], rows[k + 1][j], rows[k + 1][s]), colour_fn)
    if cap:
        tip = path[-1] + (path[-1] - path[-2]).normalized() * radii[-1] * 0.6
        c = g.v(tip, sway_fn(tip))
        for s in range(sides):
            g.fc((rows[-1][s], rows[-1][(s + 1) % sides], c), colour_fn)


def bezier(p0, p1, p2, steps):
    return [p0 * (1 - t) ** 2 + p1 * 2 * t * (1 - t) + p2 * t * t for t in (i / steps for i in range(steps + 1))]


def frame_matrix(origin, up, yaw=0.0):
    """Local-to-world: local Z -> `up`, then a yaw about it."""
    up = Vector(up).normalized()
    rot = Vector((0, 0, 1)).rotation_difference(up).to_matrix().to_4x4()
    return Matrix.Translation(origin) @ rot @ Matrix.Rotation(yaw, 4, 'Z')


# ---------------------------------------------------------------- build and export

def hex_rgb(h):
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.scale_length = 0.01       # centimetres, as UE reads FBX numbers (see blender_prep.py)
    scene.unit_settings.length_unit = 'CENTIMETERS'


def palette_image(name, colours, out_dir):
    if len(colours) > GRID * GRID:
        raise SystemExit(f'{name}: {len(colours)} colours, the palette texture holds {GRID * GRID}')
    img = bpy.data.images.new(f'T_{name}_BaseColor', TEX, TEX, alpha=False)
    px = [0.0] * (TEX * TEX * 4)
    for k, c in enumerate(colours):
        r, gr, b = hex_rgb(c)          # sRGB values: the image is sRGB, so store them as they are
        cx, cy = k % GRID, k // GRID
        for y in range(cy * CELL, cy * CELL + CELL):
            for x in range(cx * CELL, cx * CELL + CELL):
                i = (y * TEX + x) * 4
                px[i:i + 4] = (r, gr, b, 1.0)
    img.pixels[:] = px
    img.filepath_raw = os.path.join(out_dir, f'T_{name}_BaseColor.png')
    img.file_format = 'PNG'
    img.save()
    img.pack()
    return img


def build_object(g, name, out_dir, smooth_deg):
    colours = sorted(set(c for _, c in g.faces))
    cell = {c: k for k, c in enumerate(colours)}
    mesh = bpy.data.meshes.new(f'SM_{name}')
    mesh.from_pydata([tuple(v) for v in g.verts], [], [f[0] for f in g.faces])

    uv = mesh.uv_layers.new(name='UVMap')
    for poly, (_, c) in zip(mesh.polygons, g.faces):
        k = cell[c]
        # Blender's pixel rows and UV v both start at the bottom, so cell row k // GRID is v as it is.
        u, v = ((k % GRID) + 0.5) / GRID, ((k // GRID) + 0.5) / GRID
        for li in poly.loop_indices:
            uv.data[li].uv = (u, v)

    col = mesh.color_attributes.new('Wind', 'FLOAT_COLOR', 'POINT')
    for i, (s, ph) in enumerate(zip(g.sway, g.phases)):
        col.data[i].color = (s, ph, 0.0, 1.0)
    mesh.color_attributes.active_color = col
    mesh.color_attributes.render_color_index = 0

    mesh.validate(clean_customdata=False)
    obj = bpy.data.objects.new(f'SM_{name}', mesh)
    bpy.context.scene.collection.objects.link(obj)

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method='BEAUTY', ngon_method='BEAUTY')
    bm.to_mesh(mesh)
    bm.free()
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=math.radians(smooth_deg))

    mat = bpy.data.materials.new(f'M_{name}')
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    bsdf = next(n for n in nodes if n.type == 'BSDF_PRINCIPLED')
    tex = nodes.new('ShaderNodeTexImage')
    tex.image = palette_image(name, colours, out_dir)
    tex.interpolation = 'Closest'
    mat.node_tree.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 1.0
    mesh.materials.append(mat)
    return obj, colours


def export(g, name, category, collision, seed, smooth_deg=40, extra=None):
    """collision: 'trunk', 'hull', 'box' or None. Returns the report dict."""
    out_dir = os.path.join(OUT_ROOT, category)
    os.makedirs(out_dir, exist_ok=True)
    reset_scene()
    obj, colours = build_object(g, name, out_dir, smooth_deg)
    tris = len(obj.data.polygons)
    lo = [min(v.co[i] for v in obj.data.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in obj.data.vertices) for i in range(3)]
    size = [hi[i] - lo[i] for i in range(3)]

    col = make_collision(obj, collision, name) if collision else None
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, f'SM_{name}.blend'))
    if col:
        col.hide_render = True
    previews(obj, out_dir, name, size[2])

    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    if col:
        col.select_set(True)
    fbx = os.path.join(out_dir, f'SM_{name}.fbx')
    bpy.ops.export_scene.fbx(
        filepath=fbx, use_selection=True, object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE', global_scale=1.0, axis_forward='-Z', axis_up='Y',
        mesh_smooth_type='FACE', path_mode='COPY', embed_textures=True, colors_type='LINEAR')

    report = dict(name=f'SM_{name}', category=category, source='procedural: blender_assets/' +
                  os.path.basename(sys.argv[sys.argv.index('-P') + 1]), seed=seed, triangles=tris,
                  size_cm=[round(s, 1) for s in size], colours=colours,
                  collision=collision or 'none', vertex_colour='R sway, G phase (linear)')
    if extra:
        report.update(extra)
    with open(os.path.join(out_dir, f'SM_{name}.json'), 'w') as f:
        json.dump(report, f, indent=2)
    log(f'{name}: {tris} triangles, {size[0]:.0f} x {size[1]:.0f} x {size[2]:.0f} cm, {len(colours)} colours')
    return report


def run(variants, build, scale=1.0):
    """variants: {name: params with 'seed'}; build(params, rng) -> (Geo, category, collision, smooth_deg).
    scale: a uniform scale on the finished geometry (from the base), so a family can be resized for the game
    camera without touching the proportions the build tuned."""
    wanted = variant_args() or list(variants)
    for name in wanted:
        params = variants[name]
        rng = random.Random(params['seed'])
        g, category, collision, smooth = build(params, rng)
        if scale != 1.0:
            g.verts = [v * scale for v in g.verts]
        export(g, name, category, collision, params['seed'], smooth)
