# RESULT: T-015

## Status

PARTIAL

## Files Created/Modified

- `farmer_parts.py`, `polish.py` (modified) ? Fisher sleeve, braid and collar repairs, Carpenter trouser repaint, Beekeeper sleeve and cuff cleanup, and three axe fits.
- `check_rig.py`, `review.py` (modified) ? right-arm projection checks and before/after close-ups.
- `out/{Fisher,Carpenter,Beekeeper,regression}/`, `sheets/*.png` (regenerated) ? Blender files, FBX exports, sockets and three review sheets.
- `renders/*_r3_*.png` (created) ? 16 matched close-up pairs and three comparison sheets. The existing review renders were refreshed.

## Verification Output

- command: Brief verification from the repository root (`check_rig.py` and `check_images.py`).
- exit code: 0 for both.
- summary: 3 RGB sheets at 2048 ? 2048. Heights 140/168/148 cm. Rest rotation error 0.0000? on all three.
- All 12 tool placements passed. At the shared 46? tilt, all three axes cleared the right arm in three rear projections. Axe shaft gaps were 0.09/0.57/1.30 cm for Fisher/Carpenter/Beekeeper.
- GirlFarmer matched production triangle counts and all six sockets.

## Acceptance Criteria

- [x] The Verification Command exits 0.
- [x] No visible crack, ragged cut, cross eye or leg poking through cloth in the sheets, or it is listed in RESULT.md. See the close-up findings below.

## Notes for Reviewer

- Fisher ? the sleeve joins are sharper and the rear collar chips are reduced. A thin pale edge remains near the braid root, with minor faceting at the collar during the head turn and at the ankle caps.
- Carpenter ? the front trouser band is gone with Torso hidden. A faint angular mark remains at the rear seat, with small facets along the apron hem and eye rims at close range.
- Beekeeper ? the pale sleeve streaks are reduced. Warm cuff-seam mottling and a faint tunic-side patch remain. The tunic lining shows angular folds in the walk close-up.
- Axe fits use per-character offsets and roll at the shared diagonal. Fisher was rebuilt before Carpenter using the existing donor-hand workflow. Hand and skin cleanup belongs to T-019.
