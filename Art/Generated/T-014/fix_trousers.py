"""Repaint the carpenter's side seams and render an orthographic comparison."""

import json
from pathlib import Path
import struct
import sys
import zlib

import bpy
import numpy as np


SOURCE = Path("W:/Dev/Hunyuan3D-2/outputs/char_carpenter_nohat_textured.glb")
FIXED_NAME = "char_carpenter_nohat_fixed.glb"
TEXTURE_NAME = "carpenter_basecolor.png"


class Carpenter:
    """Read the source's single GLB primitive and embedded base color."""

    def __init__(self, path):
        blob = path.read_bytes()
        magic, version, length, size, kind = struct.unpack_from("<4sIII4s", blob)
        assert (magic, version, length, kind) == (b"glTF", 2, len(blob), b"JSON")
        self.document = json.loads(blob[20:20 + size])
        bin_length, kind = struct.unpack_from("<I4s", blob, 20 + size)
        assert kind == b"BIN\0" and bin_length == len(blob) - (28 + size)
        self.binary = blob[28 + size:]
        primitive, = self.document["meshes"][0]["primitives"]
        attributes = primitive["attributes"]
        self.indices = self.accessor(primitive["indices"], "<u4", 3)
        self.positions = self.accessor(attributes["POSITION"], "<f4", 3)
        self.uv = self.accessor(attributes["TEXCOORD_0"], "<f4", 2)
        # glTF Y-up to Blender Z-up. The carpenter faces -Y in Blender.
        self.xyz = self.positions[:, [0, 2, 1]].copy()
        self.xyz[:, 1] *= -1
        image, = self.document["images"]
        self.image_view = image["bufferView"]
        assert image["mimeType"] == "image/png"
        self.image_bytes = self.view(self.image_view)

    def view(self, index):
        view = self.document["bufferViews"][index]
        start = view.get("byteOffset", 0)
        return self.binary[start:start + view["byteLength"]]

    def accessor(self, index, dtype, columns):
        accessor = self.document["accessors"][index]
        view = self.document["bufferViews"][accessor["bufferView"]]
        assert "byteStride" not in view
        data = np.frombuffer(
            self.view(accessor["bufferView"]), dtype=dtype,
            offset=accessor.get("byteOffset", 0),
        )
        return data.reshape(-1, columns)

    def write_fixed(self, path, png):
        document = json.loads(json.dumps(self.document))
        views = document["bufferViews"]
        original = views[self.image_view]
        start = original["byteOffset"]
        end = start + original["byteLength"]
        padded = png + b"\0" * (-len(png) % 4)
        binary = self.binary[:start] + padded + self.binary[end:]
        for index, view in enumerate(views):
            if index != self.image_view and view.get("byteOffset", 0) >= end:
                view["byteOffset"] += len(padded) - (end - start)
        original["byteLength"] = len(png)
        document["buffers"][0]["byteLength"] = len(binary)
        description = json.dumps(document, separators=(",", ":")).encode()
        description += b" " * (-len(description) % 4)
        header = struct.pack("<4sIII4s", b"glTF", 2, 28 + len(description) + len(binary),
                             len(description), b"JSON")
        path.write_bytes(header + description + struct.pack("<I4s", len(binary), b"BIN\0")
                         + binary)


def decode_png(blob):
    packed = bpy.data.images.new("Base color bytes", 1, 1)
    packed.source = "FILE"
    packed.pack(data=blob, data_len=len(blob))
    packed.colorspace_settings.name = "Non-Color"
    width, height = packed.size
    data = np.empty(width * height * 4, dtype=np.float32)
    packed.pixels.foreach_get(data)
    bpy.data.images.remove(packed)
    return np.rint(data.reshape(height, width, 4)[::-1, :, :3] * 255).astype(np.uint8)


def encode_png(rgb):
    """Write RGB8 directly to preserve the source's decoded byte values."""
    def chunk(kind, payload):
        return (struct.pack(">I", len(payload)) + kind + payload
                + struct.pack(">I", zlib.crc32(kind + payload)))

    height, width, _ = rgb.shape
    scanlines = np.zeros((height, width * 3 + 1), np.uint8)
    scanlines[:, 0] = 1  # PNG Sub filter
    scanlines[:, 1:4] = rgb[:, 0]
    scanlines[:, 4:] = (rgb[:, 1:] - rgb[:, :-1]).reshape(height, -1)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(scanlines.tobytes(), level=8))
            + chunk(b"IEND", b""))


