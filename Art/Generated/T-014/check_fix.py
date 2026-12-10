"""Verify the repaired GLB and count remaining trouser discoloration."""

import json
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from fix_trousers import (
    APRON_HEM, CUFF_TOP, FIXED_NAME, SOURCE, TEXTURE_NAME, Carpenter,
    atlas_positions, brown_tracks, cuff_brown, cuff_padding, cuff_seam_offset, decode_png,
    gray_texels, outer_cloth, outer_cuff, seam_offset,
)


def verify_glb(source, fixed):
    reference = json.loads(json.dumps(source.document))
    for index, view in enumerate(reference["bufferViews"]):
        fixed_view = fixed.document["bufferViews"][index]
        if index == source.image_view:
            view["byteLength"] = fixed_view["byteLength"]
        else:
            assert source.view(index) == fixed.view(index), f"Buffer view {index} changed"
        view["byteOffset"] = fixed_view["byteOffset"]
    reference["buffers"][0]["byteLength"] = fixed.document["buffers"][0]["byteLength"]
    assert reference == fixed.document, "GLB metadata changed beyond buffer layout"
    assert np.array_equal(source.indices, fixed.indices), "Triangle indices changed"
    assert np.array_equal(source.positions, fixed.positions), "Mesh positions changed"
    assert np.array_equal(source.uv, fixed.uv), "UV coordinates changed"


def dark_seam_counts(positions, cloth, side, original, repaired):
    points = positions[cloth]
    offset = seam_offset(points, side)
    front, back = brown_tracks(points[:, 2], offset, original[cloth].astype(float))
    ratio = np.clip((offset + 0.012) / 0.024, 0, 1)
    color = (1 - ratio[:, None]) * front + ratio[:, None] * back
    valid = abs(offset) < 0.008
    luma = (0.50, 0.42, 0.08)
    before = valid & (((color - original[cloth]) @ luma) >= 14)
    after = before & (((color - repaired[cloth]) @ luma) >= 14)
    return int(before.sum()), int(after.sum())


def main(folder):
    out = folder / "out"
    source = Carpenter(SOURCE)
    fixed = Carpenter(out / FIXED_NAME)
    verify_glb(source, fixed)
    png = (out / TEXTURE_NAME).read_bytes()
    assert fixed.image_bytes == png, "Standalone and embedded PNG differ"
    source_shape = struct.unpack_from(">IIBB", source.image_bytes, 16)
    assert struct.unpack_from(">IIBB", png, 16) == source_shape, "PNG dimensions or format changed"
    original, repaired = decode_png(source.image_bytes), decode_png(png)
    changed = (original != repaired).any(axis=2)
    positions, shared = atlas_positions(source, changed.shape)
    left = outer_cloth(positions, -1) & ~shared
    right = outer_cloth(positions, 1) & ~shared
    left_cuff = outer_cuff(positions, -1) & ~shared
    right_cuff = outer_cuff(positions, 1) & ~shared
    occupied = np.isfinite(positions[:, :, 2])
    padding = cuff_padding(left_cuff, occupied) | cuff_padding(right_cuff, occupied)
    assert not (changed & ~(left | right | left_cuff | right_cuff | padding)).any(), (
        "Texture changes outside the outer trouser legs and cuffs"
    )
    left_changes, right_changes = int((changed & left).sum()), int((changed & right).sum())
    assert left_changes and right_changes, "Both sides must be repaired"

    x, _, z = np.moveaxis(positions, -1, 0)
    legs = (z > CUFF_TOP) & (z <= APRON_HEM) & (abs(x) < 0.33)
    gray_before = int((legs & gray_texels(original)).sum())
    gray_after = int((legs & gray_texels(repaired)).sum())
    print(f"Mesh and UVs unchanged: {len(source.indices):,} triangles, "
          f"{len(source.positions):,} vertices")
    print(f"Base color: {source_shape[0]}x{source_shape[1]} RGB8")
    print(f"Changed texels: {changed.sum():,} total; "
          f"leg left {left_changes:,}, leg right {right_changes:,}; "
          f"cuff padding {(changed & padding).sum():,}; off-trouser: 0")
    print(f"Grey leg texels: {gray_before:,} before, {gray_after:,} after")
    assert gray_after * 20 <= gray_before, "More than 5% of the original grey leg texels remain"
    for name, side, cloth, cuff in (
        ("left", -1, left, left_cuff), ("right", 1, right, right_cuff),
    ):
        before, after = dark_seam_counts(positions, cloth, side, original, repaired)
        print(f"Dark seam texels on {name}: {before:,} before, {after:,} after")
        assert after * 20 <= before, f"More than 5% of the dark seam remains on the {name}"

        points = positions[cuff]
        offset = cuff_seam_offset(points, side)
        color = cuff_brown(points[:, 2], offset, original[cuff])
        luma = (0.50, 0.42, 0.08)
        before = (abs(offset) < 0.005) & (((color - original[cuff]) @ luma) >= 14)
        after = before & (((color - repaired[cuff]) @ luma) >= 14)
        cuff_changes = int((changed & cuff).sum())
        print(f"{name.capitalize()} cuff: {cuff_changes:,} changed, "
              f"{before.sum():,} dark seam texels before, {after.sum():,} after")
        assert cuff_changes and before.any() and after.sum() * 20 <= before.sum(), (
            f"The dark seam on the {name} cuff was not adequately repaired"
        )


if __name__ == "__main__":
    main(Path(sys.argv[sys.argv.index("--") + 1]))
