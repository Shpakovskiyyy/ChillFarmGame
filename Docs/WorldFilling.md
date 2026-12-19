# Filling the world

Status: steps 1 to 4 done (2026-12-02, D35): runtime PCG draws resources and scatters decoration around the player; interaction, real assets and tuning are next. Planned 2026-11-28. Trello: "World filling" cards. Art direction: the landscape stays simple; everything placed on it is toon-styled (D15).

## Goal

Trees, rocks, bushes, forage, grass tufts, flowers, reeds and small props across the generated map, by biome, streamed around the player, the same for the same seed, and some of them usable (chop, mine, pick) with the result saved.

## The split: what generation owns, what PCG owns

Two kinds of things go on the map, and they need different owners:

| | Resources (gameplay objects) | Decoration |
|---|---|---|
| Examples | trees, big rocks, bushes, berry bushes, forage spots, stumps, logs | grass tufts, flowers, pebbles, reeds, mushrooms, fallen leaves |
| Blocks walking, occupies a tile | yes (`ETileFlags::Occupied`) | no |
| Player can change it | yes: chop, mine, pick, regrow | only indirectly (tilling clears grass) |
| Saved | the differences from the generated set | never |
| Placed by | a **Resources generation pass** (C++, in our pipeline) | **PCG**, from tile attributes |
| Drawn by | **PCG**, from the resource map | **PCG** |

Why resources are not placed by PCG itself: they change the gameplay map. Farm sites must stay clear, roads must stay open, reachability must still hold (D13), the tile wheel must show them, and a chopped tree must stay chopped after a load. All of that already works through tile data, passes and sparse tile-keyed systems (crops, D18), so resources follow the same pattern. PCG then does what it is best at: drawing lots of instances around the player and scattering decoration by rules.

## Pieces

1. **`UResourceTypeData`** (data asset, one per kind): mesh variants, scale and yaw range, biome weights, density, minimum spacing, fertility and moisture ranges, allowed tile types, distance to water/road, whether it blocks, what it yields and with which tool, regrowth days. A `UResourceSet` lists them, like the biome set.
2. **Resources pass** (after Farm Sites and Roads): blue-noise candidates per biome (forest dense, plains sparse clumps, desert dry shrubs and rocks, mountains rocks and pines), filtered by the type's rules. Never on water, roads, slopes, cliff tops next to an edge, or farm-site plots. Writes a sparse `FTileResource` list (tile, type, variant, seed) and sets `Occupied`. A final check keeps every farm site connected to the road network; a resource that would cut it off is dropped.
3. **`UResourceSubsystem`** (runtime, like `UCropSubsystem`): the resource map keyed by tile, built from the pass output; `Harvest`, `Remove`, `Regrow` through mutations; broadcasts which tiles changed. Saving stores only removed and added resources plus regrowth timers (D20 pattern).
4. **PCG input nodes (C++, runtime module):**
   - **Tile Points**: one point per tile inside the cell's bounds, on the tile's real surface (height and slope, using the same helpers as `TileCliffs`), with attributes `Type`, `Biome`, `Height`, `Slope`, `Fertility`, `Moisture`, `Flags`, `BankDistance` (D30), `RoadDistance`, `FarmSiteDistance`.
   - **Resource Points**: one point per resource in the cell, with `ResourceType`, `Variant`, `Seed`, so the graph picks the mesh.
   - Both read through `UTileWorldSubsystem` and run on the game thread first (simple and safe; the grid only changes through mutations). Move to a copied region on a worker if profiling asks for it.
5. **`PCG_WorldFill` graph** on one actor next to `ATileVisualGrid`, **runtime generation** on a hierarchical grid, generation source = the pawn (and the editor camera for preview):
   - large grid (about 32 × 32 tiles, radius near `StreamRadius`, 8,000): resources (trees, rocks, bushes);
   - small grid (about 8 × 8 tiles, radius about 3,000): grass tufts, flowers, pebbles, reeds on banks (`BankDistance` 0), mushrooms and ferns under forest trees.
   - Points get a seed from the world seed and the tile, so the same map always looks the same.
6. **Changes at runtime:** when `UResourceSubsystem` or a tile mutation changes tiles (a tree chopped, a tile tilled), the affected cells of the PCG component are regenerated. Tilling a tile removes its grass because the Tile Points filter skips farmland.
7. **Materials:** one `M_ToonProp` master (base colour texture or flat tint, wind sway from the wind in `MPC_Sky` and `MPC_World` (done, D36: the amount per instance is `WindResponse` on the resource type or decoration layer, packed into custom data 0 by the spawners), a season tint for leaves from the calendar (D24)). Lighting, bands, rain and wetness come from the toon post-process as for everything else (D15, D28).