def fragments(projected, size):
    """Yield pixel centers and barycentric weights for projected triangles."""
    height, width = size
    minima = np.maximum(0, np.ceil(projected.min(axis=1)).astype(int))
    maxima = np.minimum((width - 1, height - 1), np.floor(projected.max(axis=1)).astype(int))
    u = projected[:, 1] - projected[:, 0]
    v = projected[:, 2] - projected[:, 0]
    area = u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]
    active = np.flatnonzero((minima <= maxima).all(axis=1) & (abs(area) > 1e-8))
    for face in active:
        x0, y0 = minima[face]
        x1, y1 = maxima[face]
        x = np.arange(x0, x1 + 1) - projected[face, 0, 0]
        y = np.arange(y0, y1 + 1)[:, None] - projected[face, 0, 1]
        s = (x * v[face, 1] - y * v[face, 0]) / area[face]
        t = (y * u[face, 0] - x * u[face, 1]) / area[face]
        iy, ix = np.where((s >= -1e-6) & (t >= -1e-6) & (s + t <= 1.000001))
        if ix.size:
            yield face, iy + y0, ix + x0, s[iy, ix], t[iy, ix]


def atlas_positions(mesh, size):
    height, width = size
    projected = mesh.uv[mesh.indices] * (width, height) - 0.5
    positions = np.full((height, width, 3), np.nan, np.float32)
    shared = np.zeros(size, dtype=bool)
    for face, y, x, s, t in fragments(projected, size):
        a, b, c = mesh.xyz[mesh.indices[face]]
        point = a + s[:, None] * (b - a) + t[:, None] * (c - a)
        shared[y, x] |= (abs(positions[y, x] - point) > 0.001).any(axis=1)
        positions[y, x] = point
    return positions, shared


APRON_HEM = -0.300
CUFF_TOP = -0.630
CUFF_BOTTOM = -0.726
CUFF_OVERLAP = -0.626
UV_NEIGHBORS = ((-1, 0), (1, 0), (0, -1), (0, 1),
                (-1, -1), (-1, 1), (1, -1), (1, 1))


def outer_cloth(positions, side):
    """The outer body of a leg between the apron and the cuff lip."""
    x, y, z = np.moveaxis(positions, -1, 0)
    leg_flare = 0.220 + 0.13 * (-z - 0.30)
    return ((z <= APRON_HEM) & (z > CUFF_TOP)
            & (side * x > leg_flare) & (abs(x) < 0.33) & (abs(y) < 0.09))


def seam_offset(points, side):
    """Signed front/back distance from the outer seam's centerline."""
    if side < 0:
        center = np.interp(points[..., 2], [-0.630, -0.590, -0.470, -0.370, -0.300],
                           [-0.010, -0.014, -0.019, -0.021, -0.024])
    else:
        center = np.interp(points[..., 2], [-0.630, -0.590, -0.470, -0.370, -0.300],
                           [-0.013, -0.016, -0.023, -0.026, -0.032])
    return points[..., 1] - center


def outer_cuff(positions, side):
    """The turned-up cuff and its upper fold, above the boot collar."""
    x, y, z = np.moveaxis(positions, -1, 0)
    return ((z >= CUFF_BOTTOM) & (z <= CUFF_OVERLAP)
            & (side * x > 0.276) & (abs(x) < 0.33) & (abs(y) < 0.04))


def cuff_seam_offset(points, side):
    """Follow the narrow seam as it bends over the cuff."""
    heights = [CUFF_BOTTOM, -0.714, -0.702, -0.677, -0.650, -0.634, CUFF_OVERLAP]
    centers = ([-0.004, -0.004, -0.004, -0.0055, -0.007, -0.008, -0.011]
               if side < 0 else
               [-0.009, -0.0085, -0.008, -0.009, -0.009, -0.0115, -0.013])
    return points[:, 1] - np.interp(points[:, 2], heights, centers)


def cuff_padding(cuff, occupied):
    """Allow one texel of filtering bleed into empty atlas space."""
    near_cuff = np.zeros_like(cuff)
    near_other = np.zeros_like(cuff)
    other = occupied & ~cuff
    for shift in UV_NEIGHBORS:
        near_cuff |= np.roll(cuff, shift, axis=(0, 1))
        near_other |= np.roll(other, shift, axis=(0, 1))
    padding = near_cuff & ~near_other & ~occupied
    padding[[0, -1], :] = False
    padding[:, [0, -1]] = False
    return padding


