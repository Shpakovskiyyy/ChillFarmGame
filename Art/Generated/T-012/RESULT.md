# RESULT: T-012

## Status
SUCCESS

## Files Created/Modified
- `fit_back.py` (modified) — girl-only flipped search and comparison renders.
- `check_back.py` (modified) — optional flipped placement verification.
- `result.json` (modified) — added `girl_flipped`. All prior data matches the original hash.
- `renders/girl_flip_back.png`, `renders/girl_flip_side.png` (created) — current and flipped comparisons.

## Verification Output
- command: Brief verification from the repository root, with `py_compile` run without writing bytecode. Also checked both new PNGs.
- exit code: 0
- summary: 16 placements passed. Both original 2048 × 2048 RGB sheets match their original hashes. Both new 2048 × 1366 RGB renders passed.

## Acceptance Criteria
- [x] The Verification Command exits 0. Blender reported 0 errors.
- [x] In the side sheet no tool visibly floats behind any farmer. Inspected both original sheets and both comparison renders.
- [x] Outward push is at most 4 cm for every farmer. Original maximum 2.75 cm. Flipped girl 0 cm.

## Notes for Reviewer
- Flipped socket is 9 cm down, centered, and tilted 55° from straight down toward her right. The rod turns 180° about local X and clears the bun and hat with its tip up. The other three heads hang below their handles.

| Tool | Z offset (cm) | XYZ rotation (°) | Current gap (cm) | Flipped gap (cm) | Flipped shaft penetration (cm) |
|---|---:|---|---:|---:|---:|
| Rod | -20 | 180, 0, 0 | 2.45 | 0.61 | 0.00 |
| Axe | -10 | 0, 0, 90 | 1.21 | 0.00 | 0.47 |
| Hoe | -15 | 0, 0, 90 | 1.51 | 0.00 | 0.28 |
| Pickaxe | 0 | 0, 0, 0 | 1.42 | 0.00 | 0.12 |

- In side view the rod overlaps the hat silhouette and the hoe blade projects beside the shin. The back view shows their lateral separation, and the mesh checks found zero forbidden intersections or geometry below the soles.
