# RESULT: T-009

## Status

SUCCESS

## Files Created/Modified

- `farmer_fix.py` (modified) rebuilt the BeardedFarmer inner cuffs and added face-count, rim, weld, UV and weight assertions.
- `render.py`, `probe/` and `sheets/cuffs_BeardedFarmer.png` (updated) six matched before/after comparisons.
- `out/` (rebuilt) verified Blender and FBX outputs for both farmers.
- `NOTES.md` (modified) updated the cuff findings.
- `RESULT.md` (created) handoff.

## Verification Output

- Ran the brief's PowerShell verification from the repository root with per-command exit checks. Exit code 0.
- Both characters passed with 23 bones, six sockets, 0.000 cm maximum socket shift, at most four influences and zero new boundary edges.
- BeardedFarmer Legs went from 6,983 to 7,147 triangles (+2.35%). Two welded rims replaced 156 bridge faces with 320 triangles.
- All four sheets passed PNG validation. The cuff sheet is 1,288 × 4,056 px with twelve 640 px cells.

## Acceptance Criteria

- [x] Both characters build headless with exit code 0 from `farmer_fix.py`.
- [x] `check.py` passes for both.
- [x] The four sheets exist with matched before/after cameras.
- [x] NOTES.md states honestly the result per defect.

## Notes for Reviewer

- Built the cuff arcs in the baked rest pose using profiles measured from the outer turn-ups. Slight shading variation remains at the lower inside folds.