def gray_texels(rgb):
    """Detect pale or neutral pixels independently of the dark seam."""
    high = rgb.max(axis=-1)
    return (high >= 36) & ((high - rgb.min(axis=-1)) <= 0.38 * high)


def brown_tracks(z, offset, rgb):
    """Sample height-dependent color on the front and back of the same leg."""
    heights = np.linspace(CUFF_TOP, APRON_HEM, 167)
    tracks = []
    for front_back in (-1, 1):
        flank = offset * front_back
        brown = ((rgb[:, 0] > 45) & (rgb[:, 0] < 120)
                 & (rgb[:, 0] > 1.35 * rgb[:, 1]) & (rgb[:, 2] < 24))
        donors = brown & (flank > 0.010) & (flank < 0.020)
        samples = []
        measured_heights = []
        for height in heights:
            local = donors & (abs(z - height) < 0.0025)
            if local.sum() >= 4:
                measured_heights.append(height)
                samples.append(np.median(rgb[local], axis=0))
        measured = np.array(samples)
        tracks.append(np.column_stack([
            np.interp(z, measured_heights, channel) for channel in measured.T
        ]))
    return tracks


def smoothstep(start, end, value):
    fraction = np.clip((value - start) / (end - start), 0, 1)
    return fraction * fraction * (3 - 2 * fraction)


def cuff_brown(z, offset, rgb):
    """Sample each flank at the same height to retain the fold's shading."""
    heights = np.linspace(CUFF_BOTTOM, CUFF_OVERLAP, 101)
    tracks = []
    for front_back in (-1, 1):
        flank = offset * front_back
        donors = (flank > 0.010) & (flank < 0.017)
        samples = []
        measured_heights = []
        for height in heights:
            local = donors & (abs(z - height) < 0.0012)
            if local.sum() >= 3:
                measured_heights.append(height)
                samples.append(np.median(rgb[local], axis=0))
        tracks.append(np.column_stack([
            np.interp(z, measured_heights, channel) for channel in np.array(samples).T
        ]))
    blend = smoothstep(-0.010, 0.010, offset)[:, None]
    return tracks[0] * (1 - blend) + tracks[1] * blend


def repaint(rgb, positions, shared):
    fixed = rgb.copy()
    occupied = np.isfinite(positions[:, :, 2])
    for side in (-1, 1):
        cloth = outer_cloth(positions, side) & ~shared
        points = positions[cloth]
        z = points[:, 2]
        offset = seam_offset(points, side)
        original = rgb[cloth].astype(float)
        front, back = brown_tracks(z, offset, original)
        blend = smoothstep(-0.012, 0.012, offset)[:, None]
        brown = front * (1 - blend) + back * blend
        shadow = (brown - original) @ (0.50, 0.42, 0.08)
        cool_fringe = original[:, 2] - brown[:, 2]
        flaw = np.maximum.reduce((
            smoothstep(2, 9, shadow),
            smoothstep(2.5, 6, cool_fringe),
            gray_texels(original).astype(float),
        ))
        width = 1 - smoothstep(0.0075, 0.0135, abs(offset))
        cuffs = smoothstep(CUFF_TOP, CUFF_TOP + 0.0015, z)
        hem = 1 - smoothstep(APRON_HEM - 0.007, APRON_HEM, z)
        weight = (flaw * width * cuffs * hem)[:, None]
        fixed[cloth] = np.rint(original + weight * (brown - original)).astype(np.uint8)

        cuff = outer_cuff(positions, side) & ~shared
        points = positions[cuff]
        z = points[:, 2]
        offset = cuff_seam_offset(points, side)
        original = rgb[cuff].astype(float)
        brown = cuff_brown(z, offset, original)
        shadow = (brown - original) @ (0.50, 0.42, 0.08)
        width = 1 - smoothstep(0.0085, 0.013, abs(offset))
        upper_fold = 1 - smoothstep(CUFF_TOP, CUFF_OVERLAP, z)
        weight = (smoothstep(2, 8, shadow) * width * upper_fold)[:, None]
        previous = fixed[cuff].astype(float)
        fixed[cuff] = np.rint(previous + weight * (brown - previous)).astype(np.uint8)
        edited = cuff & (fixed != rgb).any(axis=2)
        padding = cuff_padding(cuff, occupied)
        for dy, dx in UV_NEIGHBORS:
            target = padding & np.roll(edited, (dy, dx), axis=(0, 1))
            y, x = np.where(target)
            fixed[y, x] = fixed[y - dy, x - dx]
            padding[target] = False
    return fixed


