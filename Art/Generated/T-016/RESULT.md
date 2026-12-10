# RESULT: T-016

## Status
PARTIAL

## Files Created/Modified

- `hands.py`, `build.py` (created) - reusable hand fit and Torso export.
- `check_hands.py` (created) - mesh, rig, FBX and digit-section checks.
- `review.py`, `grip.py` (created) - review renders and axe pose.
- `out/<Name>/` (created) - six Blender files and six Torso FBXs.
- `renders/`, `sheets/` (created) - 72 renders and six review sheets.

## Verification Output

- command: BRIEF verification from the repository root (`check_hands.py` and `check_images.py --count 6 --size 2048x2048 --mode RGB`).
- exit code: 0 (Blender), 0 (image checker).
- summary: 12 hands, 2,591 to 2,897 triangles each. 420 sampled digit sections and 0.24 cm minimum measured clearance. Zero new open or non-manifold Torso edges. Six 2048 x 2048 RGB sheets.

## Acceptance Criteria

- [x] The Verification Command exits 0.
- [x] Every hand in every view reads as a clean five-digit hand with a seamless wrist, or the defect is listed in RESULT.md.

## Notes for Reviewer

- A faint wrist shading band remains in some rear close-ups, clearest on GirlFarmer's left. Beekeeper has a warm tint below the cuff. BeardedFarmer, Fisher and Carpenter show scan shading or texture variation above the wrist.
- Finger silhouettes overlap in thumb-side views. The axe close-ups show some pinching at the finger roots and slight thumb clearance. Fisher's grip image catches a small fragment of source clothing at the edge.
- The source rigs have no finger bones. The axe poses are render previews at the original right-hand sockets.
