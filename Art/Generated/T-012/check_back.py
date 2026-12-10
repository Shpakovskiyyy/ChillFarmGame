"""Rebuild and verify all back placements against the source meshes in Blender."""

import json
import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))

from fit_back import (FARMERS, GIRL, TOOLS, back_socket, measure, placement_matrix,
                      source_geometry, tree_for)

MAX_GAP_CM = 3
MAX_SHAFT_PENETRATION_CM = 1
MAX_OUTWARD_CM = 4
MIN_TILT_DEG = 20
MAX_TILT_DEG = 75
MAX_FLIPPED_TILT_DEG = 60
SOLE_TOLERANCE_CM = .001


def valid_vector(value):
    return len(value) == 3 and all(math.isfinite(coord) for coord in value)


def same_vector(actual, expected):
    return valid_vector(actual) and all(abs(a - b) <= .0001 for a, b in zip(actual, expected))


def valid_placement(placement):
    offset, rotation = placement["offset_cm"], placement["rotation_deg"]
    return valid_vector(offset) and offset[:2] == [0, 0] and valid_vector(rotation)


def verify(folder):
    result = json.loads((folder / "result.json").read_text())
    farmers, tools = source_geometry()
    errors = []
    for ident in TOOLS:
        if not valid_placement(result["tools"][ident]):
            errors.append(f"{ident}: invalid carry offset or rotation")
    flipped = result.get("girl_flipped")
    options = [(name, False, result["farmers"][name], result["tools"]) for name in FARMERS]
    if "girl_flipped" in result:
        options.append((GIRL, True, flipped["socket"], flipped["tools"]))
    for name, is_flipped, socket, placements in options:
        carry = f"{name}/flipped" if is_flipped else name
        original, geometry = farmers[name]
        outward, down, side, tilt = (socket[k] for k in ("outward", "down", "side", "tilt_deg"))
        min_tilt, max_tilt = (0, MAX_FLIPPED_TILT_DEG) if is_flipped else (MIN_TILT_DEG, MAX_TILT_DEG)
        if not (0 <= outward <= MAX_OUTWARD_CM and math.isfinite(down) and down >= 0
                and math.isfinite(side) and min_tilt <= tilt <= max_tilt):
            errors.append(f"{carry}: socket parameters outside limits")
            continue
        expected = back_socket(original, FARMERS[name], outward, down, side, tilt, flipped=is_flipped)
        if not (same_vector(socket["location"], expected["location"])
                and all(same_vector(socket["axes"][axis], expected["axes"][axis]) for axis in "xyz")):
            errors.append(f"{carry}: socket frame disagrees with source and parameters")
            continue
        trees = {part: tree_for(*mesh) for part, mesh in geometry.items()}
        sole = float(geometry["Feet"][0][:, 2].min())
        for ident in TOOLS:
            label = f"{carry}/{ident}"
            placement = placements[ident]
            if not valid_placement(placement):
                if is_flipped:
                    errors.append(f"{label}: invalid carry offset or rotation")
                continue
            metrics = measure(ident, tools[ident], socket, placement, trees, sole)
            if is_flipped:
                rod = ident == "fishing_rod"
                axis = placement_matrix(expected, placement).col[2].to_3d()
                direction = -1 if rod else 1
                if not same_vector(axis, [direction * c for c in expected["axes"]["z"]]):
                    errors.append(f"{label}: shaft direction disagrees with flipped carry")
                stored = flipped["measurements"][ident]
                if any(stored[key] != metrics[key] for key in
                       ("intersecting_faces", "nonshaft_torso_faces", "forbidden_faces")):
                    errors.append(f"{label}: stored face counts disagree with measured counts")
                for key in ("gap_cm", "shaft_penetration_cm", "below_soles_cm"):
                    if not math.isclose(stored[key], metrics[key], abs_tol=.001):
                        errors.append(f"{label}: stored {key} disagrees with measurement")
            gap = metrics["gap_cm"]
            penetration = metrics["shaft_penetration_cm"]
            below = metrics["below_soles_cm"]
            faces = metrics["intersecting_faces"]
            print(f"{label}: gap {gap:.2f} cm, intersecting tool faces {faces}", flush=True)
            if gap > MAX_GAP_CM:
                errors.append(f"{label}: gap {gap:.3f} cm exceeds {MAX_GAP_CM} cm")
            if penetration > MAX_SHAFT_PENETRATION_CM:
                errors.append(f"{label}: shaft penetration {penetration:.3f} cm exceeds "
                              f"{MAX_SHAFT_PENETRATION_CM} cm")
            if below > SOLE_TOLERANCE_CM:
                errors.append(f"{label}: extends {below:.3f} cm below the soles")
            if metrics["nonshaft_torso_faces"]:
                errors.append(f"{label}: {metrics['nonshaft_torso_faces']} non-shaft faces hit torso")
            for part, count in faces.items():
                if part != "Torso" and count:
                    region = "head/hair" if part == "Head" else part.lower()
                    errors.append(f"{label}: {count} tool faces hit {region}")
    for error in errors:
        print(f"FAIL {error}", flush=True)
    print(f"{len(options) * len(TOOLS)} requested placements, {len(errors)} errors", flush=True)
    if errors:
        raise SystemExit(1)


if __name__ == "__main__":
    verify(Path(sys.argv[sys.argv.index("--") + 1]).resolve())