def view_projection(mesh, camera, size, span=0.88, center_z=-0.62):
    camera = np.array(camera, dtype=float)
    camera /= np.linalg.norm(camera)
    right = (-camera[1], camera[0], 0)
    scale = size / span
    projected = np.column_stack((mesh.xyz @ right, center_z - mesh.xyz[:, 2]))
    projected = projected * scale + (size - 1) / 2
    depth = mesh.xyz @ camera
    nearest = np.full((size, size), -np.inf)
    mapped_uv = np.full((size, size, 2), np.nan)
    mapped_xyz = np.full((size, size, 3), np.nan)
    for face, y, x, s, t in fragments(projected[mesh.indices], (size, size)):
        vertices = mesh.indices[face]
        a, b, c = depth[vertices]
        z = a + s * (b - a) + t * (c - a)
        visible = z > nearest[y, x]
        if not visible.any():
            continue
        y, x, s, t = y[visible], x[visible], s[visible], t[visible]
        nearest[y, x] = z[visible]
        a, b, c = mesh.uv[vertices]
        mapped_uv[y, x] = a + s[:, None] * (b - a) + t[:, None] * (c - a)
        a, b, c = mesh.xyz[vertices]
        mapped_xyz[y, x] = a + s[:, None] * (b - a) + t[:, None] * (c - a)
    return mapped_uv, mapped_xyz


def sample_texture(rgb, uv):
    height, width = rgb.shape[:2]
    xy = np.clip(uv * (width, height) - 0.5, 0, (width - 1, height - 1))
    x, y = xy.astype(int).T
    sx, sy = (xy - np.column_stack((x, y))).T
    sx, sy = sx[:, None], sy[:, None]
    right, below = np.minimum(x + 1, width - 1), np.minimum(y + 1, height - 1)
    return ((1 - sy) * ((1 - sx) * rgb[y, x] + sx * rgb[y, right])
            + sy * ((1 - sx) * rgb[below, x] + sx * rgb[below, right]))


VIEWS = ((-1, 0, 0), (1, 0, 0), (-1, -1, 0), (-1, 1, 0))


def render_compare(mesh, source, fixed, path, supersample=2):
    compare = np.empty((1024, 2048, 3), np.uint8)

    def panels(camera, width, span, center_z):
        size = width * supersample
        uv, _ = view_projection(mesh, camera, size, span, center_z)
        visible = np.isfinite(uv[:, :, 0])
        for rgb in (source, fixed):
            panel = np.full((size, size, 3), (35, 40, 45), dtype=np.float32)
            panel[visible] = sample_texture(rgb, uv[visible])
            downsampled = panel.reshape(width, supersample, width, supersample, 3)
            yield np.rint(downsampled.mean(axis=(1, 3))).astype(np.uint8)

    left = 0
    for camera, crop in zip(VIEWS, (64, 64, 0, 0)):
        right = left + 512 - 2 * crop
        for row, panel in enumerate(panels(camera, 512, 0.88, -0.62)):
            compare[row * 512:(row + 1) * 512, left:right] = panel[:, crop:512 - crop]
        left = right

    for side, camera in enumerate(VIEWS[:2]):
        for row, panel in enumerate(panels(camera, 256, 0.30, -0.680)):
            top = row * 512 + side * 256
            compare[top:top + 256, left:] = panel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(encode_png(compare))


def main(source, out):
    mesh = Carpenter(source)
    rgb = decode_png(mesh.image_bytes)
    positions, shared = atlas_positions(mesh, rgb.shape[:2])
    fixed = repaint(rgb, positions, shared)
    png = encode_png(fixed)
    out.mkdir(parents=True, exist_ok=True)
    (out / TEXTURE_NAME).write_bytes(png)
    mesh.write_fixed(out / FIXED_NAME, png)
    render_compare(mesh, rgb, fixed, out.parent / "renders" / "compare.png")


if __name__ == "__main__":
    main(*map(Path, sys.argv[sys.argv.index("--") + 1:]))
