# Asset pipeline: Hunyuan3D to Unreal (plan)

Status: planned, 2026-11-28. First use: the world-filling assets ([WorldFilling.md](WorldFilling.md)). Art direction: toon-styled objects on a simple landscape, the shapes and stylisation of the reference style, not its setting or its assets (D15).

## Licence first

Hunyuan3D 2.0's licence **does not apply in the European Union, the United Kingdom or South Korea**, and forbids using or distributing its output there (`W:\Dev\Hunyuan3D-2\LICENSE`, sections 1 and 5). A game sold on Steam is distributed in the EU, so models made with it should be treated as **placeholders** until that is cleared. This is not legal advice; read the licence or ask someone who can give it.

So the pipeline keeps the generator step swappable. Same inputs (a concept image), same outputs (a textured mesh), different model:
- **Hunyuan3D 2.0 / 2mv turbo**: installed, works on the RTX 2060 Super 8 GB; placeholders and look tests.
- **TRELLIS** (MIT licence): candidate for anything that ships; needs a test on 8 GB.
- **Hand modelling in Blender** for what generators do badly anyway (below), and as the final fallback.

## What to generate and what not to

- **Generate:** trees with blob canopies (fits the toon look well), rocks and boulders, bushes, stumps, logs, mushrooms, crates, barrels, fences, small props, later buildings and characters.
- **Do not generate:** grass tufts, flowers, reeds, leaves, anything thin. Generators make them solid lumps. Make them in Blender with a script (a few bent cards or low-poly blades, flat colours).

## Steps per asset

1. **Concept image.** One front view on a plain background, toon shapes: chunky, rounded, few colours, no painted lighting. Drawn by you, or made with an image tool; keep a style sheet (palette from D15, outline-free, proportions) so a batch looks like one set. A four-view sheet (`split_sheet.py` + `run_mv.py`) when the back must match.
2. **Shape and texture.** `run_full.py` (or the multi-view path): background removal, shape (2.0 turbo), texture (turbo paint).
3. **Blender clean-up** (`tools/blender_prep.py`, new mode `prop`), batch and headless:
   - remove loose parts, merge close vertices, fill holes;
   - decimate to a budget per category (tree 3,000 to 6,000 triangles, rock 500 to 1,500, bush 800 to 2,000, small prop 300 to 1,000);
   - origin at the centre of the base, Z up, scaled to tiles (1 tile = 100 units; a tree about 3 to 5 m, a rock 0.5 to 2 m);
   - **flatten the texture for the toon look:** the generated texture has baked light and noise; quantise it to a few flat colours (from the palette where it fits), so the toon post-process does the shading;
   - a simple collision hull (`UCX_`), a box or convex for trees and rocks;
   - export FBX to `outputs\ue\props\<Category>\SM_<Name>.fbx`.
