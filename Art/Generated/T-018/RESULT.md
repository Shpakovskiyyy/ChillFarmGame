# RESULT: T-018

## Status

PARTIAL

## Files Created/Modified

- `Art/Generated/T-018/{master,hands,build,check_hands,review,grip}.py` (created) — pose, fit, export, verify and render.
- `Art/Generated/T-018/out/Hand_B.blend` (created) — posed 2,600-triangle master.
- `Art/Generated/T-018/out/<Name>/` (created) — six character blends, Torso FBXs and copied socket manifests.
- `Art/Generated/T-018/renders/*.png` and `Art/Generated/T-018/sheets/*.png` (created) — 76 renders and six review sheets.

## Verification Output

- command: `$env:PYTHONPATH = 'W:\Dev\_codex_pylib'`, then `& W:\Dev\Blender\blender.exe -b --factory-startup --python-exit-code 1 -P Art/Generated/T-018/check_hands.py -- Art/Generated/T-018` and `python .claude/scripts/check_images.py "Art/Generated/T-018/sheets/*.png" --count 6 --size 2048x2048 --mode RGB`.
- exit code: 0 from both commands, run from the repository root.
- summary: 12 hands, 2,662–2,693 triangles each, 0.35–0.49 cm minimum sampled digit gaps. Six FBXs reimported with matching bone hierarchy, rest joint positions and weights. Six 2048 × 2048 RGB sheets passed.

## Acceptance Criteria

- [x] The Verification Command exits 0.
- [x] Every hand reads as the chosen chunky five-digit hand with a seamless wrist, or the defect is listed in RESULT.md. All 12 welds passed the manifold check. All six sheets and native hand close-ups were visually reviewed.

## Notes for Reviewer

- GirlFarmer and Fisher retain a few very narrow triangles at the wrist splice. The shortest triangle altitudes are 0.006 cm and 0.003 cm, respectively. No crack or ledge was visible in the review views.
- Some source forearm texture patchiness remains, clearest on Fisher and Carpenter. Beekeeper's wrists retain a warmer tint beneath the cuffs.
- The six rigs use hand bones without finger chains. Axe views use a review-only flex at the source socket. Thumb tips crease on YoungFarmer and GirlFarmer and pinch visibly on BeardedFarmer, Fisher, Beekeeper and Carpenter.
