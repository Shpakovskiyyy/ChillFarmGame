# RESULT: T-017

## Status

PARTIAL

## Files Created/Modified

- `compose.py` (created) — Pillow keying and layout.
- `prompts.md` (created) — all six built-in imagegen calls and selections.
- `source/*.png` (created) — six originals, including A pass 3 and B pass 2 as the selected raws.
- `sheets/hand_{a,b}.png` (created) — two labelled 1792 × 1024 RGB sheets.
- `cutouts/{a,b}/{front,left,back}.png` (created) — six 1024 × 1024 RGBA views.
- `qa/edges.png` (created) — six cutouts on dark slate.
- `RESULT.md` (created) — handoff.

## Verification Output

- Command from repository root

  ```powershell
  $env:PYTHONPATH = 'W:\\Dev\\_codex_pylib'
  python Art/Generated/T-017/compose.py
  python .claude/handoff/T-017/check.py
  ```

- Exit code 0. Both sets measured [825, 825, 825] px with wrist baselines at y = 960.

## Acceptance Criteria

- [x] The Verification Command exits 0.
- [ ] Every view shows exactly five digits where visible, clearly separated, with matching proportions across views. Palm and back views each show five separated digits. The profiles show four discernible tips due to overlap, and the profile thumb tips sit higher than in the palm and back views.
- [x] No magenta fringe. At most 6 imagegen calls, all logged. All six cutouts had zero spill pixels at any nonzero alpha using the checker's chroma threshold.

## Notes for Reviewer

- The original imagegen backgrounds vary slightly around the requested #FF00FF. The key removed them from the cutouts.