4. **Unreal import** (editor Python, batch): into `Content/ChillFarmGame/World/<Category>/`, material instance of `M_ToonProp`, auto LODs (2 levels), collision from the hull, Nanite off for now (instanced, low poly, measure later), then added to its `UResourceTypeData` or decoration list.
5. **Review.** A lineup level with every asset at the game camera height, toon post-process on, captured to one contact sheet (the `cap.py` helper). Every asset goes through the [finish check](ConceptStyle.md#finish-check-every-generated-asset-before-its-accepted), including a close-up. You approve or send back with notes; rejected ones go back to step 1 or 2.

## Batching

A manifest (`W:\Dev\Hunyuan3D-2\manifests\<batch>.json`) per batch: name, category, concept image, seed, triangle budget, target size, palette. One script runs steps 2 to 4 for the whole manifest (overnight if needed), skips what is already done, and writes a report of failures. The manifest is the record of how every asset was made, so a batch can be redone with another generator.

## First batch (placeholders for world filling)

About 20 assets: 3 broadleaf trees, 2 pines, 1 dry desert tree, 2 bushes, 1 berry bush, 4 rocks (small to large), 1 stump, 1 log, 2 mushroom clusters; plus Blender-made grass tufts (3), flowers (3) and reeds (2).

## First test batch (2026-11-28)

The three concepts from `Art/Concepts/` through `run_full.py` (2.0 turbo shape, turbo paint, 20,000 faces): about 2 minutes per asset on the RTX 2060 Super, peak 6.7 GB VRAM. Outputs in `W:\Dev\Hunyuan3D-2\outputs\{Pine,Bush,Rock}_Front_*.glb`; previews from the front, three-quarters and the side in `Saved/Reports/Hunyuan/` (not in git).

- All three follow their concept closely: the pine keeps its forked trunk, dead twig and padded crown; the bush its mound of spiky clumps; the rock its two layers, chamfers and cracks.
- A drawn ground shadow becomes a flat disc under the mesh, so concepts have none (ConceptStyle.md).
- The pine's crown is about half as deep as it is wide (it was drawn from one side): fine under a random yaw from the game camera; a multi-view sheet would round it out if it looks flat.
- The painted foliage is frayed and noisy; flattening it to the palette is the `prop` mode's job (step 2). Every mesh is 20,000 triangles, well over the budgets above.

## Prop mode (`blender_prep.py prop`)

```
blender -b -P tools/blender_prep.py -- prop <in.glb> <out_root> <Category> <Name> [--height M] [--footprint M] [--tris N] [--colours K] [--texture PX]
```

Lives in `W:\Dev\Hunyuan3D-2\tools\blender_prep_prop.py`; `blender_prep.py` hands `prop` to it and keeps its farmer and backpack modes as they were. Per category:

| Category | Height | Footprint (widest side) | Triangles | Texture colours | Smoothing | Collision |
|---|---|---|---|---|---|---|
| Trees | 4.5 m | no cap | 4,500 | trunk 2 + foliage 3, palette only | 60° | box round the trunk below 30% of the height |
| Rocks | 1.2 m | 1.8 m | 1,000 | limestone top, face, side, palette only | 30° | convex hull (about 32 vertices) |
| Bushes | 0.9 m | 1.3 m | 2,000 | foliage 3 + twig, palette only | 60° | box |
| Props | 0.8 m | 1.0 m | 600 | 6 fitted (k-means), snapped to the palette within 40 | 40° | box |
| Structures | 3.0 m | no cap | 5,000 | 8 fitted, snapped to the meadow building colours within 40 | 35° | box (too coarse for a building with a door) |

What it does: welds the glTF's UV seams, drops loose parts under 0.5% of the faces, merges close vertices, fills holes, decimates (collapse, repeated until under budget), puts the origin at the centre of the base (the foot of the trunk for trees) with Z up and the front at -Y, scales to the height in centimetres or smaller to fit the footprint, flattens the texture (box blur, then each texel to the nearest allowed colour, then a majority filter against blotches, 512 px), bakes smooth-by-angle normals, adds a `UCX_SM_<Name>_00` hull, and writes `<out_root>/<Category>/SM_<Name>.fbx` with the texture embedded, a `.blend`, three Workbench previews and `SM_<Name>.json` (triangles, size, colours).

Why "palette only" for trees, rocks and bushes: the generator paints shading into the texture and invents colours for the sides it never saw; fitted colours kept those as sage blotches on the rock and over-saturated greens on the foliage. Mapping every texel to a short list (no shadow tones; the toon post-process shades) removed both.

First run on the test batch (`outputs\ue\props\`): `SM_PineUmbrellaA` 4,410 triangles, 4.4 x 2.2 x 4.5 m; `SM_BushScrubA` 1,960, 1.3 x 1.3 x 0.5 m; `SM_RockLimestoneA` 980, 1.8 x 1.1 x 1.1 m. Previews side by side: `Saved/Reports/Hunyuan/Prop_Prep.png`.

First structure, 2026-12-17: the village well, generated in Tripo (H3.5, four views, 20,000 faces, `outputs\tripo\props\VillageWell\`), run with `--height 2.5`: 4,900 triangles, 2.1 x 1.6 x 2.5 m, front already at -Y. Tripo's licence and plan terms have not been checked for shipping.

Batches: `python tools/prop_batch.py manifests/<batch>.json [--force]` (run from `Hunyuan3D-2`) cleans every GLB listed in a manifest and skips ones already done. GLBs go in `outputs\tripo\props\<Name>\<Name>.glb`; `manifests/tripo_wave1.json` is the first batch. It runs `blender_prep.py prop` with `--fitted 1`, which keeps the generator's own colours. Assets with a null category (animals, not yet rigged) stay as raw GLB. In Chrome, allow multiple downloads for studio.tripo3d.ai before a bulk export.

Known limits: collapse decimation stalls on the bush at about 1,900 triangles (hence its budget of 2,000); the bush came out low (0.5 m) because its concept is wide and the footprint wins; nothing is imported into Unreal yet (step 3).

## Unreal import (`tools/ue_import_props.py`)

```
UnrealEditor-Cmd.exe ChillFarmGame.uproject -ExecutePythonScript="W:/Dev/Hunyuan3D-2/tools/ue_import_props.py" -EnablePlugins=PythonScriptPlugin -nullrhi -unattended
```

Imports every prop the prop mode wrote (found through its `SM_<Name>.json`) into `/Game/ChillFarmGame/World/<Category>/`: the classic FBX importer (Interchange turned off for the run) so the `UCX_` hull becomes the collision, the embedded texture as `T_<Name>_BaseColor`, a material instance `MI_<Name>` of `World/Materials/M_ToonProp` with that texture, three LODs (100%, 50%, 25% of the triangles at screen sizes 1, 0.3, 0.1), Nanite off. `M_ToonProp` is made on the first run: a `BaseColor` texture parameter, roughness 1, specular 0, and the instanced static mesh usage. Python is enabled for the run only; the project does not enable the plugin.

Gotchas found on the way: the pythonscript commandlet has no static mesh editor subsystem (LODs and collision queries fail), so the script runs in the editor with `-ExecutePythonScript` and quits itself when `-unattended`; a script-made material lacks the "used with instanced static meshes" flag, which the editor would set on the fly, and the game then draws every resource with the default material (dark grey).

In the game (GenerationTest, starter set): `DA_Resource_Pine` uses `SM_PineUmbrellaA` (scale 0.7 to 1, spacing 3), `DA_Resource_Bush` `SM_BushScrubA` (0.8 to 1.2, spacing 2), `DA_Resource_Rock` `SM_RockLimestoneA` (0.5 to 1, spacing 3); the oak is still a placeholder cone. The palette props sit well together; the ground tiles were retuned to the same palette afterwards (D15 in Architecture.md).

## Adding a tree (`.claude/scripts/add-tree.ps1`)

One command takes a tree from model to game and ends with a picture of the farmer behind it. Close Unreal first.

```
pwsh -NoProfile -File .claude/scripts/add-tree.ps1 -Names Maple -Glb W:\models\Maple.glb -Style broadleaf -Height 5
```

It prepares the model, splits the crown into pads (next section), makes `MI_Maple` from the shared `M_ToonProp`, sets its rim style, imports the mesh with its LODs, checks the pad data and photographs the result. Logs, pictures and `sheet.png` go to `Saved/TestReports/add-tree/<time>/`. Without `-Glb` it re-imports trees that are already prepared (`-Names Oak,Spruce`); `-Split` cuts their crowns again; `-PicturesOnly` only takes pictures; `-StylesOnly` only applies the table. It does not make the tree grow in the world: add the mesh to a `DA_Resource_*` for that.

**Rim styles.** The rim of the see-through opening is one shader with a few shapes. `tools/tree_styles.json` gives each tree one: `broadleaf`, `needles` or `plain` (the clean edge, also for any tree that is not listed). It ends up as the `RimStyle` number on `MI_<Name>`. A new shape needs a new `OcclusionRules::ERimStyle`, its outline in `OpeningShaderCode` and `ComputeLeafRim`, its number in `ue_add_trees.py` and its name in `add-tree.ps1`, then `-run=SeeThroughSetup`.

## Tripo trees: crown pads (`tools/blender_tree_pads.py`)

A Tripo tree is one closed mesh, so the see-through effect has no crown pads to part. The split step runs after the prop mode:

1. `blender -b -P tools/blender_tree_pads.py -- <folder with SM_<Name>.blend/.json> outputs/ue/props_pads <Name ...>` sorts faces into wood and leaf by texture hue, grows 7 to 26 pads that prefer to meet in creases, closes every pad and the wood with inward caps (sunk below the leaves; caps that would still show from outside are found by drawing the tree from 50 sides and left out), tones the colours down, and writes each corner's pad centre and radius into UV2 and UV3 in `TreePadSetup.h`'s encoding. Pictures (whole, pads, opened) go to `props_pads/check/`. HoneyTree and SkeletonTree have no crown and are all wood. A new species may need an entry in `OVERRIDES`. `blender -b -P tools/blender_check_tree_caps.py -- outputs/ue/props_pads <Name ...>` then checks that no cap shows as a dark notch on the closed crown; WeepingWillow misses the limit by one speck.
2. `tools/ue_import_tree_pads.py` (same command line as the prop import; `TREE_NAMES="Oak;Spruce"` limits it) replaces the mesh and texture, keeps `MI_<Name>`, sets full-precision UVs and makes the three LODs. It never saves `M_ToonProp`. Import trees that `DA_Resource_*` spawns in a single editor process: with parallel ones, saving their textures failed on 2026-12-22.
3. `blender -b -P tools/blender_check_tree_pads.py -- outputs/ue/props_pads <Name ...>` reads the LODs back from Unreal and checks that no pad data was mixed or lost.
4. `tools/ue_spawn_tripo_trees.py` points `DA_Resource_Oak` and `DA_Resource_Pine` at the trees (`TREES_REVERT=1` undoes it).

`TreePadSetup` only bakes the tree families it knows by name and skips these. Do not add the Tripo names there: its shape rules do not fit spruces or willows and would overwrite the records. Re-importing one of these trees with `ue_import_props.py` loses the pads; run step 2 again afterwards. The files from before the split are in `W:\Dev\Hunyuan3D-2\backups\20261222_tripo_trees`.

## TRELLIS.2 trial (2026-12-05)

The same three concepts through TRELLIS.2 on the RTX 2060 Super (32 GB RAM): IgorAherne's one-click package v24 in `W:\trellis2`, 1024 cascade, seed 12345, about 20,000 faces, then the prop mode unchanged. Headless script, inputs and outputs in `W:\trellis2\trial\`; comparison sheets in `Saved/Reports/Trellis/` (not in git).

| Asset | Generate + export | Against Hunyuan3D 2.0 (about 2 minutes per asset) |
|---|---|---|
| Rock | 141 s + 25 s | Good, but lumpier; the layers follow the concept less closely and the cracks are gone |
| Pine | 152 s + 59 s | Solid crown pads instead of frayed ones; crown no deeper |
| Bush | 504 s + 115 s | Worse: flat slabs, not a mound |

Loading adds about 95 s per run. The bush filled the 8 GB card and the process reached 32 GB of private memory. TRELLIS output comes out turned 90° from the prop mode's front, and its colours snapped darker; the prop mode was not tuned for it. One seed each, judged on Workbench previews, not in the game.

Licence: this package bakes textures with nvdiffrast (non-commercial), and its own licence note says generated assets cannot be sold, so these outputs are for comparison only. Candidates for a shippable setup, neither tried: ComfyUI's native TRELLIS.2 nodes, or the andrakis fork with `TRELLIS_UV_RASTERIZER=torch` and `TRELLIS_NO_REMBG=1`.

## Steps to build the pipeline

1. Style sheet and palette for concepts; 3 test concepts (tree, rock, bush). Done: [ConceptStyle.md](ConceptStyle.md), `Art/Concepts/` (pine, bush, rock, drawn by `draw_concepts.py`).
2. `prop` mode in `blender_prep.py`: clean-up, decimation, origin and scale, collision, texture flattening; check the 3 tests in Blender. Done: `tools/blender_prep_prop.py`, see below.
3. `M_ToonProp` and the batch UE import script; the lineup level and contact sheet. Import done (`tools/ue_import_props.py`, below); the lineup level and contact sheet are still to do.
4. Manifest runner over steps 2 to 4.
5. First batch of 20, review, fix.
6. Test TRELLIS on the same 3 concepts, compare quality and speed on 8 GB, and decide what final assets are made with. Tested (above); on 2026-12-05 the user chose to stay on Hunyuan. The generator for shipping assets is still open.

## Crops

The eleven ripe crops and the four giant ones are modelled by `AssetTools/tools/blender_crops.py`, not generated: thin leaves come out badly from the generators. The drawings they follow are T-081.

`blender -b --factory-startup -P blender_crops.py -- <output folder> [Name...] [--render]` writes a mesh (`SM_<Name>.fbx`), a texture (`T_<Name>.png`) and a json for each crop, and with `--render` the pictures to judge them by. `AssetTools/tools/ue_import_crops.py` imports them (run with `ue-import.ps1 -InEditor`; all 38 came in on 2026-12-23).

Each crop has the four stages `CropBook` uses: `Seeds` (one mound shared by all crops), `<Name>_Sprout`, `<Name>_Young` and `<Name>` (ripe). The sprout and the young plant use the ripe crop's texture, named in their json, so one material serves all three. `Tomato_Young` is also the picked plant that grows again. No drawings exist for the younger stages. `--stages` renders them side by side and in a field instead of the ripe pictures.

Every model also gets two distance versions, `SM_<Name>_LOD1.fbx` and `_LOD2.fbx` (counts in the json under `lods`), built from the same shapes with fewer sides and no leaf rims; leaves are a little wider so the plant covers as much as before. The import uses these files instead of the automatic reduction in `ue_import_props.py`, which would tear the thin leaves. They were judged at 18 m and 35 m with the farming camera (55 degrees, 1920 wide), so it sets each mesh's LOD screen sizes from its bounds to swap there; giants are about three and a half times as big and swap that much further away. `--lods` renders the comparison into `lods/`; name a few crops to keep it short.

To import, close the editor and run `pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -InEditor -Script W:\Dev\Hunyuan3D-2\tools\ue_import_crops.py`. It fills `Content/ChillFarmGame/Crops`, where `CropBook` looks for the models by name, with one material and texture per crop, and checks each mesh's size, triangles and material slots against the json. Until then the game draws the crops with engine shapes.

## Farm props

The workbench, fences, workshops, lamp, campfire, market stall, mine things and bridge parts are modelled by `AssetTools/tools/blender_farm_props.py`. All 36 share one painted texture, `T_FarmProps`, and one material, `MI_FarmProps`.

`blender -b --factory-startup --python-exit-code 1 -P blender_farm_props.py -- <output folder> --render` writes them and the pictures to judge them by. To import, close the editor and run `pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -InEditor -Script W:\Dev\Hunyuan3D-2\tools\ue_import_farm_props.py`. It fills `Content/ChillFarmGame/World/Farm`, where `FarmModels` looks for them by name.