## How it is built (D35)

- **Graphs in C++, no graph asset.** `AWorldFillActor` (transient, spawned by `UWorldFillSubsystem` in game, PIE and editor worlds) builds two small graphs in code and runs each on its own runtime-generated, partitioned PCG component over the whole map:
  - **Resources:** Resource Points, then two static mesh spawners (blocking types with `BlockAll` collision, the rest without), the mesh and placeholder material picked per point by attribute. Radius `ResourceRadius` (9,000), cull distance 10,000.
  - **Decoration:** Tile Points, then Decoration Points (the layers of a `UDecorationSet`), then one spawner without collision. Radius `DecorationRadius` (5,000), cull distance 4,500.
  - Both use one hierarchical grid of 3,200 units (32 tiles, the same as a visual chunk). The plan's separate small grid for decoration was not needed: one cell's decoration is a few hundred instances.
- **Nodes** (`WorldFill/PCGWorldFillNodes`): Tile Points (one point per tile in the cell, with `TileX`, `TileY`, `Type`, `Biome`, `Height`, `Slope`, `Fertility`, `Moisture`, `Flags`, `WaterDistance`, `RoadDistance`; distances are Chebyshev rings capped at 4, 5 means further), Resource Points (one per resource, with `Mesh`, `Material`, `ResourceType`, `Variant`, on the surface, turned and scaled by its seed) and Decoration Points (per tile and layer: a count from the biome's density with a fractional roll, clumped by noise, placed on the tile's real surface, the same for the same seed, tile and layer id). They read the live subsystems, so they run on the game thread and are not cached. Decoration Points works in slices: it stops when PCG's time for the frame is up and goes on in the next one.
- **Decoration data:** `UDecorationSet` lists `FDecorationLayer`s: meshes, scale range, density per biome (instances per tile), allowed tile types, fertility and moisture ranges, distance to water and roads, slopes, occupied tiles, clumping. `GenerationTest/DA_DecorationSet` has seven layers (meadow grass, dry grass, flowers, reeds on banks, pebbles beside roads, ferns and mushrooms in forests). The set comes from Project Settings → Game → World Fill.
- **Changes:** `OnResourcesChanged` regenerates the resource cells holding the changed tiles. Tile changes regenerate decoration cells only when something decoration reads changed (type, biome, occupied, height, slope, fertility, moisture), so watering redraws nothing. A cell regenerates within a frame or two.
- A level without a PCG world actor gets a transient one, so the level is not changed on disk.

## Steps

1. **Spike (go / no-go, about half a day). Done:** runtime PCG works without World Partition; it needs a PCG world actor and a scheduling policy on a component made in code. Plan was: Enable the PCG plugin, add `PCG` to the runtime module, one graph with a C++ Tile Points node that scatters cubes on grass, runtime generation around the pawn in GenerationTest at 1024 × 1024. Check: it runs without World Partition (or what it needs), it previews around the editor camera, a regenerated cell costs under 4 ms, cells line up with chunk streaming. **Fallback** if runtime PCG does not fit: draw resources and decoration as extra HISM groups in `ATileVisualGrid` chunks, with the same data, so steps 2 and 3 are not lost.
2. **Resource types and the Resources pass** (done, D32), with specs: same seed gives the same resources; nothing on water, roads, slopes or farm plots; farm sites still reach the road; density per biome within range. Add resource counts to the terrain report.
3. **`UResourceSubsystem`** (done, D33) and the Resource Points node (done, D35); resources drawn by PCG with their meshes or placeholder shapes coloured per type. Tile wheel shows the resource on a tile.
4. **Decoration layers** from tile attributes (done, D35), with the first generated ground meshes.
5. **Interaction:** an axe and a pickaxe join `EFarmTool` and the tool wheel; chop trees, mine rocks, pick forage by hand; yields go to the inventory (D21); energy costs; regrowth over days; save and load. Cells regenerate on change.
6. **Real assets** from the asset pipeline ([AssetPipeline.md](AssetPipeline.md)) replacing placeholders, `M_ToonProp`, wind and season tint.
7. **Measure at 1024 × 1024** (first numbers in D35): frame time (target: within 1.5 ms of today's 10.5 ms), draw calls, memory, the hitch when a cell generates, map load and PIE start. Tune grid sizes, radii, cull distances and LODs.

## Later

Villages' props and buildings reuse the same graph and resource map (roadmap step 5). PCG GPU (`PCGCompute`) for grass if the CPU side is too slow. Seasonal variants (snow on pines, bare trees in winter) with the Seasons card.
