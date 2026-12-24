# Tasks: Codex and Qwen pipeline board

Queue for the Claude -> Codex -> review loop (`/codex-task`, see `.claude/skills/codex-task/SKILL.md`).
Trello ("ChillFarmGame" board) stays the project tracker; this file is only the pipeline's state on disk,
so a fresh session can pick up where the last one stopped. One row per task, newest at the bottom.

Status: `[ ]` pending, `[~]` active, `[x]` done, `[!]` blocked / needs you.
Worker: `codex:<model>/<effort>` (add `+claude` if Claude fixed the draft), or `claude` when the art-director judged it not a Codex task.
Codex writes only under `Art/Generated/<ID>/`; Claude integrates the result. Briefs: `.claude/handoff/<ID>/BRIEF.md`.
Qwen tasks (`/qwen-task`) are `QWEN-NNN`, worker `qwen`, described in `.claude/handoff/<ID>/TASK.md`.

| ID | Status | Task | Worker | Trello | Notes (150 chars max) |
|----|--------|------|--------|--------|---------------------|
| T-001 | [x] | Dry run: parametric toon rock primitive (Blender script, headless check) | codex:gpt-6.2-sol/low | none | 320 tris, verify passed. No triangle floors in briefs: Codex pads to reach them. |
| T-002 | [x] | UI concepts round 2 (slightly less toony; main menu over random 3D scenes; wheel for any segment count) + hover/click sounds | codex:gpt-6.1-terra/medium+claude | https://trello.com/c/fjCuj4fy | 4 backdrops and menu mockups kept in sandbox; SFX rewritten by Claude, not auditioned. Weak art redone in T-003. |
| T-003 | [!] | UI art redo: signpost main menu with rope-linked buttons, a bit toonier; painted button/panel/wheel textures; wheel concept; HUD | codex:gpt-6.1-terra/medium+claude | https://trello.com/c/fjCuj4fy | Polished ropes, button states, lettering (Cooper Black stand-in); verify passes, awaiting feedback. Run Codex PIL from W:\Dev\_codex_pylib. |
| T-004 | [!] | Character concepts: model sheets for the 3 pictured characters (girl farmer, young farmer, bearded farmer) + 3 new designs for approval, tool attach places marked | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Sheets sent; user to approve fisher, beekeeper, carpenter. Review fixes (hands, hats, tool sizes, socket axes) go into T-005 brief. |
| T-005 | [~] | Model the characters in Blender with tool sockets (no tools on the mesh); tools as separate models. New designs only after approval | claude | https://trello.com/c/fKYKqLLx | All 3 pictured farmers modular in `Hunyuan3D-2\outputs\ue\<name>` (`blender_modular_farmer.py`); All 3 pass import/socket/morph checks in Unreal. Fixed: Bearded hip patch (thin slivers remain), Girl bun split. Open: small underarm flap/spike (Bearded, Girl; arm-cut attempt looked worse, backed out), slivers above Girl collar, bits between Bearded trouser cuffs. Stride rate incl. mesh swap verified. Tools not started. |
| T-006 | [x] | Concept sheets for modular young farmer: same design without hat (front/side/back), hat alone (front/side/back) | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Hatless views feed Hunyuan3D (check mesh hands). Hat built by `Hunyuan3D-2\tools\make_straw_hat.py`. |
| T-007 | [x] | Hatless three-view sheets of girl and bearded farmers for Hunyuan3D (hats built by script) | codex:gpt-6.1-terra/medium | https://trello.com/c/fKYKqLLx | Passed first try; Claude reviewed the sheets itself. Cutouts feed Hunyuan3D for T-005. |
| T-008 | [x] | Farm tool meshes as separate models (rod, axe, hoe, pickaxe, watering can, harvest basket, seed bag), origin at grip, matching the character tool sockets | codex:gpt-6.1-terra/medium | https://trello.com/c/DbPmJL1d | Blender-script drafts rejected (far from concepts); user chose Hunyuan3D shapes. Grip table reused in T-010. |
| T-009 | [x] | Draft mesh fixes for girl and bearded farmers: underarm flap/spike, slivers above girl collar, bits between bearded trouser cuffs | codex:gpt-6.2-sol/medium+claude | https://trello.com/c/fKYKqLLx | Collar and cuffs (user approved) ported into `blender_modular_farmer.py`; test build legs match the draft (7147 tris). Underarm not fixed. Reimported into Unreal. |
| T-010 | [x] | Process Hunyuan3D tool meshes: orient, size, grip origin, reduce, brighten texture, FBX and sheets | codex:gpt-6.2-sol/medium+claude | https://trello.com/c/DbPmJL1d | User approved. Ported to `Hunyuan3D-2\tools\blender_farm_tools.py` (identical meshes) + corrected `sockets()`; tools in /Game/ChillFarmGame/Tools, three farmers reimported. Not seen in editor yet. |
| T-011 | [~] | Bare-headed wide-pose three-view sheets of fisher, beekeeper, carpenter (designs approved) for Hunyuan3D | codex:gpt-6.2-sol/medium | https://trello.com/c/fKYKqLLx | Arms and legs held apart to avoid fused meshes. |
| T-012 | [x] | Back-carried tools float behind the farmers (girl worst, ~22 cm): refit back_tool sockets and carry offsets | codex:gpt-6.2-sol/medium | https://trello.com/c/DbPmJL1d | User chose the shared diagonal carry (not the flipped girl). Sockets ported into blender_modular_farmer.py (back_carry per character, rebuild matches the fit exactly) and set on the three torso meshes in Unreal. |
| T-013 | [x] | Fishing rod straight at rest (bend only with a catch, later in game); recheck back carry | codex:gpt-6.2-sol/medium | https://trello.com/c/DbPmJL1d | User approved. Ported, rebuilt, reimported (149.99 cm, 2998 tris; butt-end centre 0.88 cm accepted). Back carry offset now 63.25. |
| T-014 | [x] | Repaint the grey stripe on the carpenter trousers (new mesh) | codex:gpt-6.2-sol/medium | https://trello.com/c/fKYKqLLx | Ported with the carpenter (T-015): repaint at Hunyuan3D-2/outputs/char_carpenter_nohat_fixed.glb. Imported. |
| T-015 | [x] | Rig fisher, beekeeper, carpenter as modular farmers with headwear, glasses and sockets | codex:gpt-6.2-sol/high | https://trello.com/c/fKYKqLLx | Round 3 fixed leftovers; ported to Hunyuan3D-2/tools and imported. Minor: braid-root edge, beekeeper cuff mottling. |
| T-016 | [x] | New clean five-finger hands for all six farmers | codex:gpt-6.2-sol/high | https://trello.com/c/fKYKqLLx | Scripted hands, superseded by the generated slim hand (T-019). Not ported. |
| T-017 | [x] | Reference views of one five-finger hand for Hunyuan3D (alternative to T-016) | codex:gpt-6.2-sol/medium | https://trello.com/c/fKYKqLLx | Drawings good; 4 Hunyuan meshes (outputs/hand_{a,b}_{12345,7}_shape.glb), all five digits. User picked chunky B (seed 12345). |
| T-018 | [x] | Fit the chosen Hunyuan hand (chunky B) onto all six farmers | codex:gpt-6.2-sol/high | https://trello.com/c/fKYKqLLx | All six fitted, verify PASS, RESULT PARTIAL (thumb pinch in preview grip, tint patches on some forearms). User preferred slim A; superseded by T-019. |
| T-019 | [x] | Slim A hands with finger bones, grip pose and even forearm colour on all six farmers | codex:gpt-6.2-sol/high+claude | https://trello.com/c/fKYKqLLx | Codex hit its limit; Claude rebuilt, ported (farmer_hand_pass.py etc.), imported all six: 30 finger bones, A_Farmer_Grip. Not seen in editor. |
| T-020 | [!] | Rebuild the shirt flank under the arms of the young, girl and bearded farmers (arm-to-waist plates) | codex | https://trello.com/c/fKYKqLLx | Ported and reimported; flank patches remain. Postponed 2026-12-10: Tripo may replace these Hunyuan meshes. |
| T-021 | [x] | See-through camera: bigger opening around farmer and cursor, stylized wobbly toon ink rim on its edge | codex:gpt-6.2-sol/medium | https://trello.com/c/hOQYvA2t | Applied, 12/12 specs, forest shots in Saved/TestReports/t021. User to pick the edge (ink on by default). |
| T-022 | [x] | Concept paint-overs for the see-through edge (Caravan SandWitch / Stardew / our art direction) | codex:gpt-6.2-sol/medium | https://trello.com/c/hOQYvA2t | User picked 05 whole-tree fade, with less translucency. |
| T-023 | [x] | Whole-tree fade (concept 05, trees stay clearly visible, trunks solid); remove ink rim and scallops | codex:gpt-6.2-sol/medium | https://trello.com/c/hOQYvA2t | Circle fade shown, user chose parted leaves instead; T-021 and T-023 code and assets reverted. |
| T-024 | [x] | Tree wind: only crowns and branches wobble, trunk stays still; crowns directional | codex:gpt-6.2-sol/medium | https://trello.com/c/bvmIZGIA | Crowns now push downwind, wobble along the wind; applied, 29/29 specs, shots in Saved/TestReports/t024/rev1. Judge motion in editor. |
| T-026 | [x] | Concept options for visible wind gusts (curved lines etc.), stills and loops | codex:gpt-6.2-sol/medium | https://trello.com/c/yWLmkn2W | Long Sweep chosen with draw-on and fade; grew into T-028/T-029. |
| T-025 | [x] | See-through as parted leaves (concept 01): whole crown pads open around the farmer, trees only | codex:gpt-6.2-sol/medium | https://trello.com/c/hOQYvA2t | Applied; user chose 01 plus a light 02 and wider, cleaner trunks: T-027. |
| T-027 | [~] | See-through polish: wider, cleaner trunk fade and a light leaf garland around the opening | codex:gpt-6.2-sol/medium | https://trello.com/c/hOQYvA2t | User: leaves float where there is no tree (garland sits on removed pads). Fix not decided. Specs not run. |
| T-028 | [x] | Wind gust shape library: light lines for breeze, heavy for strong wind, mixed so it does not repeat | codex:gpt-6.2-sol/medium | https://trello.com/c/wmxhkO5m | User picked 13 shapes, loops rare (B5, W5 dropped); built in game as T-029. |
| T-029 | [x] | Wind gust lines in game: 13 shapes drawn in place, mixed and sped by the wind | qwen+claude | https://trello.com/c/B5z4bP1z | Built, material saved. Not seen in game: user checks it (CFG.WindGusts.ForceWind). |
| QWEN-001 | [x] | Sprinklers (pipeline test) | qwen | none | Passed 11/11 after 3 fix rounds. Sandbox only, not moved into Source. |
| QWEN-002 | [x] | Untended farmland goes back to dirt, then grass | qwen+claude | none | Committed e2614cd; 83 Farming+Weather specs passed. Not tried in editor. |
| QWEN-003 | [x] | Save and load the farmland neglect counts | qwen | none | Committed in e2614cd. Not tried in editor. |
| QWEN-004 | [x] | Rules for the wind gust lines (part of T-029) | qwen | https://trello.com/c/B5z4bP1z | Applied; 12/12 specs in Qwen's sandbox run. |
| T-031 | [x] | Redraw girl and bearded farmer hands with separated fingers (Tripo fused them) | codex:gpt-6.2-sol/medium | https://trello.com/c/e3pqgAaF | Hands checked by eye; views copied into Hunyuan3D-2 inputs. Old ones in backups/20261210_inputs_hands. |
| T-032 | [x] | Build the five Tripo farmers as modular finger-rigged characters, smooth the hands | codex:gpt-6.2-sol/high | https://trello.com/c/e3pqgAaF | Codex hit its usage limit after building all five; imported to Characters/Tripo<Name> 2026-12-10, existing assets unchanged. One fix round (hand, palms, texture fringes); accepted by the user 2026-12-11; scripts in Hunyuan3D-2/tools since 2026-12-11 (finger rig renamed tripo_finger_rig.py), outputs in outputs/tripo/farmers. |
| T-033 | [x] | Snow cover on terrain and prop tops | codex:gpt-6.2-sol/medium | https://trello.com/c/ri8yf4WJ | Set up, 4/4 specs, night screenshots only. Daylight look unchecked. Uncommitted. |
| T-034 | [x] | The farmer's trail in the snow | codex:gpt-6.2-sol/medium | https://trello.com/c/ri8yf4WJ | Now separate boot prints (claude). Editor build, 9/9 specs, seen in game; faint. Uncommitted. |
| T-035 | [x] | Bigger worlds: generate on a worker thread behind a progress screen | codex:gpt-6.3-astra/medium | https://trello.com/c/e8aspx8o | Build, 4/4 specs, same map as before. Progress screen not seen yet. Uncommitted. |
| QWEN-005 | [x] | Land near water is wetter (Terrain Noise pass, off by default) | qwen | https://trello.com/c/xFVHTvOQ | Applied 2026-12-11, uncommitted. Weight is 0 by default. Not tried in editor. |
| QWEN-006 | [x] | Crops grow only in their seasons | qwen | https://trello.com/c/HEGmYtZ4 | Applied, uncommitted. Follow-up: tile info and seed stall ignore seasons. |
| QWEN-007 | [x] | Weeds on untended farmland (which tiles, no visuals) | qwen | https://trello.com/c/MMqpIBUr | Applied, uncommitted. No visuals; a watered night clears weeds. |
| QWEN-008 | [x] | Rules for overripe, rotten and fallen crops | qwen | https://trello.com/c/gDv5LoK4 | Applied, uncommitted. Rules only, not used by the game yet. |
| QWEN-009 | [x] | Land never gets the Water biome (stray water tiles above lakes) | qwen | https://trello.com/c/H2OG4EA8 | Queued for the night of 2026-12-11, approved to build. Cause not yet confirmed on a map. |
| QWEN-010 | [x] | Bigger worlds, first step: run generation one pass at a time | qwen | https://trello.com/c/e8aspx8o | Queued for the night of 2026-12-11, approved to build. |
| QWEN-011 | [x] | Soil water rules: add, evaporate, water factor (slice of #33) | qwen | https://trello.com/c/xei0aRI7 | Queued 2026-12-12, approved to build. Rules only, nothing in the game uses them yet. |
| QWEN-012 | [x] | Crop growth points, stress and health rules (slice of #34) | qwen | https://trello.com/c/P2CISIlD | Queued 2026-12-12, approved to build. Rules only, nothing in the game uses them yet. |
| QWEN-013 | [x] | Soil fertility rules: drain, restore, compost (slice of #36) | qwen | https://trello.com/c/WGtL1Eef | Queued 2026-12-12, approved to build. Rules only, nothing in the game uses them yet. |
| QWEN-014 | [x] | Storm damage rule for crops (slice of #58) | qwen | https://trello.com/c/EdB6Cgax | Queued 2026-12-12, approved to build. Rules only, nothing in the game uses them yet. |
| QWEN-015 | [x] | Temperature and frost rules for crops (slice of #37) | qwen | https://trello.com/c/Oj4Yd4ER | Queued 2026-12-12, approved to build. Rules only, nothing in the game uses them yet. |
| QWEN-016 | [x] | Snow weather type and season weights (slice of #57) | qwen | https://trello.com/c/ri8yf4WJ | Queued 2026-12-12, approved to build. Rules and a default sky look only; visuals and wiring later. |
| T-036 | [x] | Landscape and foliage concepts (living world) | codex:gpt-6.2-sol/medium | https://trello.com/c/ByRiv8fd | 4 scenes, 8 plants in Art/Generated/T-036. All one setting; user wants a mix (T-037). |
| T-037 | [x] | Concepts: a mix of locations | codex:gpt-6.2-sol/medium | https://trello.com/c/ByRiv8fd | 6 locations in Art/Generated/T-037. User picked meadow valley + pine mountains. |
| T-038 | [~] | Large regions: meadow + pine mountains | codex:gpt-6.3-astra/medium | https://trello.com/c/i8jCDIY8 | Plan approved. Astra: step 1, tall-cliff test area. |
| T-042 | [~] | Wheel zoom into third person view | codex:gpt-6.3-astra/high | https://trello.com/c/16GrfsIf | Built, 36 specs PASS; awaiting your feel test. |
| T-043 | [~] | Mountains with real peaks and far terrain | codex:gpt-6.3-astra/high | https://trello.com/c/i8jCDIY8 | Built, 128 specs PASS; 6 screenshots look good. Awaiting your look; uncommitted. |
| T-044 | [~] | 2048 x 2048 map, navigation around the farmer | codex:gpt-6.3-astra/high | https://trello.com/c/i8jCDIY8 | Built, 177 specs PASS, headless 2048 run OK. Awaiting your look; uncommitted. |
| T-041 | [x] | Regions from scratch: meadow valley and pine mountains | codex:gpt-6.3-astra/high | https://trello.com/c/i8jCDIY8 | Build and specs 73/73 pass, maps checked. Regions off by default. River fix in: tributaries join and widen, 73/73 pass. Waiting for the user to judge in editor. |
| T-039 | [!] | Regions: layout, blend and height per region | codex:gpt-6.3-astra/medium | https://trello.com/c/i8jCDIY8 | Dropped: code restored to before regions, last version in W:\Dev\_session_scripts\T-039-round2. Redone as T-041. |
| QWEN-017 | [x] | Shade from tall neighbours | qwen | https://trello.com/c/cVqgqE5g | Applied 2026-12-13, uncommitted; both targets build, specs pass. Not wired into the game. |
| QWEN-018 | [x] | Companion planting bonus | qwen | https://trello.com/c/cVqgqE5g | Applied 2026-12-13, uncommitted; both targets build, specs pass. Not wired into the game. |
| QWEN-019 | [x] | Pests spread between neighbouring crops | qwen+claude | https://trello.com/c/cVqgqE5g | Applied 2026-12-13, uncommitted; both targets build, specs pass. Salt fixed by Claude. Not wired in. |
| QWEN-020 | [x] | Perennial plants grow and fruit every year | qwen | https://trello.com/c/5lbKmpG4 | Applied 2026-12-13, uncommitted; both targets build, specs pass. Not wired into the game. |
| QWEN-021 | [x] | Which tiles a wide road covers | qwen+claude | https://trello.com/c/myfeUbI7 | Applied 2026-12-13, uncommitted; both targets build, specs pass. Test name clash fixed. Not wired in. |
| QWEN-022 | [x] | Shop opening hours | qwen | https://trello.com/c/DiutT6Ql | Applied 2026-12-13, uncommitted; both targets build, specs pass. Not wired into the game. |
| QWEN-023 | [x] | Shop stock by season | qwen+claude | https://trello.com/c/DiutT6Ql | Applied 2026-12-13, uncommitted; both targets build, specs pass. Test cases added. Not wired in. |
| QWEN-024 | [x] | Friendship with shopkeepers | qwen | https://trello.com/c/DiutT6Ql | Applied 2026-12-13, uncommitted; both targets build, specs pass. Not wired into the game. |
| QWEN-025 | [x] | Pick spaced village sites from scored places | qwen+claude | https://trello.com/c/DiutT6Ql | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-026 | [x] | Compost bin turns rotten crops into compost | qwen | https://trello.com/c/dsFuLloj | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-027 | [x] | Crop rotation penalty | qwen | https://trello.com/c/dsFuLloj | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-028 | [x] | Windbreaks protect crops from storms | qwen+claude | https://trello.com/c/hmn7V4eN | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-029 | [x] | Crops sway with the wind | qwen | https://trello.com/c/hmn7V4eN | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-030 | [x] | Walking in snow is slower | qwen+claude | https://trello.com/c/hTc6cYLF | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-031 | [x] | Harvest quality and price | qwen+claude | https://trello.com/c/eqfJSFC7 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-032 | [x] | Over the shoulder camera blend rules | qwen+claude | https://trello.com/c/xwMukvnl | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-033 | [ ] | Plan: use soil water levels in the game | qwen | https://trello.com/c/sWLPvIaC | Parked 2026-12-14: build blocked, the change is too big for Qwen's context; needs splitting. QWEN-034 waits on it. Replaced by QWEN-106..109. |
| QWEN-034 | [ ] | Plan: use growth points, stress and health for crops | qwen | https://trello.com/c/87oB1uod | Plan approved 2026-12-13; build after QWEN-033 is applied, with the water factor changed to soil levels. Now waits for QWEN-109 instead. |
| QWEN-035 | [x] | Plan: main roads two to three tiles wide | qwen | https://trello.com/c/myfeUbI7 | Applied 2026-12-15, uncommitted; the one MainRoadWidth hunk merged by hand into TileGenerationPasses.h; both targets built, specs passed. |
| QWEN-036 | [x] | Plan: village placement pass | qwen | https://trello.com/c/DiutT6Ql | Plan approved 2026-12-13; Applied 2026-12-16, uncommitted; both targets build, specs pass. |
| T-040 | [x] | Trial: Astra animates the young farmer hoeing (loop) | codex:gpt-6.3-astra/medium | https://trello.com/c/PAFkmMnX | Kept as a trial, not imported. Round 2 passed 12/12 checks; v1 kept. Young farmer shirt still stretches. |
| QWEN-038 | [x] | Moon phase names | qwen | https://trello.com/c/RU1533bN | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-040 | [x] | Tool upgrade costs | qwen | https://trello.com/c/HatRKQ25 | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-041 | [x] | Tiles an upgraded tool works | qwen+claude | https://trello.com/c/HatRKQ25 | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-042 | [x] | Market prices fall when you flood them | qwen+claude | https://trello.com/c/lIWvwRHb | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-043 | [x] | Villager delivery requests | qwen | https://trello.com/c/lIWvwRHb | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-044 | [x] | Fence joining shapes | qwen+claude | https://trello.com/c/73wEXPUK | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-045 | [x] | Which wildlife is out | qwen | https://trello.com/c/RU1533bN | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-046 | [x] | Preserve jar | qwen | https://trello.com/c/lIWvwRHb | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-047 | [x] | Item stack limits | qwen | https://trello.com/c/HatRKQ25 | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-048 | [x] | Trees grow back after chopping | qwen | https://trello.com/c/RU1533bN | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-049 | [x] | Farm lamps at dusk and dawn | qwen+claude | https://trello.com/c/RU1533bN | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-050 | [x] | Animal care and eggs | qwen | https://trello.com/c/73wEXPUK | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-051 | [x] | Fishing bite chance | qwen+claude | https://trello.com/c/73wEXPUK | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-052 | [x] | Scarecrows keep birds off | qwen+claude | https://trello.com/c/73wEXPUK | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-053 | [x] | Rain barrel | qwen | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-054 | [x] | Beehive honey | qwen+claude | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-055 | [x] | Mushroom spawn chance | qwen | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-056 | [x] | Villager birthdays | qwen+claude | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-057 | [x] | Gift reactions | qwen | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-058 | [x] | Clock text | qwen | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-059 | [x] | Hits to break a resource | qwen | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, committed 3708767; both targets built, spec passed. |
| QWEN-060 | [x] | Paths worn by walking | qwen | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-061 | [x] | Rainbow after rain | qwen | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-062 | [x] | Star brightness | qwen+claude | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-063 | [x] | Earnings milestones | qwen+claude | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-064 | [x] | Compass direction of a yaw | qwen+claude | https://trello.com/c/mAgGl6n9 | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-065 | [x] | Animal feed store | qwen+claude | https://trello.com/c/yYLDqtYi | Applied 2026-12-13, uncommitted; both targets built, spec passed. |
| QWEN-066 | [x] | Sprinkler coverage | qwen | https://trello.com/c/1AriGUbb | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-067 | [x] | Farmer stamina | qwen | https://trello.com/c/VZQ3j2Lk | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-068 | [x] | Money text | qwen | https://trello.com/c/cGCVD5n7 | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-069 | [x] | Date text | qwen | https://trello.com/c/6hHJX8CF | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-070 | [x] | Festival days | qwen | https://trello.com/c/aFIkEnxP | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-071 | [x] | Morning fog strength | qwen | https://trello.com/c/PnZ5AwK5 | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-072 | [x] | Mailbox | qwen | https://trello.com/c/FUZSjmu5 | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-073 | [x] | Farm loan | qwen | https://trello.com/c/LFiWbS9E | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-074 | [x] | Watering can charges | qwen | https://trello.com/c/DDPcMvVG | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-075 | [x] | Egg incubator | qwen | https://trello.com/c/Rj9uizsX | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-076 | [x] | Farmer experience | qwen | https://trello.com/c/RF6sSZ2c | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-077 | [x] | Fruit tree | qwen | https://trello.com/c/ZUJjXrqR | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-078 | [x] | Crafting from ingredients | qwen | https://trello.com/c/YJ24hnHw | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-079 | [x] | Countdown text | qwen | https://trello.com/c/cBVqBsnb | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-080 | [x] | Friendship shop discount | qwen | https://trello.com/c/J9WModPw | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-081 | [x] | Daily earnings ledger | qwen | https://trello.com/c/5lEKWYl6 | Applied 2026-12-15, committed 40cd356; both targets built, spec passed. |
| QWEN-082 | [x] | Quest progress | qwen | https://trello.com/c/GBpYvyEk | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-083 | [x] | Income tax | qwen | https://trello.com/c/KFp5T8PG | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-084 | [x] | Delivery bundle | qwen | https://trello.com/c/BH8hrbPv | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-085 | [x] | Sprinting | qwen | https://trello.com/c/MCxpqSMr | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-086 | [x] | Daylight hours | qwen | https://trello.com/c/r9Q2vYpE | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-087 | [x] | Percent text | qwen | https://trello.com/c/ZyKUWgOm | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-088 | [x] | Eggs per day | qwen | https://trello.com/c/BokiyttA | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-089 | [x] | Tool wear | qwen | https://trello.com/c/HuZbNZrI | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-090 | [x] | Pet affection | qwen | https://trello.com/c/aaCWCNMu | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-091 | [x] | Building upgrade cost | qwen | https://trello.com/c/8OVuPirx | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-092 | [x] | Shop sale days | qwen | https://trello.com/c/nvjaeh0g | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-093 | [x] | Fertilizer grades | qwen | https://trello.com/c/mi7cR2Qy | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-094 | [x] | Temperature text | qwen | https://trello.com/c/Bml0neK0 | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-095 | [x] | Duration text | qwen | https://trello.com/c/j0rAs0NS | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-096 | [x] | Savings interest | qwen | https://trello.com/c/NlvPvOAf | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-097 | [x] | Campfire fuel | qwen | https://trello.com/c/gjTGUc3N | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-098 | [x] | Carry load speed | qwen | https://trello.com/c/GoDsE1gC | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-099 | [x] | Days left in the season | qwen | https://trello.com/c/6dOfepHA | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-100 | [x] | Ordinal text | qwen | https://trello.com/c/D2BUYJkx | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-101 | [x] | Item count text | qwen | https://trello.com/c/g4nOXf36 | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-102 | [x] | Crop profit per day | qwen | https://trello.com/c/Gt1EYc7W | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-103 | [x] | Progress text | qwen | https://trello.com/c/M6P9RSJg | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-104 | [x] | Wallet | qwen | https://trello.com/c/BPFWtoLO | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-105 | [x] | Day phase name | qwen | https://trello.com/c/BES1OkVs | Applied 2026-12-16, committed 145ad81; both targets build, specs pass. |
| QWEN-106 | [x] | Soil water 1/4: Water value on a tile | qwen | https://trello.com/c/i7O0t3wa | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-107 | [x] | Soil water 2/4: ask IsWet | qwen | https://trello.com/c/5QpPoY8d | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-108 | [x] | Soil water 3/4: crop water range and factor | qwen | https://trello.com/c/Sv8yUKvJ | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-109 | [x] | Soil water 4/4: switch to water levels | qwen | https://trello.com/c/yI01hqRs | Written 2026-12-16, not approved yet. Build after 106-108 are applied. |
| QWEN-110 | [x] | Cheese aging grade | qwen | https://trello.com/c/XznhCVQA | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-111 | [x] | Wine cellar value | qwen | https://trello.com/c/LBZ8u01O | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-112 | [x] | Flour mill | qwen | https://trello.com/c/yoXMwe1p | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-113 | [x] | Loom output | qwen | https://trello.com/c/OFSMBiyp | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-114 | [x] | Delivery fee | qwen | https://trello.com/c/5u9BDHam | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-115 | [x] | Next auction bid | qwen | https://trello.com/c/MZkPhUcp | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-116 | [x] | Market stall rent | qwen | https://trello.com/c/7DoYEQY4 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-117 | [x] | Storm insurance payout | qwen | https://trello.com/c/0KIfGBDi | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-118 | [x] | Donation tier | qwen | https://trello.com/c/jHAlwomG | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-119 | [x] | Festival lottery prize | qwen | https://trello.com/c/kYxkfPK0 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-120 | [x] | Water movement speed | qwen | https://trello.com/c/PudXTrCn | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-121 | [x] | Climbing stamina cost | qwen | https://trello.com/c/FQjKzhiq | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-122 | [x] | Nap recovery | qwen | https://trello.com/c/Z1F0FxXx | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-123 | [x] | Fall stamina loss | qwen | https://trello.com/c/HgK1EIdA | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-124 | [x] | Tool charge level | qwen | https://trello.com/c/AxxLhAbN | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-125 | [x] | Feeling cold | qwen | https://trello.com/c/Hu643AFV | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-126 | [x] | Season colour blend | qwen | https://trello.com/c/AY1Ol8XA | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-127 | [x] | Shadow length | qwen | https://trello.com/c/A5mnW3FB | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-128 | [x] | Firefly amount | qwen | https://trello.com/c/jSmZWQpF | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-129 | [x] | Falling leaf amount | qwen | https://trello.com/c/s0TVz7at | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-130 | [x] | Morning dew strength | qwen | https://trello.com/c/2CGdIeS2 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-131 | [x] | Friendship hearts text | qwen | https://trello.com/c/rg8CACRj | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-132 | [x] | Weight text | qwen | https://trello.com/c/QeIGBXcs | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-133 | [x] | Distance text | qwen | https://trello.com/c/anQwiomy | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-134 | [x] | Twelve hour clock text | qwen | https://trello.com/c/uMUrEQxY | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-135 | [x] | Signed change text | qwen | https://trello.com/c/FG7QwRVV | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-136 | [x] | Plural text | qwen | https://trello.com/c/bmjSX2em | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-137 | [x] | Roman numeral text | qwen | https://trello.com/c/8jHlEv2N | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-138 | [x] | Regrowing harvests | qwen | https://trello.com/c/4cAA4JG7 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-139 | [x] | Giant crop chance | qwen | https://trello.com/c/5QJ4aBH4 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-140 | [x] | Hits to break ore | qwen | https://trello.com/c/RIS58caX | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-141 | [x] | Village well | qwen | https://trello.com/c/CBQsFpnR | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-142 | [x] | Batch sale price and shop price | qwen | https://trello.com/c/dshBXAg6 | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-143 | [x] | Farm accounts with light tax | qwen | https://trello.com/c/U3FQLr8q | Applied 2026-12-17, committed de95b55; both targets built, spec passed. |
| QWEN-144 | [x] | Egg grade and price | qwen | https://trello.com/c/pPmr8Orz | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-145 | [x] | Wool regrowth | qwen | https://trello.com/c/qA0Vioyf | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-146 | [x] | Milk yield | qwen | https://trello.com/c/z4CwNTku | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-147 | [x] | Butter churn | qwen | https://trello.com/c/1bQond86 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-148 | [x] | Smokehouse value | qwen | https://trello.com/c/ZPv73e3k | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-149 | [x] | Cider press | qwen | https://trello.com/c/l1nSenWu | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-150 | [x] | Bread oven batch | qwen | https://trello.com/c/KB6IF6KM | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-151 | [x] | Seeds from crops | qwen | https://trello.com/c/jAmIOd2n | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-152 | [x] | Drying rack time | qwen | https://trello.com/c/teRhoHEH | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-153 | [x] | Haggled price | qwen | https://trello.com/c/toKqBeUw | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-154 | [x] | Contract payout | qwen | https://trello.com/c/pPYwTQG3 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-155 | [x] | Village reputation rank | qwen | https://trello.com/c/v796oLAf | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-156 | [x] | Bridge repair cost | qwen | https://trello.com/c/ObvaO7db | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-157 | [x] | Shipping streak bonus | qwen | https://trello.com/c/xeFOwqdX | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-158 | [x] | Farmer hunger | qwen | https://trello.com/c/ZA8CfRPc | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-159 | [x] | Stamina from bedtime | qwen | https://trello.com/c/MqMtRuAw | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-160 | [x] | Energy from a meal | qwen | https://trello.com/c/UmmLirR8 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-161 | [x] | Walking speed on paths | qwen | https://trello.com/c/LYNTPhn5 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-162 | [x] | Getting wet in rain | qwen | https://trello.com/c/jZiRobzM | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-163 | [x] | Backpack upgrades | qwen | https://trello.com/c/zSQbvCnu | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-164 | [x] | Berry bush regrowth | qwen | https://trello.com/c/kI2P7LyP | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-165 | [x] | Forage spawned in a day | qwen | https://trello.com/c/3WSMxev2 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-166 | [x] | Clay from digging | qwen | https://trello.com/c/8PHDbvmS | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-167 | [x] | Size of a caught fish | qwen | https://trello.com/c/dBrVkiit | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-168 | [x] | Crab pot catch | qwen | https://trello.com/c/MmNojleC | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-169 | [x] | Tree sap tapping | qwen | https://trello.com/c/AYofIFNY | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-170 | [x] | Gem value | qwen | https://trello.com/c/vxrkzok3 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-171 | [x] | Thunder delay | qwen | https://trello.com/c/yJ9jgxz9 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-172 | [x] | Night frost chance | qwen | https://trello.com/c/iXLLc9md | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-173 | [x] | Heatwave water need | qwen | https://trello.com/c/dcsDWKci | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-174 | [x] | Chimney smoke amount | qwen | https://trello.com/c/WL7wyRQ4 | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-175 | [x] | Aurora strength | qwen | https://trello.com/c/ds7lJTcX | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-176 | [x] | List of names as a sentence | qwen | https://trello.com/c/ctZEHqSC | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-177 | [x] | Short number text | qwen | https://trello.com/c/Lzbk4khG | Applied 2026-12-18, committed 41ed0bc; both targets built, spec passed. |
| QWEN-178 | [x] | How long ago text | qwen | https://trello.com/c/TC6zMH3G | Applied 2026-12-18, committed f295831; both targets built, spec passed. |
| QWEN-179 | [ ] | Star rating text | qwen | https://trello.com/c/vEtkIG5c | Written 2026-12-17; not built, approval withdrawn 2026-12-18 |
| QWEN-180 | [ ] | Name the magic numbers: farmer, crop, tree and sky rules | qwen | https://trello.com/c/6tQTczWA | Written and approved 2026-12-18; restyle only, existing specs must pass. |
| QWEN-181 | [ ] | Name the magic numbers: farming rules | qwen | https://trello.com/c/3SeBquWl | Written and approved 2026-12-18; restyle only, existing specs must pass. |
| QWEN-182 | [ ] | Animal barn state and night step | qwen | https://trello.com/c/w1DBO5mj | Written 2026-12-18; bigger task for the Qwen speed comparison; planned and approved 2026-12-19. |
| QWEN-183 | [ ] | Village friendships over time | qwen | https://trello.com/c/MHQH4PTS | Written 2026-12-18; bigger task for the Qwen speed comparison; planned and approved 2026-12-19. |
| QWEN-184 | [ ] | Daily contract board | qwen | https://trello.com/c/WlzOUNd5 | SUCCESS 2026-12-21 plus 2 fix rounds on Strata Q3_K (16/16 specs). Ready to apply; rename the clamp spec. |
| QWEN-185 | [ ] | Processing stations with timers | qwen | https://trello.com/c/uLghHFSK | Written 2026-12-18; bigger task for the Qwen speed comparison; planned and approved 2026-12-19. |
| QWEN-186 | [ ] | Farmer needs: hunger, stamina, wetness | qwen | https://trello.com/c/fsrBtvk4 | Written 2026-12-18; bigger task for the Qwen speed comparison; planned and approved 2026-12-19. |
| QWEN-187 | [x] | Village layout: which building goes on which tiles | qwen | https://trello.com/c/29nfs9eA | Applied 2026-12-20, uncommitted; both targets built, specs passed. Not wired into the game. |
| QWEN-188 | [x] | Villager daily schedule | qwen | https://trello.com/c/Qxb81Utc | Applied 2026-12-20, uncommitted; both targets built, specs passed. Not wired into the game. |
| QWEN-189 | [x] | Shop counter: buying and selling | qwen | https://trello.com/c/eCp7X8gP | Applied 2026-12-20, uncommitted; both targets built, specs passed. Not wired into the game. |
| QWEN-190 | [ ] | Orchard: fruit trees on tiles | qwen | https://trello.com/c/vYMqzipx | Written 2026-12-20; not yet planned. |
| QWEN-191 | [ ] | Gathering spots: berries, sap, crab pots, forage | qwen | https://trello.com/c/BKDPaCEf | Written 2026-12-20; not yet planned. |
| QWEN-192 | [ ] | Mine visit: breaking rocks and the haul | qwen | https://trello.com/c/SM5wzEho | Written 2026-12-20; not yet planned. |
| QWEN-193 | [ ] | Farm books: bank, loan, tax and storm claims | qwen | https://trello.com/c/BaUObl66 | Written 2026-12-20; not yet planned. |
| QWEN-194 | [ ] | Smithy orders: tool upgrades and repairs | qwen | https://trello.com/c/nCcs11aW | Written 2026-12-20; not yet planned. |
| QWEN-195 | [ ] | Village letters: festival and birthday reminders | qwen | https://trello.com/c/9kzW5KWl | Written 2026-12-20; not yet planned. |
| T-045 | [x] | World asset list: what to generate to fill the world | codex:gpt-6.3-astra/medium + qwen + claude | https://trello.com/c/ipSxEmEy | Docs/AssetList.md: 185 families. First wave approved; concepts in T-046..048. |
| T-046 | [!] | First-wave concepts: trees and rocks | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | 10 subjects, meadow/pine palette. |
| T-047 | [!] | First-wave concepts: farm and village structures | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | 9 subjects. Sheet ready, awaiting your verdict. |
| T-048 | [!] | First-wave concepts: villagers and animals | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | 3 villager designs for approval, hen, dog, trout. Sheet ready, awaiting your verdict. |
| T-049 | [!] | Four-view sets: six structures | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Views ready for Tripo, awaiting your verdict. |
| T-050 | [!] | Bare-headed villager and animal views | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Views ready for Tripo, awaiting your verdict. |
| T-051 | [!] | Pine mountain farmhouse, barn, henhouse | codex:gpt-6.2-sol/medium | https://trello.com/c/L47mfLUB | Too close to meadow; see T-052. |
| T-052 | [x] | Pine culture: three farmhouse directions | codex:gpt-6.2-sol/medium | https://trello.com/c/L47mfLUB | Stilt lodge picked. |
| T-053 | [!] | Stilt barn, henhouse, lodge views | codex:gpt-6.2-sol/medium | https://trello.com/c/L47mfLUB | Ready; barn length to confirm. |
| T-054 | [x] | Regions step A: four regions, layout and blending | codex:gpt-6.3-astra/high | https://trello.com/c/dd4QcsW6 | Borders and range end fixed; specs pass. Not committed; T-055 builds on it. |
| T-055 | [x] | Regions as inputs to the existing passes: one generator | codex:gpt-6.3-astra/high+claude | https://trello.com/c/465eDzj6 | One generator; Claude folded tree thinning in. 81/81 specs. Ponds and short rivers, tune if wanted. Not committed. |
| T-056 | [x] | Water with a mix of sizes: a few big lakes and long rivers, ponds and streams | codex:gpt-6.3-astra/high | https://trello.com/c/94lW47gK | 81/81; Astra: PARTIAL, straight-run rule now skips big lakes. Big lakes are noisy ovals on basins. Not tried in game or committed. |
| T-057 | [!] | Four views: five trees and granite boulder | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Modeled and imported into UE 2026-12-19, awaiting your verdict. |
| T-058 | [!] | Four views: new trees, rocks, landmarks | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Modeled and imported into UE 2026-12-19, awaiting your verdict. |
| T-059 | [!] | Four views: new structures and props | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Modeled and imported into UE 2026-12-19, awaiting your verdict. |
| T-060 | [!] | Four views: young tree stages and badlands trees and rocks | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Modeled and imported into UE 2026-12-19, awaiting your verdict. |
| T-061 | [!] | Four views: wetland, coast and snow trees, landmarks and props | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | Modeled and imported into UE 2026-12-19, awaiting your verdict. |
| T-062 | [x] | Four views: third batch, coast, snow, badlands and variants | codex:gpt-6.2-sol/medium | https://trello.com/c/PYynQHBU | AncientOak and WeepingWillow accepted; 14 concepts wait for Tripo credits. |
| T-063 | [x] | Ground material concepts: now, A, A+B, A+B+C | codex:gpt-6.2-sol/medium | https://trello.com/c/KdSrfkfB | Painterly picked; Claude built it into M_Terrain (D43), awaiting a verdict in game. |
| T-064 | [x] | Name magic numbers in Codex C++: world generation | codex:gpt-6.2-sol/high+claude | https://trello.com/c/As47BiqE | Reviewed; over-naming trimmed. Not built or tested (user). |
| T-065 | [x] | Name magic numbers in Codex C++: player, camera, UI, game mode | codex:gpt-6.2-sol/high+claude | https://trello.com/c/As47BiqE | Reviewed; over-naming trimmed. Not built or tested (user). |
| T-066 | [x] | Name magic numbers in Codex C++: sky, wind, snow, editor setup | codex:gpt-6.2-sol/high+claude | https://trello.com/c/As47BiqE | Reviewed; over-naming trimmed. Not built or tested (user). |
| T-067 | [x] | Main menu 3D signpost planks: concepts (4 states, thick ropes, one lettering style) | codex:gpt-6.2-sol/medium | https://trello.com/c/42uoaZF3 | Accepted 2026-12-18: ladder layout (each plank hangs from the one above). Farmer in scenes is mood only. |
| T-068 | [x] | Lake shapes: smooth natural outlines for the big lakes | codex:gpt-6.3-astra/high | https://trello.com/c/94lW47gK | Round 2: lakes differ in kind. 81/81 specs, regions off unchanged, roughness cut ~80%. Not tried in game or committed. |
| T-069 | [~] | Regions step B: colour, rock, tree line and snow per region | codex:gpt-6.3-astra/high | https://trello.com/c/i8jCDIY8 | Astra started 2026-12-22 in worktree .claude/worktrees/t069-regions-look, branch T-069-regions-look. |
| T-072 | [ ] | Regions steps C and D, shape only: badlands canyons and mesas, autumn hills | codex:gpt-6.3-astra/high | https://trello.com/c/ukdbBqb1 | Brief written 2026-12-22; starts after T-069 is checked and committed, same branch. |
| QWEN-200 | [ ] | Village plan: lay out every village and hold its buildings | qwen | https://trello.com/c/5QnHZvb9 | Plan approved 2026-12-20; not built. |
| T-070 | [x] | Fix the applied Qwen drafts until they build and specs pass | codex:gpt-6.3-astra/high | https://trello.com/c/8od6EbTZ | Fixed by Codex; editor build and all 231 specs passed 2026-12-21. Uncommitted. |
| T-071 | [x] | Soil water 4/4: watering, rain and nights use the water level (was QWEN-109) | codex:gpt-6.3-astra/high | https://trello.com/c/yI01hqRs | Build + 1036 specs pass 2026-12-22. Uncommitted. Not tried in editor. QWEN-034 unblocked. |
| QWEN-201 | [x] | Keep doors and the well free of trees and rocks | qwen+claude | https://trello.com/c/1ZcueVRz | Applied 2026-12-22 with the village slice. |
| QWEN-204 | [x] | Which tile each villager stands on | qwen+claude | https://trello.com/c/Zb1OM5OA | Applied 2026-12-22, restyled by Claude; stall and villagers share hours. Uncommitted. |
| QWEN-205 | [x] | Placeholder boxes for village buildings | qwen+claude | https://trello.com/c/24TmtLRa | Applied 2026-12-22 with the village slice. |
| QWEN-206 | [x] | Road path from a village to the road network | claude | https://trello.com/c/ysnlnSJL | Replaced 2026-12-22 by the Village Roads pass (Claude). Draft not used. |
| QWEN-207 | [!] | Walking route between two tiles inside a village | qwen | https://trello.com/c/FuP6IVPq | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-208 | [!] | What the village seed stall sells | qwen | https://trello.com/c/dMpwfNt1 | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-209 | [!] | Buying and selling several at once | qwen | https://trello.com/c/LhjgyeOr | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-210 | [!] | Shop sign text: open, closed, and when it opens again | qwen | https://trello.com/c/9loMXUcy | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-211 | [!] | Daily purchase limits at a shop | qwen | https://trello.com/c/Z63aLwYc | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-212 | [!] | When a villager must leave to arrive on time | qwen | https://trello.com/c/GdDEHElY | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| QWEN-213 | [!] | Which village buildings open at which rank | qwen | https://trello.com/c/htBhpw9k | On hold 2026-12-22: Claude builds the village slice. Undo: rename TASK.held.md to TASK.md. |
| T-120 | [!] | Wild animal concepts: deer, rabbit, fox, duck, songbird, frog | codex:gpt-6.2-sol/medium | https://trello.com/c/zVVZzQzC | Sheets ready for your verdict: Art/Generated/T-120/sheets/ (overview, sizes). PNGs are not in git. |
