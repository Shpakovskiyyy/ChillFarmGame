# ChillFarmGame: world architecture

This document describes the tile world foundation after the `claude/world-foundation-architecture` changes: what the game needs from it, how it is built, why each decision was made, what changed compared to `TerrainGenerationMVP`, and what comes next.

> **Status:** written and reviewed without an Unreal toolchain. The pure logic was compiled and tested outside the engine with stubbed types, but the Unreal code has **not been compiled yet**. Section 7 is the checklist to run first.

---

## 1. What the game asks of the world

The architecture is judged against the game, not against general good practice. These are the goals as stated for the project:

| Game goal | What it requires from the world code |
|---|---|
| Cozy farming, "Stardew Valley in 3D" | Tiles are the unit of gameplay: every system (planting, building, walking) talks in tile coordinates. |
| Varied terrain, not flat, no caves | Discrete elevation levels per tile (terraces), joined by slopes in some places and cliffs in others, ramps where a terrace would be cut off. Farm tiles stay flat. |
| Procedural world, player picks the farm site | Generation must produce meaningful differences between places (fertility, water, slope, distance to road) and be deterministic from a seed. |
| Player edits tiles (till, water, build) | One safe way to change a tile at runtime, and a way for visuals and other systems to react. |
| Learning project, done properly | Clear layers, testable logic, tools that explain the world (Tile Inspector). |
| Automated tests planned | Logic that runs without a level or a running game. |

---

## 2. Layers

```mermaid
flowchart TB
    subgraph Data["Data (plain C++)"]
        TD[FTileData<br/>7 bytes per tile]
        GL[FTileGridLayout<br/>tile ↔ world]
        TG[FTileGrid<br/>tiles + ApplyMutation]
        TM[FTileMutation<br/>what to change]
    end

    subgraph Gen["Generation (no world access)"]
        GC[FTileGenerationContext]
        P1[Terrain] --> P2[Biomes] --> P2b[Elevation] --> P2c[Lakes and Rivers] --> P3[Tile Types] --> P4[Terraces] --> P5[Shores] --> P6[Smoothing] --> P7[Fertility] --> P8[Slopes] --> P9[Ramps] --> P10[Roads] --> P11[Farm Sites]
    end

    subgraph Runtime["World (runtime)"]
        WG[ATileWorldGenerator]
        WS[UTileWorldSubsystem<br/>owns the live grid]
        VG[ATileVisualGrid<br/>draws chunks]
    end

    subgraph Editor["Editor module only"]
        HS[UTileHistoryEditorSubsystem]
        SS[Selection subsystem]
        TI[Tile Inspector]
    end

    WG -->|runs passes on a fresh grid| GC
    GC --> TG
    WG -->|SetGrid| WS
    WS -->|OnTilesChanged| VG
    WS -->|OnTileChanged| HS
    Gameplay[Gameplay / tools] -->|MutateTile| WS
    SS -->|world position → tile| WS
    TI --> HS
    TI --> WS
```

The rule that holds everything together: **dependencies only point down or sideways through events.** Data knows nothing about generation, generation knows nothing about the world, the world knows nothing about the editor. Whoever changes a tile does not call the systems that care; those systems subscribe.

### 2.1 Data: `FTileData`, `FTileGridLayout`, `FTileGrid`, `FTileMutation`

- `FTileData` holds only values that cannot be derived from anything else: `Type`, `Biome`, `Height` (level), `Fertility`, `Moisture`, `Flags`. Six bytes, copyable, comparable, hashable. A 512×512 map is 1.5 MB.
- `FTileGridLayout` is the only place that converts between tile coordinates and world positions. Tile `(X, Y)` covers `[X, X+1) × [Y, Y+1)` tiles from `Origin`; its top surface is at `Origin.Z + Height * LevelHeight`.
- `FTileGrid` is a plain C++ class: layout plus tiles. Reads are const; `ApplyMutation` is the only write.
- `FTileMutation` says which fields to set. Its setters, its apply code, the field diff and the field names are all generated from one macro list (`CFG_FOREACH_TILE_VALUE_FIELD`), and a `static_assert` on `sizeof(FTileData)` fails when someone adds a field without updating that list.

### 2.2 World: `UTileWorldSubsystem`

One per world (editor, PIE, game). Owns the live grid.

- `SetGrid(FTileGrid&&)` takes a generated map, `ClearWorld()` drops it.
- `MutateTile(Tile, Mutation, Context)` is the runtime edit path for gameplay and tools. It applies the change and broadcasts `OnTileChanged` (full before/after/context) and `OnTilesChanged` (coordinates, for visuals).
- `NotifyExternalChange` lets generation report changes on a grid the subsystem does not own yet, so the editor can record generation history without generation knowing the editor exists.
- `FindTileAt(WorldLocation)` answers "which tile is here" for gameplay and tools.

### 2.3 Generation: passes

`ATileWorldGenerator::GenerateWorld` builds a fresh `FTileGrid`, runs its passes on it through an `FTileGenerationContext`, then hands the grid to the subsystem and asks the visual grid to draw it.

| Pass | Reads | Writes |
|---|---|---|
| Terrain | seed | height/moisture/detail noise fields; water tiles; the water level for later passes |
| Biomes | noise fields, biome set | biome, moisture |
| Elevation | height and moisture noise, water level, biome set | height levels on top of a base level, scaled and capped per biome; water one level below the base (see D16, D17) |
| Lakes and Rivers | height noise, height levels | lakes in basins and rivers running downhill, one level below their banks (see D17) |
| Tile Types | biome rule sets | tile type |
| Terraces | height levels | height levels (no neighbours more than one level apart, no terrace smaller than `MinTerraceSize`) |
| Shores | tile types, biome set | shore tile type next to water |
| Smoothing | tile types, biome set | replaces isolated land tiles |
| Fertility | final tile types, moisture, biome set | fertility = biome base × soil factor of the tile type × moisture factor |
| Slopes | height levels, slope noise | raised corners on low tiles next to higher land where the noise is soft: runs of slope with edge and corner pieces, cliffs elsewhere (see D14) |
| Ramps | height levels, slopes | an edge slope on a flat low tile wherever a terrace would otherwise be cut off (see D13) |
| Roads | farm sites, walkability, tile types, biomes | road tiles (type Road, fertility 0) joining the best farm sites to each other and to the map edge (see D19) |
| Farm Sites | the finished map | no tiles: finds the farm sites into the context and warns when a map has too few good ones (see D19) |

Passes are `EditInlineNew`/`Instanced` objects, so each generator on a level has its own editable copies, and a new step is a new subclass. Passes only see the context: no world, no actors. Each pass gets its own random stream derived from seed + salt, so adding a pass does not reshuffle the others.

### 2.4 Visuals: `ATileVisualGrid`

Draws the subsystem's grid with one HISM component per autotile piece per chunk.

- Holds no tile data. Rebuilds everything on `RebuildAll`, and only the affected chunks (plus neighbours, because pieces depend on neighbours) on `OnTilesChanged`.
- Places each mesh so the centre of its bounds sits on the tile centre and its top is flush with the tile level, whatever the mesh pivot is.
- Components are transient. The level saves the seed and settings, not 16 000 instances; the editor module regenerates the map when a level opens.

### 2.5 Farming: crops and the day cycle

