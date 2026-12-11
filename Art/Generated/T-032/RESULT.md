# RESULT: T-032

## Status

SUCCESS

## Files Created/Modified

- `tools/tripo_wrist.py` (created) adds the mirrored wrist splice.
- `tools/tripo_{modular_all,rig,fingers,parts,preview,skin}.py` (modified) apply and verify the corrections in the existing build.
- `out/<Name>/` (modified) contains refreshed Blender files, skeletal FBXs, base-colour atlases, socket manifests and renders.
- [out/sheet.png](out/sheet.png) (created) shows the fronts, backs and hands of all five.

## Verification Output

- The brief’s PowerShell Verification Command ran from the repository root and exited **0**.
- The [headless Blender build](out/repair-build.log) exited **0** for all five. Checked 26 FBXs, five socket manifests, five UnderHat morphs and 30 weighted finger bones per character.
- Five 2048 × 2048 atlases received 7,920,117 gutter texels of padding. The Beekeeper’s fitted axe grip had zero tool and skin intersections in both hands.

## Acceptance Criteria

- [x] All five build headless with exit code 0 from one script.
- [x] Each has four part FBXs, a hat FBX, sockets.json and renders.
- [x] No inside-out island; four fingers and a thumb rigged on each hand. YoungFarmer’s wrist splice passed manifold and winding checks.
- [x] RESULT.md states remaining defects honestly.

## Close-ups

| Correction | Before | After |
|---|---|---|
| YoungFarmer +X hand | [Palm](out/YoungFarmer/renders/hand_l_palm_repair_before.png), [back](out/YoungFarmer/renders/hand_l_dorsum_repair_before.png) | [Palm](out/YoungFarmer/renders/hand_l_palm_repair_after.png), [back](out/YoungFarmer/renders/hand_l_dorsum_repair_after.png) |
| YoungFarmer −X donor | [Palm](out/YoungFarmer/renders/hand_r_palm_repair_before.png), [back](out/YoungFarmer/renders/hand_r_dorsum_repair_before.png) | [Palm](out/YoungFarmer/renders/hand_r_palm_repair_after.png), [back](out/YoungFarmer/renders/hand_r_dorsum_repair_after.png) |
| Beekeeper left palm and profile | [Inward view](out/Beekeeper/renders/hand_l_palm_repair_before.png), [profile](out/Beekeeper/renders/hand_l_front_repair_before.png) | [Inward view](out/Beekeeper/renders/hand_l_palm_repair_after.png), [profile](out/Beekeeper/renders/hand_l_front_repair_after.png) |
| Beekeeper right palm and profile | [Inward view](out/Beekeeper/renders/hand_r_palm_repair_before.png), [profile](out/Beekeeper/renders/hand_r_front_repair_before.png) | [Inward view](out/Beekeeper/renders/hand_r_palm_repair_after.png), [profile](out/Beekeeper/renders/hand_r_front_repair_after.png) |
| Fisher ankle band | [Front](out/Fisher/renders/ankles_front_before.png), [back](out/Fisher/renders/ankles_back_before.png) | [Front](out/Fisher/renders/ankles_front_after.png), [back](out/Fisher/renders/ankles_back_after.png) |
| GirlFarmer UV fringe | [Before](out/GirlFarmer/renders/uv_fringe_before.png) | [After](out/GirlFarmer/renders/uv_fringe_after.png) |
| BeardedFarmer UV fringe | [Before](out/BeardedFarmer/renders/uv_fringe_before.png) | [After](out/BeardedFarmer/renders/uv_fringe_after.png) |
| YoungFarmer UV fringe | [Before](out/YoungFarmer/renders/uv_fringe_before.png) | [After](out/YoungFarmer/renders/uv_fringe_after.png) |
| Fisher UV fringe | [Before](out/Fisher/renders/uv_fringe_before.png) | [After](out/Fisher/renders/uv_fringe_after.png) |
| Beekeeper UV fringe | [Before](out/Beekeeper/renders/uv_fringe_before.png) | [After](out/Beekeeper/renders/uv_fringe_after.png) |

## Notes for Reviewer

- YoungFarmer’s pre-existing 24-edge opening is at the sash. The rebuild allowed that boundary and regenerated modular seams, so some part triangle counts differ from the draft logs.
- Remaining axe-grip intersections occur on GirlFarmer’s left index, BeardedFarmer’s left index, both YoungFarmer hands and Fisher’s right hand. Beekeeper’s thumbs sit 1.6–1.8 cm from the handle in the fitted pose.
