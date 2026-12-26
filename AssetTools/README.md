# Asset pipeline scripts

A snapshot of our own scripts from `W:\Dev\Hunyuan3D-2`, kept here so they are under version control.

- **The working copies stay in `W:\Dev\Hunyuan3D-2`.** Edit and run them there: the scripts use absolute paths into that folder. After changing one, copy it here again before committing.
- `tools/`: Blender build scripts, Unreal import scripts, and the Tripo carpenter trial (`tripo_modular_trial.py`).
- `blender_assets/`: scripts that model the trees, rocks and other world props.
- Tripo farmers (girl, bearded, young, fisher, beekeeper), built from the Tripo meshes in `outputs/tripo/char_*_nohat` into `outputs/tripo/farmers`:
  - Build: `W:\Dev\Blender\blender.exe -b --factory-startup --python-exit-code 1 -P W:\Dev\Hunyuan3D-2\tools\tripo_modular_all.py` (add `-- GirlFarmer` for one, `--out <folder>` to build beside the accepted one).
  - Import: `.claude/scripts/ue-import.ps1 -Script W:\Dev\Hunyuan3D-2\tools\ue_import_tripo_all.py`, with the editor closed. It replaces all five in `Characters/Tripo<Name>`.
  - Overview sheet: `tripo_sheet.py` (needs Pillow).
  - `tripo_finger_rig.py` rigs their fingers. `tripo_fingers.py` is the older version that only the carpenter trial uses.
- Wild animals (D124), from Hunyuan models, in this order: `blender_repaint_animal.py` (flat colours by the rules in `wild_animals_rules/`), `blender_cut_animals.py` (body, head, legs and wings), `blender_mark_animals.py` (the mask for each animal's own markings), then `ue_import_wild_animals.py` through `ue-import.ps1`. `blender_pose_animals.py` renders the parts posed, to check the joints.
- `menu_sign/`: the main menu signpost (D90). Unlike the rest, it is worked on here, not in `W:\Dev\Hunyuan3D-2`: its scripts use paths relative to the checkout. Build with `make_menu_sign.py` and `make_menu_sounds.py`, then import with `ue_import_menu_sign.py` (full editor, see its header).
- The files beside this one run Hunyuan3D itself.
- Not included: models, inputs, outputs and the Hunyuan3D code, which is Tencent's (https://github.com/Tencent-Hunyuan/Hunyuan3D-2).

See `Docs/AssetPipeline.md`.