- `TileFarming` (pure rules) says which actions a tile allows now (`IsActionAllowed`: harvest a ripe crop, till grass or dirt, plant on empty farmland, water dry farmland). Tilling and watering are tile mutations; planting and harvesting change crops, not tiles. `GetAllowedActions` lists all of them in loop order for the tile wheel (`ChooseAction` is the first one).
- `UCropType` (data asset) is a crop's stages (watered nights per stage, mesh, material, scale), its harvest yield and an optional regrow stage. Its class defaults are a placeholder crop of engine shapes, used when the farmer's `StartingSeedCrop` is empty.
- `UCropSubsystem` (world subsystem) holds the planted crops as `TMap<FIntPoint, FPlantedCrop>`, next to the tile map, not inside it. It listens to `UTileWorldSubsystem`: a tile that stops being farmland loses its crop, a cleared or rebuilt map loses them all. `CropGrowth` holds the growth rules (one watered night counts one day; a dry night waits; ripe crops do not change).
- `ACropVisuals` is spawned by the crop subsystem when play begins and draws the crops with one HISM per stage look, rebuilt on `OnCropsChanged`.
- `UDayCycleSubsystem` (game and PIE worlds only) counts days. A day lasts `CFG.Farming.DayLengthSeconds` (600 by default, 0 stops the clock); `CFG.Farming.NextDay` skips the night. The night is one ordered step: crops grow from today's water, then the Watered flag is cleared on every tile in one `MutateTiles` call (`Simulation` / `Overnight`), then `OnNight` (the shipping payout, energy), then the day number goes up and `OnDayStarted` runs (the autosave, the morning summary).
- `UFarmerComponent` (on the player controller, which outlives pawns) is the farmer (D21): an `FFarmInventory` of seeds and produce per crop, the tool in hand (`FFarmToolSlot`: hand, hoe, watering can, or one crop's seeds), and energy. `FarmTools::ActionFor` gives each tool its one action (hand harvests, hoe tills, can waters, seeds plant). The controller's use action (right mouse) does the held tool's action through `PerformFarmAction`, which checks reach, the rule and the energy, then harvests into the inventory, plants a carried seed, or tills and waters. A new farm starts with 15 placeholder seeds and 100g; every night the shipping bin pays out and energy refills.
- `URadialMenuWidget` is a wheel of choices drawn in `NativePaint` (no widget blueprint), aimed by the mouse direction from the screen centre or by the right stick. Holding Tab (or the left shoulder) opens it as the tool wheel at 0.2x game speed; releasing takes the highlighted slot. `UFarmerHudWidget` draws the held tool, energy and day in the bottom-left corner. Its input is `IA_ToolWheel` and `IA_WheelAim` in `IMC_Default`; actions left unassigned on the controller are made at runtime with the same keys.
- The **tile wheel** (D22) is the same widget opened over a tile: holding the use button (right mouse) for `TileWheelHoldSeconds` (0.25 s) opens it centred on the cursor, with one slice per allowed action (harvest, till, water, and plant once per carried seed), greyed out with the reason when the tile is out of reach or the farmer too tired. An info panel above it describes the tile (`TileInfo::Describe`: surface, crop stage and watered days left, watered or dry, fertility and moisture). Releasing on a slice does it through `PerformFarmAction`; releasing in the middle cancels. A tap still uses the held tool.
- **Stations** (D23) are `AFarmStation` actors: the shipping bin, the seed stall and the bed, placed by the game mode in a row behind the home tile (the chosen farm site or the PlayerStart) unless the level has its own, on tiles marked `Occupied`. A tap on one does its first choice (ship all, buy one, sleep), a hold opens its wheel, both through `FarmStations` rules. `UShippingSubsystem` holds the bin until the night sells it; `UCropType` has `SellPrice` (25) and `SeedPrice` (10). The HUD shows money, and the morning after a night a summary of what was sold.
- `UTileWorldSubsystem::MutateTiles` applies one mutation to many tiles: one `OnTileChanged` per tile for history, one `OnTilesChanged` for all of them so visuals redraw each chunk once.

### 2.6 Editor tools

- `UTileHistoryEditorSubsystem` (editor worlds only) records every `FTileChange`. The runtime contains no history code.
- `UTileDebugSelectionEditorSubsystem` maps a click on the tile map to a tile through the layout (`ImpactPoint` pushed slightly into the surface), and draws the highlight box from the layout.
- The inspector's **Farm sites** section (`STileFarmSitesPanel`) is the prototype of the player's site selection screen (D19): the sites of the map best first, the score of the site under the selected tile part by part, an overlay (site outlines, or distance to water, distance to road or fertility around the selected tile, drawn by `UTileOverlayComponent`), and a button that picks the site as the farm.
- `STileInspectorWindow` shows the tile's current data and its history: one header per change (`#3  WorldGeneration / Shores: Next to water`) and one line per changed field (`Type: Grass -> Sand`). It polls a version number, which survives map changes without delegate bookkeeping.

### 2.7 Tests

Automation specs live in `Source/ChillFarmGame/Tests`, grouped under `ChillFarmGame.TileWorld`:

| Spec | Covers |
|---|---|
| `Data` | `FTileData` diff and field names, `FTileMutation` (only set fields, real changes only, flags), `FTileGridLayout` (index and world round trips, tile edges, negative positions, levels, bounds), `FTileGrid` |
| `Algorithms` | Terrace clamping (checked against a brute-force reference on random fields, never raises, idempotent), merging small terraces (majority level, ties, water-locked pieces), autotile resolver (every piece and rotation, map edges) |
| `BiomesAndRules` | Biome selection and blending, `FindBiome`, rule order and noise sources |
| `Generation` | Generation context, `TileGeneration::RunPasses` (order, disabled passes, all-or-nothing setup check), each pass on hand-made grids, and the full pipeline: determinism, world invariants (no steep steps, shores are sand, water on level 0...), and replaying the recorded history rebuilds the exact final world |
| `Subsystem` | `UTileWorldSubsystem` events, runtime edits, position lookup |
| `Cliffs` | Which edges get a side (raised tiles, deeper drops, map edges, chunk ranges, slopes), wall and slope piece placement for any mesh pivot |
| `Farming` | Tilling, watering and drying rules (no farmland on slopes), the use action's choice through the loop (till, plant, water, harvest), a gameplay change reaching listeners with its step |
| `Reachability` | Which neighbours can be stepped between (corner heights, slopes, water), walkable areas and land islands |
| `FarmSites` | Distance fields, which plots count as sites (flat, one level, off roads), spacing, scoring (fertility, water, room), the Roads pass (joins sites and the map edge, keeps off shores, cliffs and plots, crosses no water, deterministic) |
| `TerrainStats` | The terrain numbers: flat and raised land, cliff edges, flat areas, farm sites and non-overlapping farm plots, largest flat square, distance to the edge of a terrace |

`ChillFarmGame.Farming.Crops` covers the farming loop: growth rules (stage days, dry nights, regrow), planting and harvesting through `UCropSubsystem` (farmland only, once per tile, crops dropped with their farmland or the map), and the day cycle (watered crops grow before the land dries, one visual update per night, the placeholder crop ripens in its days to ripe).

`ChillFarmGame.Farming.Farmer` covers the farmer (D21): inventory counts, order and removal, each tool doing only its own action, the tool slots and the fallback to the hand when seeds run out, energy costs and refusing when tired, the farmer's save round trip and dropping items of missing crops, and the radial menu's direction-to-slice math, plus the tile wheel's parts (D22): the allowed actions in loop order, watered days until ripe, and the tile description (surface and slopes, crop stage or ripe, watered or dry, soil only where things grow); and money and stations (D23): only produce ships, the night pays the bin out and refills energy, spending refuses when short, the bin's, stall's and bed's choices and what they do, money in the save (older saves keep the starting money).

`ChillFarmGame.Farming.Save` covers saving (D20): which tiles a save holds (gameplay and simulation changes, not generation, not tiles back at their generated value), crops and the day, applying onto a fresh map and in the middle of play, refusing saves from another map or a newer version, and the round trip through the save game serializer.

`ChillFarmGame.Checks.FarmSites` is a check on the real thing: the game's pipeline with the GenerationTest data at the game's map size (1024 x 1024), seeds 1..12, and each must leave at least `UFarmSitePass::MinGoodSites` good sites. It also writes a top-down picture of seeds 1 and 2 (`Saved/Reports/FarmSites_Seed<N>.png`: terrain shaded by level, roads dark, sites outlined red to green).

`ChillFarmGame.Reports.TerrainStats` is not a check but a report: it runs the game's default pipeline with the GenerationTest biome data on seeds 1..12 for several `LevelStep` values and writes the numbers per seed and on average to the log and `Saved/Reports/TerrainStats.md`. Use it when tuning generation settings.

Grids in tests are written as rows of characters (`G` grass, `W` water...) with `TileTestUtils::MakeGrid`, so the expected map is readable in the test itself. Equality checks use `TileTestUtils::TestEq`, which prints both values on failure and does not depend on engine-version-specific `TestEqual` overloads.

The specs were run outside the engine against stand-in types (88 passing), and checked with mutation testing: 18 deliberate bugs, including every bug fixed in commit 1, were reintroduced one at a time and each made at least one spec fail.

The pass runner is a free function (`TileGeneration::RunPasses`) rather than a generator method, so tests and a future background generation can run passes without an actor.

---

## 3. Commit 1: targeted fixes

These fixes stand on their own; the refactor in commit 2 keeps them.

| # | Problem | Visible effect | Fix |
|---|---|---|---|
| 1 | `FTileMutationHelper::Apply` wrote the wrong field in four of seven branches | Moisture, neighbour mask, smoothing override and occupancy were never applied; fertility got overwritten with 255 | Each branch writes its own field |
| 2 | `RecalculateNeighbors` wrote the stored mask back to itself | Every tile had mask 0 and rendered as Isolated | Writes the computed mask; runs after the post process |
| 3 | `FTileNeighborResolver` tested single missing sides before pairs | Corner and InnerCorner were never produced | Decides by number of matching sides; all 256 masks checked |
| 4 | Biome scoring treated range centres as worse than edges; blend weight was ≥ 0.5 and compared against a 0–0.25 value | The second-best biome won almost everywhere | Distance is 0 inside a range; blend weight 0–0.5 compared against 0–1 noise |
| 5 | `FinalizeNavigation` existed but nothing called it | NavMesh not rebuilt for generated tiles | Called after generation; HISM cluster tree built synchronously first |
| 6 | `GetHistory` dereferenced a null `Find()` | Editor crash when clicking a tile with no history | Returns a static empty array |
| 7 | History entries had no coordinates and were never cleared | Snapshot registry keyed everything as (0,0); regenerations piled up | Coordinates filled; cleared on regeneration |
| 8 | `#include "Editor.h"` in the runtime module | Non-editor (game) builds fail | Removed |
| 9 | "Missing TileType" checks in data asset constructors | Warnings for every type on every load, regardless of asset content (constructors run before data is loaded) | Moved to `IsDataValid` |
| 10 | Viewport click: unchecked `static_cast` of the viewport client, only a rectangle test | Click on a docked tab over the viewport selected a tile | Client looked up safely; Slate's widget path under the cursor must contain the viewport widget |
| 11 | `IMPLEMENT_MODULE` in the editor module header | Duplicate symbols as soon as a second file includes it | Moved to the .cpp |
| 12 | Null/asset failures in generation and visuals | Crashes on a level that is not fully set up | Readable errors and fallbacks |

---

## 4. Commit 2: decisions and their analysis

Each entry: what it was, what it is now, why, and what it costs.

### D1. Tile data became plain values

- **Before:** `FTileData` held a `UBiomeTypeData*`, a cached neighbour mask, a smoothing override, coordinates and an occupancy bool.
- **After:** six bytes of values. Biome is `EBiomeType`; the mask is computed by the visual layer; coordinates are the array index; occupancy is a flag bit.
- **Why:** the cached mask and override were exactly the fields that went stale or were never set (bugs 1, 2, 5). A UObject pointer per tile ties tile data to the garbage collector and to asset loading, which blocks background generation and makes saving harder. Plain values can be copied into a save, compared in a test and processed on any thread.
- **Cost:** biome lookups go through `UBiomeTypeDataSet::FindBiome` (a linear search over five entries). Two biome assets with the same type would be ambiguous; `IsDataValid` on the set reports that.

### D2. One layout for all tile ↔ world math

- **Before:** `UTileDataGrid::WorldToTile`, the visual grid's chunk origin and the inspector's instance lookup each had their own convention, and visuals placed tiles at the corner while the data grid used the centre.
- **After:** `FTileGridLayout`, used by generation, visuals, selection and gameplay.
- **Why:** "which tile is under this point" needs exactly one answer once gameplay depends on it (click to till, walk to tile, place a building).
- **Cost:** the drawn world moves by half a tile compared to before (tiles now sit on their centres). Nothing in the test map depends on exact positions.

### D3. Mutations generated from one field list

- **Before:** a macro generated setters, but `Apply` and `HasAnyChange` were written by hand, which is how bug 1 happened.
- **After:** setters, apply, diff and field names all come from `CFG_FOREACH_TILE_VALUE_FIELD`. `ApplyTo` returns the fields whose value actually changed, so setting a value to itself is not recorded as a change.
- **Cost:** macros are harder to step through in a debugger. The list is short and the generated code is trivial, so this is a good trade here.

### D4. `UTileWorldSubsystem` owns the live map

- **Before:** the grid was a subobject of the generator actor, and the generator called the visual grid and the history directly.
- **After:** a world subsystem owns the grid and broadcasts changes; visuals and history subscribe.
- **Why:** gameplay will change tiles from many places (player controller, tools, crops, weather). If each caller had to remember to update visuals, navigation, history and saves, one would eventually forget. With events, a new system just subscribes.
- **Cost:** control flow is less explicit: to see what happens after a change you look for subscribers, not at the call site.

### D5. History moved to the editor module

- **Before:** `UTileMutationHistorySubsystem` lived in the runtime module (guarded by `IsEditorWorld`), and included `Editor.h`.
- **After:** the runtime broadcasts changes; `UTileHistoryEditorSubsystem` in the editor module records them. During generation the change is only built when somebody listens.
- **Why:** this answers "how do I keep editor code out of gameplay code without `#if` everywhere": the runtime exposes an event, the editor subscribes. The game build contains no history code and pays nothing for it.
- **Cost:** history exists only in editor worlds (not in PIE). That matches the use: the inspector is an edit-time tool.

### D6. Generation as a list of passes

- **Before:** one generator function plus a post-processor class with fixed steps.
- **After:** instanced pass objects run in order on an `FTileGenerationContext`.
- **Why:** the planned features are all new passes: ramps, rivers, roads, resources, farm site scoring, site validation. Each pass is small, has its own settings, can be disabled to see its effect, and can be tested alone.
- **Cost:** noise settings moved from the generator to the Terrain pass. The test map never changed them, so nothing is lost there; if another level did, re-enter the values on its Terrain pass.

### D7. Generation does not touch the world

- **Why:** determinism (same seed, same map, tested), tests without a level, and later background generation for larger maps. Only the generator actor bridges between the pure pipeline and the world.
- **Cost:** passes cannot query the level (for example, hand-placed landmarks). When that is needed, pass the data in through the context.

### D8. Elevation levels and the Terraces pass

- **Before:** no elevation.
- **After:** `Height` level per tile from the height noise (`MaxLevel`; since D16 the Elevation pass assigns it per biome, default cap 4), and a pass that cuts slopes so direct neighbours differ by at most one level. The algorithm is a two-sweep clamp, O(tiles), checked against brute force on 300 random grids.
- **Why:** Stardew-style terrain is discrete terraces with cliffs, not smooth hills; farm tiles must be flat.
- **Cost:** with `MaxLevel > 0` tiles are drawn at their height; the sides are drawn by D12. The PlayerStart is placed by hand, so the game mode stands the pawn in the middle of the tile under it, on that tile's level.

### D9. Smoothing does something now

- **Before:** acted only on a `SmoothingOverride` that nothing set.
- **After:** isolated land tiles (at most one same-type direct neighbour) take the biome's `SmoothingOverrides` entry, or the most common neighbour type. Water and shore tiles are left alone.
- **Cost:** generated maps look different from before (fewer single-tile specks). Disable the pass to compare.

### D10. Visuals redraw by chunk and do not depend on mesh pivots

- **Before:** full regeneration only; instances placed by corner; tile lookup through a hand-maintained `InstanceToTile` map that was never cleared or saved.
- **After:** chunk rebuilds on change (with neighbours), placement from mesh bounds, selection through the layout. `InstanceToTile` is gone, together with its stale-pointer and "(0,0) after reopening the map" problems.
- **Cost:** rebuilding a whole chunk for one changed tile is more work than updating one instance. At 64×64 tiles per chunk it is a few milliseconds and happens on a click, not every frame. If it ever shows up in a profile, lower `ChunkSize` or update instances in place.

### D11. The map is regenerated, not saved

- **Why:** a 128×128 map takes milliseconds to generate; saving 16 000 HISM instances in the level made it heavy and fragile (and `InstanceToTile` was not saved with them). Seed + settings is the source of truth.
- **Cost:** editor load runs generation once. Turn off `bGenerateWhenLevelOpens` on a generator to skip it.

### D12. Cliffs are stretched walls, derived from heights

- **Before:** terraces were floating plates.
- **After:** `TileCliffs` finds every edge where a tile is higher than its neighbour (the map edge counts as level 0) and the visual grid draws one wall per edge with `CliffMesh` from the visual set, stretched from the mesh bounds into the drop. One instanced component per chunk. A wall belongs to the high tile and sits just inside its edge, so it is rebuilt with that tile. The autotile mask treats a same-type neighbour on another level as different, so surfaces get edges along cliffs.
- **Why:** smallest step that makes elevation readable and blocks walking up a level, with no new art: any mesh works, a cube is fine. Visual only, so it can never disagree with the data.
- **Cost:** a tall drop stretches one wall, so a textured cliff material would stretch too. Corners are plain overlaps, not shaped pieces. The dual-grid evaluation (roadmap step 1) still decides the final look; this version can be replaced inside `ATileVisualGrid` without touching data or passes.

### D13. Ramps are a tile field, placed until every island can be walked

- **Before:** terraces were cut off from each other by cliffs; nothing guaranteed the player could reach them.
- **After:** a ramp is an edge slope (see D14): the two corners of the tile's edge towards the higher terrace are raised. `TileReachability` defines walking from the data alone (D14). The Ramps pass (last in the pipeline) labels the walkable areas, starts from the largest area of every land island and keeps placing a ramp (on a flat low tile with ground on its own level behind it, rising into a terrace whose edge is exactly one level up) between a reached and an unreached area, picking among valid places with the seed. After the Slopes pass it only has to cut into the cliffs that are left. Farmland cannot be made on a slope.
- **Why:** a ramp is terrain, like height, so it lives in the tile data, is recorded in the history and is visible in the Inspector. Reachability is checked on data, so it is tested without navmesh or physics.
- **Cost:** a slope rises one level over one tile. With the test map's 100-unit tiles and levels that is 45°, so the character's walkable floor angle and the navmesh's `AgentMaxSlope` are raised to 50°, and the navmesh step height to 45 (Recast warns, and leaves holes on steep slopes, when the step is too low for the slope). Gentler slopes over two tiles would need more data per tile. Islands that only water separates stay apart until bridges exist.

### D14. Slopes are raised tile corners, mixed with cliffs by noise

- **Before:** every change of level was a cliff, broken only by single ramp tiles (D13, first version).
- **After:** `FTileData::Slope` (replacing `Ramp`, still seven bytes per tile) is a bitmask of `ETileCorner`: the corners that are one level above the tile's `Height`. Two corners of one edge make an edge slope, one corner an outer corner, three corners an inner corner (`TileData::GetSlopeShape`); opposite corners are never generated. The Slopes pass raises a corner of a low tile when a tile around that corner is land one level higher and a Perlin noise sampled at the corner is below `SlopeAmount`. All tiles around a corner read the same noise, so their surfaces agree at that corner. Tiles that would get opposite or all four corners (one-tile valleys) stay flat.
  - Walking (`TileReachability::CanStep`): two neighbours connect when their surfaces meet at the same height at one or both ends of the edge they share. Flat tiles on one level always meet; a slope meets the ground it rises to; flat tiles a level apart do not. One end is enough on purpose: beside the foot of a ramp, or where a slope runs out into a cliff, the drop next to the shared corner is lower than a step.
  - Cliffs (`TileCliffs::CollectFaces`): on every edge the side reaches from the lower of the tile's two corners down to the lower of the neighbour's. Where a slope runs out into a cliff, the higher ground's side reaches to the slope's low corner and its lower part is hidden inside the slope. A slope above lower flat ground draws no side: slope pieces must be solid and close their own sides.
  - Drawing: the visual set has a mesh slot per shape (`SlopeEdgeMesh`, `SlopeOuterCornerMesh`, `SlopeInnerCornerMesh`) and which way each faces in its own space. Pieces are stretched to one tile by one level and turned with `TileCliffs::MakeSlopePieceTransform`, in the tile type's material. Fallbacks while slots are empty: an edge tilts the tile mesh (sides stay open), an inner corner is drawn as two edge pieces (solid, no gaps), an outer corner is drawn flat on its level.
- **Why:** terraces read as hills in some places and as walls in others, and much more of the land can be walked without detours. Working on corners (marching squares) gives straight runs, inside and outside corners from one rule, and keeps the surfaces of neighbours consistent by construction.
- **Cost:** the test project has only the edge piece (`SM_Ramp`). Until corner meshes exist, diagonal runs of slope look like a sawtooth (flat outer corners between wedges). Corner meshes must be solid and fit a 1 × 1 × 1 box: the outer corner is a tetrahedron whose base is the half of the square on the raised corner's side (cut along the diagonal between the two neighbouring corners) and whose tip is one level above the raised corner; the inner corner is the full box with the top corner above the low corner cut off, by the plane through the two neighbouring top corners and the low corner's bottom.

### D15. Toon look is one post-process material

- **Before:** default lit shading; tiles were flat colours with soft lighting.
- **After:** `M_PP_Toon` (`Content/ChillFarmGame/Rendering`), used through `MI_PP_Toon` on the level's unbound post-process volume. A Custom node splits light into three flat bands: lit where the surface faces the sun, a mid tone where it faces away (slopes), and a coloured shadow on walls and in cast shadows. The sun direction comes from the sky atmosphere's light, so moving the sun moves the bands. Cast shadows are found as lit scene colour divided by base colour under a low threshold. Sky and surfaces without base colour pass through. Because the toon image replaces the scene's own height fog on the ground, the material adds its own distance haze (`HazeColor`, `HazeStart`, `HazeEnd`, `HazeMax`), in the same colour as the height fog that tints the sky. Every value is a parameter on the instance (`ShadowColor`, `LitColor`, `MidMix`, thresholds, haze, `Strength`).
- **Why:** first step towards the stylised look (soft toon light, coloured shadows, flat colour, in the spirit of Caravan SandWitch). One material covers tiles, cliffs, slopes, props and characters without touching their own materials, and it can be switched off with `Strength` 0.
- **Cost:** a post-process cannot tell materials apart, so every surface gets the same bands. The scene-colour ratio alone was unreliable (specular made rock fall into shadow before grass), which is why the bands come from the surface direction. Next step: a toon surface material, if per-material control is needed. Only GenerationTest has the volume and the atmosphere set-up so far.
- **Palette:** the tile materials were pure primaries (fully saturated green and orange). They now share a warm, dusty palette, in sRGB: grass 128,168,84; dirt 168,106,66; sand 228,200,146; rock 156,146,132; water 72,158,168; farmland 122,80,54 (watered 86,58,44). Cliff walls have their own `MI_Cliff` (150,118,92) instead of reusing rock. The `Param` vector on each `MI_*` is linear, so convert from sRGB when changing it.
- **Atmosphere (GenerationTest):** a warm sun (colour 255,238,214, 8 lux, pitch -42, drives the sky atmosphere), a real-time sky light, and height fog in the haze colour (sRGB 222,216,200; density 0.02, height falloff 0.4, max opacity 0.7) with a warm glow towards the sun. The falloff keeps the fog near the ground, so the sky stays blue above a hazy horizon. A dim sun (3 lux, as before) made the sky render overcast grey.
- **Art direction (planned):** the landscape stays simple: flat-coloured tiles, plain cliffs and slopes, no detail texture, so the map reads at a glance. Everything placed on it (characters, crops, trees, rocks, buildings, props) is toon-styled with more shape and character, so objects stand out against the calm ground.


### D16. Elevation is assigned per biome, after the biomes

- **Before:** the Terrain pass cut the height noise into levels with one global `MaxLevel` (default 0, so new maps were flat) and `LevelStep`, before biomes existed. Plains and mountains got the same elevation.
- **After:** a new Elevation pass runs right after Biomes. The height above water is multiplied by the biome's `ElevationScale`, cut into levels of `LevelStep`, and capped by the biome's `MaxLevel` and the pass's `MaxLevel` (default 4). Between two biomes the scale and the cap are blended with the same weights that choose between the biomes, so elevation changes gradually instead of jumping where the dithered border runs; the Terraces pass then limits steps to one level. Without a biome set the scale is 1. Test values: plains 0.5 / 1, forest 0.8 / 2, desert 1.0 / 2, mountains 1.4 / 4.
- Placed generators keep their own copy of the pass list, so a pass added to the default pipeline later was silently missing from saved levels (this is why GenerationTest stayed flat). `ATileWorldGenerator::PostLoad` now adds every missing default pass in its pipeline position and logs it. Passes are switched off with their Enabled flag, so adding a missing one never undoes a choice.
- **Why:** a farm game wants flat land to farm next to hills worth looking at. Elevation belongs to the biome like fertility does, and the setting lives on the biome asset where the rest of the biome is tuned.
- **Cost:** the Elevation pass reads the biome blend again instead of storing it; cheap at this map size. The global `MaxLevel` moved from Terrain to Elevation, so a value saved on a level's Terrain pass is dropped. Measured with the terrain report (128 × 128, 12 seeds, `LevelStep` 0.15): 92% of land flat, 37% raised, about 36 non-overlapping 12 × 12 farm plots per map (fewest 20), flat tiles on average 4.7 tiles from a terrace edge (terraces roughly 9 wide), 23 ramp tiles. 0.10 gives more, narrower terraces (63% raised, 23 plots); 0.20 flatter maps (29% raised, 44 plots). 0.15 stays.
- **Small terraces:** the numbers showed about 130 flat areas per map, many of them a few tiles: specks of a level that break up the land and each need a ramp. The Terraces pass now merges every terrace smaller than `MinTerraceSize` (12 tiles) into the level most of its surroundings have (`TileAlgorithms::MergeSmallAreas`), alternating with the step clamp until both are settled; pieces that only water surrounds stay. Result at 0.15: 99 flat areas, 7.5 ramp tiles instead of 23, 38 farm plots (fewest 24 instead of 20), 875 cliff edges instead of 934. The full-pipeline spec checks that no terrace below the minimum is left.
- **Open:** "Farm sites" (flat areas that hold a plot) is too coarse: one big plain counts once. Roadmap step 4 replaces it with scored sites (done, D19; the report keeps the old number as "Flat areas holding a plot").

### D17. Lakes and rivers follow the land, below a base level

- **Before:** water was every tile whose height noise was under one threshold, all on level 0, flush with its shore. No rivers.
- **After:**
  - The ground has a base level (`UElevationPass::BaseLevel`, 2): land starts there, and water sits one level below, so banks are a small cliff or slope down to the water and there is room below the ground for valleys (Trello #29).
  - A Lakes and Rivers pass runs after Elevation. A priority flood over the height noise, from the map edge and the existing water, gives every tile the lowest height at which water on it could run off and where it runs to. Groups of tiles filled at least `MinLakeDepth` (0.02) above the ground and at least `MinLakeSize` (16) big become lakes, at any height, one level below their lowest bank.
  - Rivers start on high land away from the map edge (picked by the seed, `MinSourceSpacing` apart, `RiverDensity` of them per 128 × 128 tiles so bigger maps get more; a candidate whose river would be shorter than `MinRiverLength` is skipped and the next one tried), follow the run-off directions to a lake, the sea or the map edge, and sit one level below their banks, never rising downstream and never above a bank. They widen by one tile every `WidenEvery` tiles and where rivers join, up to `MaxRiverWidth`. Where a river drops faster than the land, the Terraces pass cuts the banks into stepped valley walls.
  - `ATileWorldGenerator` logs a pass it adds to a saved level with "Save the level to keep it": the fix-up runs during loading, so it does not mark the level as changed by itself.
- **Water cannot be walked on:** the visual grid puts an invisible box over every water tile, from the water up three levels, that blocks only characters (`ECC_Pawn`). Clicks, the camera and the Inspector trace through to the water surface, and the navmesh treats the boxes as obstacles. From a bank the box rises two levels above the ground, too high to step or jump over. Checked in PIE: a character dropped over land stands on the ground, one dropped over a lake stops on the box, not on the water.
- **Measured** (terrain report, 12 seeds): about 424 lake tiles and 176 river tiles per 128 × 128 map; farm plots 31 on average (fewest 21) instead of 38, because water takes land. Shallower lake thresholds (0.01, 0.005) mostly add marshy fringes, so 0.02 stays.
- **Measured at 1024 × 1024** (12 seeds, after river density): about 44 800 lake tiles and 14 500 river tiles per map (237 before rivers scaled with the area), 2031 farm plots on average (fewest 1929, 2254 before: rivers take land and split flat areas, so farm sites rise from 176 to 237). Generation takes about 3.5 s per map.
- **Why:** water that follows the shape of the land is what makes a map readable and gives farm sites something to be near. Depth below the banks is the look of the reference style and the start of valleys.
- **Cost:** rivers may cut land in two; crossings are left to bridges (the player decides when). Rivers are carved on the generation grid, so their banks follow tile steps.
### D18. Crops live next to the tile map, the night is one ordered step

- **Before:** tilling and watering only; `ACropBase` was an unused actor stub, and nothing cleared the Watered flag.
- **After:** crops are entries in `UCropSubsystem` keyed by tile, pointing at a `UCropType` asset; one HISM actor draws them all. `UDayCycleSubsystem` runs the night: grow, dry, next day. `ACropBase` is removed. The default map is 1024 × 1024 (`GridSizeX/Y`), the size tests and reports use from now on.
- **Why:** a crop has state a tile does not (type, age) and most tiles never hold one, so keeping it out of the 7-byte `FTileData` keeps the grid cheap and copyable. One actor per crop would cost a tick, a scene component and a draw call each; data plus instancing costs almost nothing. The night is explicit rather than a set of listeners to `OnDayStarted` because its order matters: if the land dried first, no crop would ever grow.
- **Cost:** crop visuals rebuild every instance on any change, which is fine for hundreds of crops and must become per-instance updates for very large fields. Crops hold a pointer to their type, so the save stores the asset path (D20). Harvests only log and show a message until there is an inventory. Drying scans the whole grid once per night (about a million tiles at 1024 × 1024, a few milliseconds).


### D19. Farm sites are derived, scored and checked; roads join the best ones

- **Before:** nothing said where a farm could go beyond "a flat area big enough"; no roads.
- **After:**
  - **Sites** (`TileFarmSites`, plain C++): a site is a `PlotSize` square (16 by default) of flat land on one level, off roads. `FindSites` labels flat areas, finds every square that fits (the "largest square ending here" table, now shared with `TileTerrainStats`), and scores it 0..100 from four weighted parts: fertility (mean of the plot, from a summed-area table), water (distance from the plot's edge to the nearest water, full at `WaterNear`, nothing at `WaterFar`), road (the same for roads) and room (size of the flat area around it). It keeps the best plots that are at least `MinSpacing` apart, so sites are different places, not one plain counted many times. `GoodScore` (60) says which are good. Distances come from breadth-first distance fields that start from every water or road tile at once.
  - **Settings** (`FFarmSiteSettings`) live on the generator, not on a pass: the Roads and Farm Sites passes, the inspector and the game mode all need the same definition, and the context carries a copy to the passes.
  - **Roads** (`URoadPass`, after Ramps): finds the sites, takes the best `NumConnectedSites` (8) and, best first, joins each one with A* to the roads already laid. The first site, and any site no road can reach (an island, the far side of a river), gets its own road to the map edge. A road steps only where a character can (`TileReachability::CanStep`: slopes and ramps yes, cliffs and water no), stays off tiles next to water (shores stay sand), ends beside a plot instead of on it, and costs more on sand, rock, slopes, in forest and mountains and on other sites' plots. Before searching, the pass labels the areas a road can move within, so it never starts a search that can only fail after visiting the whole map. Road is a new tile type (`ETileType::Road`, appended so saved values keep their meaning) with no fertility; height and slope stay, so a road on a ramp is drawn as a ramp in the road material (`MI_Road`, `DA_Tile_Road`).
  - **Check** (`UFarmSitePass`, last): finds the sites of the finished map into the context (the generator logs how many and how good) and warns when there are fewer than `MinGoodSites` (8) good ones. `ChillFarmGame.Checks.FarmSites` turns that into a test over seeds 1..12 at 1024 x 1024.
  - **Choosing:** the inspector's Farm sites section lists the sites, explains a site's score, draws the sites and the fields, and picks the site under the selected tile as the farm (`ATileWorldGenerator::ChosenFarmSite`, undoable, saved with the level). The game mode starts the player in the middle of the chosen site, and falls back to the PlayerStart with a warning when the plot is no longer flat land (another seed or other settings).
- **Why:** "procedural world, player picks the farm site" needs places that really differ and a way to see why. Sites, distances and scores are derived from the tiles, like walkability, so they are worked out again when needed and can never go stale; nothing new is stored per tile except the road type. Roads give the map a structure to read and make "distance to road" a real factor. A check over many seeds at the real size is what turns "every map has a good farm" into a promise rather than a hope.
- **Measured at 1024 x 1024** (seeds 1..12, GenerationTest data): 233 to 263 sites per map, 46 to 94 good ones (the check asks for 8), best score 78 to 80, 2000 to 4300 road tiles. Generation still takes about 3.4 s per map with both passes. In the terrain report the hardest variant, narrow terraces (`LevelStep` 0.10), still leaves at least 19 good sites per map (125 sites on average); flatter maps (0.20) leave 60 or more.
- **Cost:** the site search runs up to three times per map (Roads, Farm Sites, and the inspector when it is open), each a few breadth-first passes over the grid; cheap next to the rest of generation. A failed check only warns: the generator does not repair a map with too few sites (flattening land, or retrying with another seed, would break "same seed, same map"). Roads join only the best sites and run one tile wide on the grid, so they turn in steps; without bridges a river ends a road. Field overlays draw a window of about 100 x 100 tiles around the selection, because a million patches rebuilt every frame would be too slow.

### D20. A save is the generated map's fingerprint plus what changed on it

- **Before:** nothing was saved; every Play started a new farm.
- **After:**
  - `UFarmSaveGame` (a `USaveGame`) holds the map's identity (seed, size, a CRC of the tiles as generation left them), the tiles that differ from generation (full `FTileData` each), the crops (tile, crop asset path, growth state), the day and time, and the player's transform. Tagged properties, enums by name, a `Version` that refuses saves from a newer game.
  - `UFarmSaveSubsystem` (game and PIE worlds) listens to `OnTileChanged`. The first time anything but generation changes a tile, it remembers the tile's `Before` value: that is its generated value. A save is every remembered tile whose current value differs, so a tile watered and dried overnight is not saved, and no second copy of the map is kept.
  - Loading never regenerates. `Apply` checks the size and hash, drops all crops, then in one `MutateTiles` batch (source `SaveGame`, step `Load`) sets every remembered tile back to its generated value and every saved tile to its saved value, then restores the crops (`UCropSubsystem::RestoreCrop`, stage clamped to the asset) and the clock (`UDayCycleSubsystem::RestoreTime`). The same code loads at the start of play and in the middle of it, and visuals follow through the usual events.
  - The game mode loads the default slot (`Farm`) right after generation, before the player spawns, and spawns the player where they saved. The game saves every morning. Console: `CFG.Save.Save [Slot]`, `CFG.Save.Load [Slot]`, `CFG.Save.Delete [Slot]`; `CFG.Save.Autosave` and `CFG.Save.LoadOnStart` switch the automatic parts off.
- **Why:** the map is a function of the seed and the settings (D11, guarded by the determinism spec), so only what the player added needs storing: a few kilobytes instead of 7 MB. Saving the resulting tiles rather than a replay of every action keeps loading independent of gameplay rules that change later (a replay would re-run tilling rules and growth). The hash makes "this save belongs to this map" a check instead of a hope: a save is never pasted onto other terrain.
- **Cost:** any change to generation code or settings that changes the map makes old saves unloadable (they are refused with a warning, not corrupted). That is the right failure while generation is still changing; once it settles, a migration could re-apply only tiles whose generated value is unchanged. Hashing the map takes a few milliseconds per generation at 1024 x 1024. The chosen farm site is still a level setting, not part of the save, until the in-game site selection exists.

---

### D21. The farmer carries a crop-keyed inventory and picks tools on a radial wheel

- **Before:** one use action guessed what to do from the tile (harvest, till, plant, water, in that order); seeds were endless, harvests only logged a message.
- **After:**
  - Items are not assets of their own yet: an item is a kind (`Seed`, `Produce`) and a crop type. `FFarmInventory` counts them per stack, keeps stacks in pickup order (so the wheel's slots do not jump around) and removes all-or-nothing. Tools are always carried and are an enum, not items.
  - `UFarmerComponent` on the player controller holds the inventory, the selected `FFarmToolSlot` and energy. The use action does only the held tool's action (`FarmTools::ActionFor` on top of `TileFarming::IsActionAllowed`); `PerformFarmAction` is the one place that does a farming action, so the tile wheel can call it too. Every action costs energy (till 4, water 2, plant 1, harvest 1 of 100); with too little left the action is refused with a message. Energy refills each morning until there is a bed.
  - The tool wheel is `URadialMenuWidget`: slices drawn as custom vertices, slice 0 straight up and clockwise (`RadialMenu::IndexFromDirection`, a pure function), a dead zone that keeps the last highlight, and a label, a short detail and a description per slice. While it is open the controller sets global time dilation to `WheelTimeDilation` (0.2), centres the cursor and blocks walking and tool use; on release it takes the highlighted slot, puts the cursor back and restores the speed.
  - The save holds the farmer (`FSavedFarmer`: item stacks with crop asset paths, energy, selected tool). Saves without it (`bHasFarmer` false) leave the farmer as it is.
- **Why:** an explicit tool makes every click predictable, and the radial wheel picks one of a handful of tools faster than a hotbar while keeping the screen clear. Keying items by crop type lets the placeholder crop work without any item assets; a `UItemType` asset can replace the pair when items exist that are not crops (fertiliser, tools to buy). The farmer lives on the controller and not the pawn, because the pawn is respawned on load.
- **Cost:** no icons yet: slices show text until crops get seed and produce icons. Slow motion is global time dilation, so it also slows anything else that runs on game time. The wheel's input is `IA_ToolWheel` (Tab, left shoulder) and `IA_WheelAim` (right stick, Axis2D) in `IMC_Default`, assigned on `BP_CFG_PlayerController`; the controller still makes the same actions in code when they are unassigned.

### D22. A held use button opens a tile wheel with the tile's actions and what is known about it

- **Before:** the only way to act on a tile was the held tool; nothing told the player how far a crop was from ripe, whether the land was watered, or how fertile it was.
- **After:**
  - The use button is a tap or a hold: pressed, it starts a `TileWheelHoldSeconds` timer; released before it fires, the held tool is used (on release, not on press); when it fires, the tile wheel opens on the tile under the cursor and the release picks the highlighted slice.
  - The slices come from `TileFarming::GetAllowedActions`, asked with "any seed" so planting is offered once per carried, plantable seed. Each slice names the action, its energy cost (and seed count for planting) and a description. Out of reach or too tired, slices stay but are disabled with the reason, so the wheel still works as an inspector from a distance.
  - `TileInfo::Describe` is pure text from the tile and its crop; `CropGrowth::DaysUntilRipe` counts the watered nights left. The widget draws it as a panel above the wheel (`SetInfo`) and centres the wheel on the cursor (`CenterOnCursor`, kept on screen), so it opens over the tile it is about. With no actions it shows "Nothing to do here" under the panel.
  - Both wheels share the slow motion and block walking; the controller tracks which one is open, and the right stick aims whichever it is.
- **Why:** a hold on the same button keeps the controls to two mouse buttons and one key, and the tap stays as fast as before. Showing disabled actions with a reason teaches the rules (no farmland on slopes, out of reach, tired) instead of silently doing nothing.
- **Cost:** a tap now acts on release, a fraction of a second later than before. The wheel opens wherever the cursor is, but the tile itself is not highlighted in the world yet.

### D23. Money, a shipping bin paid out at night, a seed stall and a bed

- **Before:** harvests piled up in the inventory, seeds could not be bought, and a day only ended when the clock ran out or with a console command.
- **After:**
  - Money lives on `UFarmerComponent` (100 to start) and in its save (`FSavedFarmer::Money`, -1 in older saves, which keep the starting money). Crops have a `SellPrice` and a `SeedPrice`.
  - `UShippingSubsystem` holds what was put in the bin, as an `FFarmInventory`; only produce ships. The day cycle got an `OnNight` step after growth and drying and before the day number goes up: the farmer sells the bin there (`RunNight`) and refills energy, so the morning's autosave already has the money and an empty bin. The bin's contents are saved with the farm for a save made during the day.
  - `AFarmStation` is one actor class with a kind (shipping bin, seed stall, bed) and engine-shape looks. Its rules are `FarmStations` functions on an `FStationContext` (farmer, shipping, day cycle), so they are tested without a world: the bin offers "Ship all" and one choice per produce, the stall one and five of each seed it sells (disabled when the money is short), the bed "Sleep", which runs the night at once. The controller sends a tap or a hold on a station to them, with the same reach check as tiles; the wheel shows the station's info (bin value, money, day and energy).
  - The game mode places the three stations near the home tile on flat dry land, nearest to a fixed offset, and marks their tiles `Occupied` so nothing is tilled under them. The spots depend only on the map and the home tile, so a loaded farm gets them in the same places; stations placed in the level by hand are used instead.
  - The morning after any night (bed or clock) the HUD shows the day and what was sold.
- **Why:** selling overnight instead of on the spot gives the day a rhythm (harvest, ship, sleep, see the result) and makes the night the one place money arrives, next to the save. Keeping the rules out of the actor keeps them testable and lets real art replace the shapes without touching them. One station class is enough while the three differ only in their choices.
- **Cost:** stations are spawned at runtime, so they are not visible in the editor until a level places them by hand. There is no passing out when the clock runs out late, no prices that change, and the stall sells only what its `StallSeeds` list (empty: the placeholder crop).

## 5. What I deliberately did not change

- **Rendering technology.** HISM stays. Whether to move to one generated mesh per chunk depends on cliffs and map size, which are not decided yet. The visual grid is the only class that would change.
- **Data assets.** Property names that existing assets or the test map use were kept (`WorldSeed`, `GridSizeX/Y`, `GridTileSize`, `BiomeDataSet`, `DefaultTileGenerationRuleSet`, `TilesVisualSet`). Unused biome properties are kept under an "Unused" category so asset values survive.
- **Gameplay classes.** Player controller, character, crops and game mode keep their behaviour; the game mode still waits for `OnTerrainGenerated` before spawning the player.

---

## 6. Migration notes

When you open the project after these commits:

1. **Compile.** Expect a handful of compile errors at most; see section 7.
2. **First map open:** the log may warn that class `TileDataGrid` or `TileWorldPostProcessor` cannot be found. Those were subobjects of the old generator saved in the level. Save the map once and the warnings go away.
3. **Generator details panel:** noise settings are now under Passes → Terrain. Water level is there too.
4. **Asset warnings:** run Validate Assets on `Content/ChillFarmGame/GenerationTest`. The new validation reports real problems (empty rule sets, impossible noise ranges, missing tile visuals, duplicate biome types). The "saved with empty engine version" warnings are separate: re-save those assets in 5.7.
5. **Elevation:** set Terrain → Max Level to 3 or 4 to see terraces in the inspector (Height level) and in the viewport.

---

## 7. Verification checklist

Nothing below was possible without an Unreal toolchain.

1. Build `ChillFarmGameEditor` (Development Editor). Fix anything the compiler finds; the most likely spots are engine API signatures in `TileVisualGrid.cpp`, `ViewportMouseClickNotifier.cpp` and `STileInspectorWindow.cpp`.
2. Session Frontend → Automation → run `ChillFarmGame.TileWorld` (166 specs, see section 2.6; the terrain report runs separately).
3. Open the test map: the world appears without pressing Generate.
4. Click a tile: yellow box on that tile, inspector shows type/biome/fertility/moisture and readable history.
5. Click inside the Tile Inspector tab while it overlaps the viewport: nothing gets selected.
6. Play in editor: the character spawns and click-to-move works across the map (NavMesh covers the tiles; press `P` in the viewport to see it).
7. Validate Assets on the generation data.

---

## 8. Roadmap

Ordered so each step is visible and testable on its own, and nothing already working is thrown away.

1. **Cliffs and slopes.** First versions done (D12, D14): stretched walls per edge, corner-based slopes mixed in by noise. Missing: outer and inner corner meshes (D14 says what they must look like). Still to evaluate for the final look: Evaluate the dual grid: the visual grid is offset by half a tile and each visual tile reads its four corners (marching squares), which needs about six shapes instead of the current 8-neighbour piece set and handles both surface transitions and cliffs. The neighbour mask must also treat a same-type neighbour at another level as different.
2. **Ramps and reachability.** Done (D13, D14): slopes join much of the land, and the Ramps pass joins every remaining terrace to the rest of its island. Once roads exist, start the flood fill from the road instead of the largest area.
3. **Water and valleys.** First version done (D17): base level 2, lakes in basins at any height, rivers downhill one level below their banks. Still to do: valleys and canyons as their own feature (carved below the base, not only around rivers), and bridges.
4. **Roads and farm sites.** First version done (D19): distance fields, scored and spaced farm sites, an A* Roads pass joining the best sites and the map edge, a Farm Sites pass and a check over 12 seeds at 1024 x 1024, and the inspector's Farm sites section, where the farm is picked and where play then starts. Next: a site selection screen in the game itself (the same data, shown to the player before the first day), bridges so roads can cross rivers, wider roads (they are one tile wide now; main roads two to three tiles, small paths one), roads that also join villages and points of interest once those exist, and smoother road curves.
5. **Villages and points of interest (planned).** Villages placed by generation like farm sites (scored places near roads and water, spaced apart), with buildings, shops and shopkeepers (NPCs with a home, a shop and opening hours). Roads join the villages and the farm. Buildings and NPCs are sparse objects keyed by tile, like crops, never inside `FTileData`.
6. **Gameplay edits.** Tilling, watering, planting, growth and harvest are in (`TileFarming`, `UCropSubsystem`, `UDayCycleSubsystem`, right mouse, D18). The farmer's inventory, tools, energy and the radial tool wheel are in (D21). The tile wheel with tile and crop info is in (D22). Money, the shipping bin, the seed stall and the bed are in (D23). Next: crop assets with real art and icons, more crops in the stall, then building. All through `UTileWorldSubsystem::MutateTile` with `ETileMutationSource::Gameplay`. Keep crops, buildings and items out of `FTileData`: they are sparse objects keyed by tile coordinate in their own systems, which listen to tile changes.
7. **Saving.** First version done (D20): the generated map's hash plus the tiles that differ from it, crops, day and player, autosaved every morning and loaded when play starts. The farmer's inventory, energy and tool are saved too (D21). Next: the chosen farm site in the save once it exists at runtime, several slots in a menu, and a migration for saves when generation changes (re-apply tiles whose generated value did not change).
8. **Scale.** The target is a big world with high mountains: larger maps, higher per-biome `MaxLevel` for mountains, tuned with the terrain report at the real map size once generation is complete.
   - **Measured at 1024 x 1024** (seed 5, standalone game, Ryzen 5 3600, 2026-11-27; the log now prints `Pass times` and the visual grid's `Drew ...` line):
     - Generation passes: 2.7 s in all (Terraces 0.51, Elevation 0.33, Roads 0.33, Biomes 0.26, Water 0.25, the rest under 0.25 each).
     - Visuals: 19.1 s to build 256 chunks, 7,579 HISM components, 1.32 million instances; every level open and every Play waits 22.5 s.
     - Navmesh: 59 s to build after the level opens in the editor.
     - Running: 15.4 ms per frame (about 65 fps), bound by the render thread (15.4 ms; game thread 2.4 ms, GPU 10.4 ms), about 4,300 draw calls and 550,000 primitives a frame.
     - Memory: 11.3 GB for the game process. Most likely the per-instance collision bodies of 1.3 million instances (every tile, cliff and slope piece blocks), plus the HISM trees.
   - **Chunk streaming (done):** `ATileVisualGrid` draws only the chunks within `StreamRadius` (8,000 units) of a focus: the player's pawn in a game (the PlayerStart before it spawns), the level viewport's camera in the editor (pushed every frame by `UTileStreamingEditorSubsystem`, since the runtime module cannot ask the editor). Everything in range is built when the map is generated; after that missing chunks are built nearest first within `BuildBudgetMs` (4 ms) per frame, at least one per frame, and chunks beyond `StreamRadius * UnloadMargin` (1.3) are dropped. The chunk under the focus and its neighbours are always built at once, so a teleport or a loaded save never leaves the player without ground. Streaming runs on the core ticker, because actors in an editor world do not tick. `bStreamChunks` off draws the whole map as before. Chunks are 32 tiles (were 64), about 20 ms each to build. Since collision and navmesh geometry exist only where chunks are drawn, this also covers most of (2) and (3).
   - **After streaming** (same seed): map load 3.2 s instead of 22.6 s, PIE start 2.9 s instead of 23.2 s, no whole-map navmesh build, 10.5 ms per frame instead of 15.4, about 470 draw calls instead of 4,300, 3.6 GB for the game process instead of 11.3 GB (5 GB for the editor instead of 13).
   - **Still to do:** navigation invokers if NPCs need paths beyond the drawn area; splitting a chunk build over frames (a new chunk is a 20 ms frame); generation on a worker thread behind a short loading screen (2.7 s).
9. **Rendering decision.** Revisit HISM vs. generated chunk meshes once cliffs exist and the target map size is known.

---

## 9. Open questions

- Target map size? It decides when background generation and streaming become necessary.
- Cliffs from modular art (the Fab environment pack, if it has rock pieces) or generated geometry?
- Should the player's farm site be flattened to one level when chosen, or must the generator guarantee flat areas? For now the generator changes no land for sites; the farm site check shows every seed has plenty of flat sites (D19).
- Does water ever change at runtime (irrigation, digging ponds)? That affects whether water stays a tile type or becomes its own layer.
