# RESULT: T-010

## Status
SUCCESS

## Files Created/Modified
- `make_tools.py`, `check_tools.py`, `manifest.json` (modified) — rod profile, measurements, and verification.
- `fbx/SM_FishingRod.fbx`, `blend/SM_FishingRod.blend`, `textures/fishing_rod_basecolor.png` (regenerated) — revised rod with its existing texture settings.
- `renders/fishing_rod_*.png`, `sheets/tools.png`, `sheets/sockets.png` (regenerated) — front, side, hand, and back views.
- `RESULT.md` (created) — handoff.

## Verification Output
- command: Brief Verification Command from the repository root.
- exit code: 0 for Python compilation, Blender checks, and image checks.
- summary: 7 meshes, 18 sockets, 2 RGB sheets at 2048 × 2048. Rod measures 149.99 cm along Z, with 2,998 triangles, one welded component, and zero boundary edges.

## Acceptance Criteria
- [x] The Verification Command exits 0.
- [x] Seven FBX, .blend and manifest entries; texture colours visibly closer to the concepts than the raw GLB. The six existing gamma corrections reduce the median luma error. The rod retains its existing colours.
- [x] Silhouettes in the sheets match the GLB; the sheets show all placements. Both sheets reviewed. The rod has the requested thinner profile. Silhouette overlap before and after reduction is at least 99% for every tool.

## Notes for Reviewer
- Rod diameters in cm — grip wrap 4.49, butt knob 4.57, shaft 3.03 above the wrap, 2.85 above the reel, and 1.55 near the tip. Collars from butt to tip measure 3.23, 3.05, 2.49, 2.01, and 1.91.
- Reel diameter is 12.39 cm. The reel and crank were scaled uniformly to 43% and remain joined to the original seat. The full span across the reel and crank is 18.12 cm. The right-hand preview gives 9.28 cm of axial clearance from the reel to the grip hand. The wrap intersects the grip hand, and the back preview has zero intersections.
- No material silhouette loss from reduction was apparent. The axe and hoe blade directions on the back are less clear from the sheet angle. Existing clothing intersections remain at the watering can and basket placements. Hashes confirm that the other six tools and all socket files are unchanged.
