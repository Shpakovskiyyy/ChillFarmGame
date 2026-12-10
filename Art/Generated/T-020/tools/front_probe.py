"""Ray-cast a mesh from +Z (front) or other axis and save depth + color images with a coordinate grid,
to locate parts (e.g. a backpack flap) in mesh coordinates.
Usage: python front_probe.py <mesh.glb> <out_prefix> [res] [view: front|right]"""
import sys
import numpy as np
import trimesh
from PIL import Image, ImageDraw

path, out = sys.argv[1], sys.argv[2]
res = int(sys.argv[3]) if len(sys.argv) > 3 else 256
view = sys.argv[4] if len(sys.argv) > 4 else 'front'
m = trimesh.load(path, force='mesh')
lo, hi = m.bounds
# image axes: u = horizontal, v = vertical (Y). Ray direction into the mesh.
if view == 'front':   # camera at +Z looking -Z, u = X
    ua, da, sign = 0, 2, -1
else:                 # 'right': camera at +X looking -X, u = -Z (front on the right)
    ua, da, sign = 2, 0, -1
us = np.linspace(lo[ua], hi[ua], res)
vs = np.linspace(hi[1], lo[1], res)
U, V = np.meshgrid(us, vs)
orig = np.zeros((res * res, 3))
orig[:, ua] = U.ravel(); orig[:, 1] = V.ravel(); orig[:, da] = hi[da] + 1.0
d = np.zeros(3); d[da] = sign
locs, idx_ray, idx_tri = m.ray.intersects_location(orig, np.tile(d, (len(orig), 1)), multiple_hits=False)

depth = np.full(res * res, np.nan)
depth[idx_ray] = locs[:, da]
color = np.full((res * res, 3), 40, np.uint8)
uv = m.visual.uv if hasattr(m.visual, 'uv') else None
tex = m.visual.material.baseColorTexture if uv is not None else None
if tex is not None:
    bary = trimesh.triangles.points_to_barycentric(m.triangles[idx_tri], locs)
    tuv = (uv[m.faces[idx_tri]] * bary[:, :, None]).sum(1)
    t = np.asarray(tex.convert('RGB'))
    px = np.clip((tuv[:, 0] * (t.shape[1] - 1)).astype(int), 0, t.shape[1] - 1)
    py = np.clip(((1 - tuv[:, 1]) * (t.shape[0] - 1)).astype(int), 0, t.shape[0] - 1)
    color[idx_ray] = t[py, px]

dimg = depth.reshape(res, res)
dn = (dimg - np.nanmin(dimg)) / (np.nanmax(dimg) - np.nanmin(dimg))
dimg8 = np.where(np.isnan(dn), 0, 40 + dn * 215).astype(np.uint8)
for name, arr in (('depth', np.stack([dimg8] * 3, -1)), ('color', color.reshape(res, res, 3))):
    im = Image.fromarray(arr).resize((res * 3, res * 3), Image.NEAREST)
    dr = ImageDraw.Draw(im)
    for y in np.arange(np.ceil(lo[1] * 10) / 10, hi[1], 0.1):
        py = (hi[1] - y) / (hi[1] - lo[1]) * res * 3
        dr.line([(0, py), (res * 3, py)], fill=(255, 0, 0) if abs(y * 10 % 5) < 1e-6 else (120, 0, 0), width=1)
        dr.text((2, py + 1), f'{y:.1f}', fill=(255, 80, 80))
    for x in np.arange(np.ceil(lo[ua] * 10) / 10, hi[ua], 0.1):
        px = (x - lo[ua]) / (hi[ua] - lo[ua]) * res * 3
        dr.line([(px, 0), (px, res * 3)], fill=(0, 200, 255) if abs(x * 10 % 5) < 1e-6 else (0, 70, 110), width=1)
        dr.text((px + 2, 2), f'{x:.1f}', fill=(80, 200, 255))
    im.save(f'{out}_{view}_{name}.png')
print('saved', f'{out}_{view}_depth.png', f'{out}_{view}_color.png')
