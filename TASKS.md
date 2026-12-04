# Tasks: Codex pipeline board

Queue for the Claude -> Codex -> review loop (`/codex-task`, see `.claude/skills/codex-task/SKILL.md`).
Trello ("ChillFarmGame" board) stays the project tracker; this file is only the pipeline's state on disk,
so a fresh session can pick up where the last one stopped. One row per task, newest at the bottom.

Status: `[ ]` pending, `[~]` active, `[x]` done, `[!]` blocked / needs you.
Worker: `codex:<model>/<effort>` (add `+claude` if Claude fixed the draft), or `claude` when the art-director judged it not a Codex task.
Codex writes only under `Art/Generated/<ID>/`; Claude integrates the result. Briefs: `.claude/handoff/<ID>/BRIEF.md`.

| ID | Status | Task | Worker | Trello | Notes (150 chars max) |
|----|--------|------|--------|--------|---------------------|
| T-001 | [x] | Dry run: parametric toon rock primitive (Blender script, headless check) | codex:gpt-6.2-sol/low | none | 320 tris, verify passed. No triangle floors in briefs: Codex pads to reach them. |
| T-002 | [x] | UI concepts round 2 (slightly less toony; main menu over random 3D scenes; wheel for any segment count) + hover/click sounds | codex:gpt-6.1-terra/medium+claude | https://trello.com/c/fjCuj4fy | 4 backdrops and menu mockups kept in sandbox; SFX rewritten by Claude, not auditioned. Weak art redone in T-003. |
| T-003 | [!] | UI art redo: signpost main menu with rope-linked buttons, a bit toonier; painted button/panel/wheel textures; wheel concept; HUD | codex:gpt-6.1-terra/medium+claude | https://trello.com/c/fjCuj4fy | Polished ropes, button states, lettering (Cooper Black stand-in); verify passes, awaiting feedback. Run Codex PIL from W:\Dev\_codex_pylib. |
| T-004 | [!] | Character concepts: model sheets for the 3 pictured characters (girl farmer, young farmer, bearded farmer) + 3 new designs for approval, tool attach places marked | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Sheets sent; user to approve fisher, beekeeper, carpenter. Review fixes (hands, hats, tool sizes, socket axes) go into T-005 brief. |
| T-005 | [~] | Model the characters in Blender with tool sockets (no tools on the mesh); tools as separate models. New designs only after approval | claude | https://trello.com/c/fKYKqLLx | All 3 pictured farmers modular in `Hunyuan3D-2\outputs\ue\<name>` (`blender_modular_farmer.py`); All 3 pass import/socket/morph checks in Unreal. Fixed: Bearded hip patch (thin slivers remain), Girl bun split. Open: small underarm flap/spike (Bearded, Girl; arm-cut attempt looked worse, backed out), slivers above Girl collar, bits between Bearded trouser cuffs. Stride rate incl. mesh swap verified. Tools not started. |
| T-006 | [x] | Concept sheets for modular young farmer: same design without hat (front/side/back), hat alone (front/side/back) | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Hatless views feed Hunyuan3D (check mesh hands). Hat built by `Hunyuan3D-2\tools\make_straw_hat.py`. |
| T-007 | [x] | Hatless three-view sheets of girl and bearded farmers for Hunyuan3D (hats built by script) | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Passed first try; Claude reviewed the sheets itself. Cutouts feed Hunyuan3D for T-005. |
