# RESULT: T-020

## Status
PARTIAL

## Files Created/Modified
- `tools/farmer_bridges.py`, `tools/farmer_hand_pass.py` — loft, cuff rim, scan weights, palette and post-hand normals.
- `audit_underarms.py`, `render_poses.py`, `make_sheets.py` — paired builds and pose comparisons.
- `out/`, `renders/`, `sheets/` — three baseline/repair pairs, both cuffs at rest and in both swings, and paired YoungFarmer right-knot close-ups.

## Verification Output
- command — brief's Blender `check.py` and Python `check_images.py`, run from the repo root.
- exit code — 0 for each command. Three 2048 × 2048 RGB sheets passed and were inspected.
- All three finished at **0 stretched faces per side**, 0 open patch edges, and at most 4 patch influences. Total open edges stayed at 428 Young, 212 Girl and 300 Bearded. Torso faces finished at 42,583, 37,233 and 53,629, respectively. All weights passed normalization.

## Acceptance Criteria
- [x] Verification Command exits 0.
- [x] Posed defects are recorded below.
- [x] Production port scope is specified below.

## Notes for Reviewer

Original Torso vertices versus paired same-tool baselines. Each cell gives count / maximum distance from the patch in cm. Position, weights and UV count once per retained vertex. Removed vertices have their own column.

| Farmer | Changed at bridge | Changed in final | Weight changes in final | Removed |
|---|---:|---:|---:|---:|
| YoungFarmer | 828 / 7.748 | 905 / 9.476 | 381 / 7.748 | 667 / 3.889 |
| GirlFarmer | 900 / 8.006 | 960 / 8.440 | 485 / 8.006 | 529 / 3.431 |
| BeardedFarmer | 697 / 11.267 | 766 / 11.267 | 287 / 11.267 | 605 / 4.918 |

- YoungFarmer's right-knot region (252 vertices) and pelvis-rigid tassel set (901) had zero changes or removals. A small pale sliver remains on the vest immediately above the knot. The rear vest outline is softer and the cuff still has speckles and a hard skin transition.
- GirlFarmer still has a light, uneven bib hem with orange flecks. The cuff underside has a shallow crease and looks flat in close-up, especially left in swing B.
- BeardedFarmer still shows a flank shading seam, a pale raised edge and tan tint above the sash. The left cuff in swing A has slit-like marks, speckles and a hard cloth-to-skin edge.
- Sleeve-cuff counts first rise in the boolean cut and `_keep_local_cut` triangulation. Most retriangulation occurs in `farmer_palms.refine` during forearm roll. Wrist replacement leaves the measured sleeve-cuff counts unchanged.
- Head vertex order first differs during eye join on YoungFarmer and BeardedFarmer and during `plug_bun_contact` on GirlFarmer. GirlFarmer's one positional delta (0.0000231 cm) first appears in `match_reference_pose`. Final Legs and Feet match the paired builds. Trouser cuff triangulation comes from the existing `cut_cuff_web` and `repair_cuff_bridge` stages. Grip fitting shifted hand tool sockets by up to 0.000283 cm on GirlFarmer and 0.004174 cm on BeardedFarmer.

### What to port

- `farmer_bridges.py` — new imports and the contiguous block from `_SCAN_FACE` through `rebuild_underarms` inclusive, plus the underarm call in `apply`.
- `farmer_hand_pass.py` — `farmer_bridges` import and the `smooth_underarm_normals(torso)` call in `apply` after hand replacement.
- The `MASTER` path change in `farmer_hand_master.py` is sandbox-only.
