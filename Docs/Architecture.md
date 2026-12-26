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
        P1[Terrain] --> P2[Biomes] --> P2b[Elevation] --> P2c[Lakes and Rivers] --> P3[Tile Types] --> P4[Terraces] --> P5[Shores] --> P6[Smoothing] --> P7[Fertility] --> P8[Slopes] --> P9[Ramps] --> P10[Roads] --> P11[Farm Sites] --> P12[Villages] --> P13[Village Roads] --> P14[Resources]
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
| Terrain | seed | height/moisture/detail noise fields; water tiles; the water level for later passes. With `WaterMoistureWeight` above 0 (off by default) land moisture also rises near this water, fading over `WaterMoistureRange` tiles (`TileMoisture`; rivers and lakes made by later passes do not count) |
| Biomes | noise fields, biome set | biome, moisture |
| Elevation | height and moisture noise, water level, biome set | height levels on top of a base level, scaled and capped per biome; water one level below the base (see D16, D17) |
| Lakes and Rivers | height noise, height levels | lakes in basins and rivers running downhill, one level below their banks (see D17) |
| Tile Types | biome rule sets | tile type |
| Terraces | height levels, the water rules the Lakes and Rivers pass leaves | height levels (no neighbours more than one level apart, no terrace smaller than `MinTerraceSize`, water never above the land beside it, see D34) |
| Shores | tile types, biome set | shore tile type next to water |
| Smoothing | tile types, biome set | replaces isolated land tiles |
| Fertility | final tile types, moisture, biome set | fertility = biome base × soil factor of the tile type × moisture factor |
| Slopes | height levels, slope noise | raised corners on low tiles next to higher land where the noise is soft: runs of slope with edge and corner pieces, cliffs elsewhere (see D14) |
| Ramps | height levels, slopes | an edge slope on a flat low tile wherever a terrace would otherwise be cut off (see D13) |
| Roads | farm sites, walkability, tile types, biomes | road tiles (type Road, fertility 0) joining the best farm sites to each other and to the map edge (see D19) |
| Farm Sites | the finished map | no tiles: finds the farm sites into the context and warns when a map has too few good ones (see D19) |
| Villages | the finished map, farm sites, the farm's plot | the village places into the context, the first one near the farm (see D48). With regions a town instead of that one: its plan into the context, its streets and yards as `Road` and `Dirt` (see D136) |
| Village Roads | villages, roads, farm sites, the farm's plot | road tiles joining the town and each village to the farm (see D48, D136) |
| Resources | farm sites, resource set, tile types, fertility, moisture, distances to water and roads | `Occupied` on the tiles of placed trees, rocks, bushes and forage; the resource list into the context (see D32) |

Passes are `EditInlineNew`/`Instanced` objects, so each generator on a level has its own editable copies, and a new step is a new subclass. Passes only see the context: no world, no actors. Each pass gets its own random stream derived from seed + salt, so adding a pass does not reshuffle the others.

### 2.4 Visuals: `ATileVisualGrid`

Draws the subsystem's grid by chunk: the ground and water as one smooth procedural mesh per chunk (`TileTerrain`, D38), and water blockers as instances. With `CFG.Terrain.Smooth 0` or the setting off it draws one HISM component per autotile, slope and cliff piece per chunk as before.

- Holds no tile data. Rebuilds everything on `RebuildAll`, and only the affected chunks (plus neighbours, because pieces depend on neighbours) on `OnTilesChanged`.
- Places each mesh so the centre of its bounds sits on the tile centre and its top is flush with the tile level, whatever the mesh pivot is.
- Components are transient. The level saves the seed and settings, not 16 000 instances; the editor module regenerates the map when a level opens.

### 2.5 Farming: crops and the day cycle

- `TileFarming` (pure rules) says which actions a tile allows now (`IsActionAllowed`: harvest a ripe crop, till grass or dirt, plant on empty farmland, water dry farmland). Tilling and watering are tile mutations; planting and harvesting change crops, not tiles. `GetAllowedActions` lists all of them in loop order for the tile wheel (`ChooseAction` is the first one, but never spreading compost).
- `UCropType` (data asset) is a crop's stages (watered nights per stage, mesh, material, scale), its harvest yield, an optional regrow stage and the seasons it grows in (empty means all year). Its class defaults are a placeholder crop of engine shapes that older saves may hold. The game's crops are in `UCropBook` (D52): ten in code, used by the seed stall and for the starting seeds unless those have crops of their own.
- `UCropSubsystem` (world subsystem) holds the planted crops as `TMap<FIntPoint, FPlantedCrop>`, next to the tile map, not inside it. It listens to `UTileWorldSubsystem`: a tile that stops being farmland loses its crop, a cleared or rebuilt map loses them all. `CropGrowth` holds the growth rules (D52): a night is worth more or less depending on water, soil, light, neighbours, rotation and compost; health decides the harvest's size and quality; a ripe crop turns overripe, then rotten, then falls. Out of its seasons a crop waits too: `UCropSubsystem` judges the season by the day that is ending.
- **Rules not wired up yet** (pure functions with specs; the game does not call them): `CropSway` (sway from wind) and `ShoulderCamera` (blend to an over the shoulder view). Likewise `MoonPhaseName`, and `WildlifeRules` (which creatures are out). Also `StarRules` and `CompassName`.
- `ACropVisuals` is spawned by the crop subsystem when play begins and draws the crops with one HISM per stage look, rebuilt on `OnCropsChanged`. A stage's `Model` is its art; its `Mesh`, `Scale` and `Color` stand in while the model is not imported (D94).
- `UDayCycleSubsystem` (game and PIE worlds only) counts days. A day lasts `CFG.Farming.DayLengthSeconds` (600 by default, 0 stops the clock); `CFG.Farming.NextDay` skips the night. The night is one ordered step: birds pick the crops they visit (D49), the other crops grow from today's water and ripe ones age, then a storm batters the unsheltered ones (D52), pests eat and spread in summer (D61), then fallen crops seed themselves (D74), then neglected farmland reverts (`UFarmlandRevertSubsystem`: empty, dry farmland turns to dirt after `CFG.Farming.NeglectedNightsToDirt` nights and that dirt to grass after `CFG.Farming.NeglectedNightsToGrass` more; the farm save keeps the counts; `HasWeeds` reads the same counts, from `CFG.Farming.NeglectedNightsToWeeds` neglected nights until the tile is grass; `AWeedVisuals` draws them, D73), then every field dries and takes the fertility change of the crop that grew on it and what weeds beside it take (D73), in one `MutateTiles` call (`Simulation` / `Overnight`), then the placed things work, worn paths heal and the sprinklers water for the new day (D49), then the animals eat, lay and hatch (D50), then `OnNight` (the shipping payout, energy), then the day number goes up, giant crops form (D64), the wild grows (`UWildSubsystem`, D53) and `OnDayStarted` runs (the autosave, the morning summary).
- `UFarmerComponent` (on the player controller, which outlives pawns) is the farmer (D21): an `FFarmInventory` of seeds and produce per crop, the tool in hand (`FFarmToolSlot`: hand, hoe, watering can, or one crop's seeds), money, and the way to the farmer's ability system, which holds energy, effects and farm actions (D45). `FarmTools::ActionFor` gives each tool its one action (hand harvests, hoe tills, can waters, seeds plant). The controller's use action (right mouse) does the held tool's action through `PerformFarmAction`, which checks reach, the rule and the energy, then starts the action's ability: it harvests into the inventory, plants a carried seed, tills, waters or fills the can. It also holds the state of the tools and the experience, and sets the walking speed from sprinting and the carried load (D46). A new farm starts with 15 carrot seeds and 100g; every night the shipping bin pays out and energy comes back, less of it after a late bedtime.
- `URadialMenuWidget` is a wheel of choices drawn in `NativePaint` (no widget blueprint), aimed by the mouse direction from the screen centre or by the right stick. Holding Tab (or the left shoulder) opens it as the tool wheel at 0.2x game speed; releasing takes the highlighted slot. `UFarmerHudWidget` draws the held tool, energy and day in the bottom-left corner. Its input is `IA_ToolWheel` and `IA_WheelAim` in `IMC_Default`; actions left unassigned on the controller are made at runtime with the same keys.
- The **tile wheel** (D22) is the same widget opened over a tile: holding the use button (right mouse) for `TileWheelHoldSeconds` (0.25 s) opens it centred on the cursor, with one slice per allowed action (harvest, till, water, and plant once per carried seed), greyed out with the reason when the tile is out of reach or the farmer too tired. An info panel above it describes the tile (`TileInfo::Describe`: surface, crop stage and watered days left, watered or dry, fertility and moisture). Releasing on a slice does it through `PerformFarmAction`; releasing in the middle cancels. A tap still uses the held tool.
- **Stations** (D23) are `AFarmStation` actors: the shipping bin, the seed stall and the bed, placed by the game mode in a row behind the home tile (the chosen farm site or the PlayerStart) unless the level has its own, on tiles marked `Occupied`. A tap on one does its first choice (ship all, buy one, sleep), a hold opens its wheel, both through `FarmStations` rules. `UShippingSubsystem` holds the bin until the night sells it; `UCropType` has `SellPrice` (25) and `SeedPrice` (10). The HUD shows money, and the morning after a night a summary of what was sold. Each village has a seed stall of the same class with opening hours (D48).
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
| `Algorithms` | Terrace clamping (checked against a brute-force reference on random fields, never raises, idempotent), the clamp with water (equal to the plain clamp without water, water comes down with a cut bank, a river never rises downstream, a lake stays flat), merging small terraces (majority level, ties, water-locked pieces), autotile resolver (every piece and rotation, map edges) |
| `BiomesAndRules` | Biome selection and blending, `FindBiome`, rule order and noise sources |
| `Generation` | Generation context, `TileGeneration::RunPasses` (order, disabled passes, all-or-nothing setup check), each pass on hand-made grids (lakes and rivers flush with their banks or one level below, bank heights picked per body from the seed), and the full pipeline: determinism, world invariants (no steep steps, shores are sand, water on level 0...), and replaying the recorded history rebuilds the exact final world |
| `Subsystem` | `UTileWorldSubsystem` events, runtime edits, position lookup |
| `Cliffs` | Which edges get a side (raised tiles, deeper drops, map edges, chunk ranges, slopes), wall and slope piece placement for any mesh pivot |
| `Farming` | Tilling, watering and drying rules (no farmland on slopes), the use action's choice through the loop (till, plant, water, harvest), a gameplay change reaching listeners with its step |
| `Reachability` | Which neighbours can be stepped between (corner heights, slopes, water), walkable areas and land islands |
| `FarmSites` | Distance fields, which plots count as sites (flat, one level, off roads), spacing, scoring (fertility, water, room), the Roads pass (joins sites and the map edge, keeps off shores, cliffs and plots, crosses no water, deterministic) |
| `Resources` | The subsystem (D33): taking over the generated resources, removing one frees its tile (one change, still known as generated), adding only where one can stand, dropping one whose tile changes under it, forgetting all on a dropped or new map; where a resource is drawn (on the surface whatever the pivot, turned and scaled by its seed); the tile wheel's resource line. The Resources pass (D32): nothing without a set, never on water, roads, farmland or slopes, every resource tile occupied and no other, grid order, surfaces, fertility, moisture, water and road distances, spacing per type (types may stand side by side), density share, biomes without a density, mesh variants, good and chosen sites kept clear with their margin, cliff tops, the fewest resources cleared to join a site to a road (non-blocking ones stay, sites that could not reach a road are left alone), earlier types unchanged when a type is added; and the full pipeline: same seed same resources, only `Occupied` changes, no resource on a forbidden tile or a good plot, every good site that reached a road still does |
| `WorldFill` | Runtime PCG world fill (D35): which tile centres a cell's bounds hold (edges, map clamp), water and road ring distances, the tile sample, points on a tile's surface (flat, raised, slopes), which tiles a decoration layer grows on, the scatter (same seed same instances, inside the tile, density on average, clumping, layers without meshes), which tile changes redraw decoration, and the graphs built in code (hierarchical grid of 3,200, spawners, mesh and material attributes, cull distance, edges) |
| `WaterBanks` | Bank corners (land touches, the map edge is water), distances along and across tiles, the cap, chunks agreeing on their shared corners, the land neighbour mask (both banks of a narrow river, the map edge), the water instances' custom data layout |
| `TerrainStats` | The terrain numbers: flat and raised land, cliff edges, flat areas, farm sites and non-overlapping farm plots, largest flat square, distance to the edge of a terrace |

`ChillFarmGame.UI.MenuFarm` covers the farm behind the menu (D75): the window around the player, the land's round trip and refusal of broken data, a shown farm never being saved, and where the farmer and the camera go.

`ChillFarmGame.Farming.Crops` covers the farming loop: growth rules (stage days, dry nights, regrow), planting and harvesting through `UCropSubsystem` (farmland only, once per tile, crops dropped with their farmland or the map), and the day cycle (watered crops grow before the land dries, one visual update per night, the placeholder crop ripens in its days to ripe).

`ChillFarmGame.Farming.Farmer` covers the farmer (D21): inventory counts, order and removal, each tool doing only its own action, the tool slots and the fallback to the hand when seeds run out, the farmer's save round trip and dropping items of missing crops, and the radial menu's direction-to-slice math, plus the tile wheel's parts (D22): the allowed actions in loop order, watered days until ripe, and the tile description (surface and slopes, crop stage or ripe, watered or dry, soil only where things grow); and money and stations (D23): only produce ships, the night pays the bin out, spending refuses when short, the bin's, stall's and bed's choices and what they do, money in the save (older saves keep the starting money). `ChillFarmGame.Farming.FarmerRules` covers energy costs and clock hours as seconds. `ChillFarmGame.Farming.FarmerAbility` covers what needs the ability system (D45), each test in its own small game world (`FFarmerTestWorld`): energy and its limits, farm actions and their cost, refusing when tired, effects running out, the night, effects in the save, and the rules of D46: bedtime energy, sprinting, the carried load, upgraded tools, the can's water and a broken hoe.

`ChillFarmGame.Crops.Seasons`, `ChillFarmGame.Crops.Ripeness`, `ChillFarmGame.Crops.SelfSeeding`, `ChillFarmGame.Farming.Weeds` and `ChillFarmGame.World.Moisture` cover the season gate on growth, the overripe and rotten rules, which tiles have weeds (also after loading), what they take and how they are cleared, and the water-distance moisture. The self-seeding spec covers where fallen crops come up again.

`ChillFarmGame.Farming.Field` covers the field in the game (D52): the crop book, growth and soil, neglect and storms, waiting harvests, quality on the market, compost and seeds, and the save. The rules under it have specs of their own (`Crops.Shade`, `Crops.Companions`, `Farming.CompostBin`, `Farming.CropRotation`, `Farming.StormShelter`, `Crops.HarvestQuality` and so on).

`ChillFarmGame.Farming.BedNap` covers the nap (D63): energy, the clock, shorter effects and when it is not offered.

`ChillFarmGame.Farming.GiantField` covers giant crops on the field (D64) and `ChillFarmGame.Sky.SeasonColors` the season colours (D66).
`ChillFarmGame.TileWorld.BridgePlan` covers where bridges stand (D91), `ChillFarmGame.Farming.MineFloor` what lies in the mine (D92), `ChillFarmGame.Farming.MarketDay` the rent and the auction (D93), and `ChillFarmGame.Farming.MineAndMarket` both in a world.
`ChillFarmGame.UI.Journal` covers the journal (D67): its pages, layout, map and that every item has a drawing.
`ChillFarmGame.Farming.PestNight` covers pests in the game (D61) and `ChillFarmGame.Crops.Pests` how they spread.

`ChillFarmGame.Crops.Perennials`, `ChillFarmGame.World.RoadWidth` and `ChillFarmGame.Farming.Friendship` cover the rules of the same names (§2.5), which the game does not call yet. So do `ChillFarmGame.Crops.Sway`, `Player.ShoulderCamera` and `World.VillageSites`. The same for `Farming.FenceShape` and `Farming.PreserveJar`. The same for `Farming.Birthdays`, `Farming.Gifts`, `Resources.ChopHits`, `Farming.PathWear`, `Sky.Rainbow`, `Sky.Stars` and `Sky.Compass`.

`ChillFarmGame.Farmer.Upgrades` covers upgrades, gems and clay (D57).

`ChillFarmGame.Sky.Mood` covers when the fog, dew, fireflies, leaves, butterflies and smoke show (D58).

`ChillFarmGame.WorldGeneration.VillageWalk` covers how villagers walk (D68): the way, the steps and when they set out.

`ChillFarmGame.Farming.VillagerTalk` covers the generated people and the choice of lines (D69).

`ChillFarmGame.Farming.VillageMemory` covers what villagers remember, how news goes round, the lines about it and the save (D70).

`ChillFarmGame.Farming.VillageStories` covers the stories (D71): that the book is complete, who plays them, waiting, endings, and the ladder played through the wheel across a save.

`ChillFarmGame.Farming.VillageHappenings` covers the small scenes in the village (D130): that the book and its lines are complete, that nothing gives the note away, who plays, why one cannot begin, rests, marks, and what is remembered.

`ChillFarmGame.Farming.VillageHappeningRun` covers how a scene runs (D130): its steps, the farmer leaving at any moment, menus, and that every scene ends.

`ChillFarmGame.Resources.Wild` covers the wild (D53): trees growing back and what stops them, their save, berries, forage, sap taps, crab pots and fruit trees.

`ChillFarmGame.Farming.VillageLife` covers the village as neighbours (D54): talk, gifts, orders, donations, tickets, news, the shipping bonus and their save.

`ChillFarmGame.Farming.Herd` covers cows and sheep (D59): the barn, shared feed, milk, wool, the barn's choices and their save.

`ChillFarmGame.Farming.Workshops` covers the workshops (D55, D59): prices, what each takes and makes, the night, and a load that goes on after a save.

`ChillFarmGame.Farming.Economy` covers the economy in the game (D47): earnings and milestones through the night and a save, the value shown being the gold paid, the market recovering also across a load, the stall's seasons, sale days, hints and hours, the bank, and the season's last night worked out in full. The rules under it have specs of their own (`Farmer.FarmAccounts`, `Farming.MarketPrice`, `Farming.ShopHours`, `Farming.ShopStock`, `Farming.Milestones` and so on).

`ChillFarmGame.World.VillageRoads` covers villages in the game (D48): roads to the farm, the farm's own village, the stall and its seller keeping the same hours. The rules have their own specs, and `ChillFarmGame.Reports.Villages` measures 12 seeds.

`ChillFarmGame.Weather.Frost` covers frost, the seasons' weather and walking in snow (D51). `Farming.AnimalYard`, `Farming.FarmAnimals`, `Farming.FishingCast` and `Farming.FishingAbility` cover the animals and fishing (D50).

`ChillFarmGame.Farming.Save` covers saving (D20): which tiles a save holds (gameplay and simulation changes, not generation, not tiles back at their generated value), crops and the day, applying onto a fresh map and in the middle of play, refusing saves from another map or a newer version, and the round trip through the save game serializer.

`ChillFarmGame.Farming.Items` covers goods and crafting (D49): carrying and weight, what "Ship all" takes, the save, recipes that take all or nothing, the workbench, and paying for a building. `ChillFarmGame.Farming.Placeables` covers placed things: where they fit, the night of each, what the farmer does with them, felling a tree, worn paths, and every save trap of `Docs/CraftingPlan.md`. `Birds`, `PathWearMap` and `FenceShape` have their own.

`ChillFarmGame.World.TileNoise` covers the noise generation uses being the engine's, bit for bit, in the editor (D106).

`ChillFarmGame.Farming.SaveMigration` covers loading after generation changed (D44): tiles kept on the same ground and redone on changed ground, crops returned as seeds, trees on fields and cleared trees, stations' tiles, land where only a few tiles differ (D106), the player's place, saving the moved farm again, refusing a newer generator, and a save without a generator version.

`ChillFarmGame.Weather` covers the weather (D27): the same seed and day give the same weather and another seed other weather, the weights' share over 8,000 days, picking by weight (never a weather with none), rain starting at dawn or between its earliest and latest start and cloudy until then, the transition blend, the sky's weather look blending, the forecast equal to the next day's weather, rain watering dry farmland and no other tile, farmland tilled during rain watered on the next update, a clear day leaving the farm dry, and the same weather after a load mid-rain; and the weather's looks (D28): wetness soaking up once the rain begins and drying the morning after, rain on screen only once it has begun, lightning only in storms, rainy light dimmer, flatter and greyer with denser fog; and showing it (D29): a day's weather as text with its rain time rounded to the minute, the word for the sky now, and tomorrow's forecast on the bed (none without weather).

`ChillFarmGame.Sky` covers the calendar and the sky (D24): clock hours from 6:00 to 2:00, seasons every 28 days, the moon's phase and lit share, summer days longer and higher than winter ones, the solar hour stretch, the sun on the horizon at sunrise and sunset and below at night, the full moon opposite the sun and the first quarter highest at sunset, the key light above the horizon all day, and the default look (sun only by day, darker night, warmer dusk and bluer night shadows, a full moon night brighter than a new moon night).

`ChillFarmGame.Checks.FarmSites` is a check on the real thing: the game's pipeline with the GenerationTest data at the game's map size (1024 x 1024), seeds 1..12, and each must leave at least `UFarmSitePass::MinGoodSites` good sites. It also writes a top-down picture of seeds 1 and 2 (`Saved/Reports/FarmSites_Seed<N>.png`: terrain shaded by level, roads dark, sites outlined red to green).

`ChillFarmGame.Reports.TerrainStats` is not a check but a report: it runs the game's default pipeline with the GenerationTest biome data on seeds 1..12 for several `LevelStep` values and writes the numbers per seed and on average to the log and `Saved/Reports/TerrainStats.md`. Use it when tuning generation settings.

Grids in tests are written as rows of characters (`G` grass, `W` water...) with `TileTestUtils::MakeGrid`, so the expected map is readable in the test itself. Equality checks use `TileTestUtils::TestEq`, which prints both values on failure and does not depend on engine-version-specific `TestEqual` overloads.

The specs were run outside the engine against stand-in types (88 passing), and checked with mutation testing: 18 deliberate bugs, including every bug fixed in commit 1, were reintroduced one at a time and each made at least one spec fail.

The pass runner is a free function (`TileGeneration::RunPasses`) rather than a generator method, so tests and a future background generation can run passes without an actor.

### 2.8 Sky: calendar, sun, moon and light

- `FarmCalendar` (pure) turns the day number and `GetTimeOfDay01()` into clock hours (the day runs from 6:00 to 2:00, 26 on the clock), seasons (28 days each, a 112-day year starting in spring) and the moon's phase (a 29.5-day cycle). It is derived, so nothing is saved.
- `SkyMath` (pure) gives sunrise and sunset for the time of year (`FSkySunPath`: noon at 13:15, 12 hours of daylight at the equinoxes, 3.75 hours more or less at the solstices), the solar hour (the clock stretched so sunrise is always 6, noon 12, sunset 18), the sun's and moon's directions on a tilted arc (the moon trails the sun by its phase), how much of the night it is, and the key light direction for the toon bands (sun by day, moon by night, never below the horizon).
- `USkyLookData` (data asset) holds every colour and intensity as a curve over the solar hour: sun, moon, sky light, zenith, horizon and haze colours, the toon shadow and lit band colours, fog density and exposure. Its class defaults are a working palette, so no asset is needed yet. `Sample` folds in the moon: moonlight scales with the phase and fades while the moon is down, and the night's ambient and toon bands dim at new moon.
- `ASkyController` (one per level, placed in GenerationTest) reads the day cycle each frame, sets the level's sun, sky light and height fog, its own moon light and a manual exposure, and writes `MPC_Sky` (`Content/ChillFarmGame/Rendering`). In the editor it shows `PreviewDay` at `PreviewTimeOfDay01`. `M_PP_Toon` reads its light direction, shadow and lit band colours, haze colour and light level from `MPC_Sky`.
- The sky itself is `M_SkyDome` (D25) on the controller's `Dome` component (`SM_SkyDome`, a copy of the engine's `SM_SkySphere` whose own material is `M_SkyDome`; 4 km radius, centred on the player camera in play): a gradient from `MPC_Sky`'s horizon to zenith colour, a painted sun and moon with its phase, stars at night and drifting puff clouds (D26, restyled in D60). GenerationTest has no sky atmosphere or volumetric clouds (deleted, D41).
- Cloud shadows are drawn by `M_PP_Toon` itself (D26): the same kind of puffs on the ground (none on a cloudless day, D60), moving with `MPC_Sky`'s `Wind` and `CloudCover`, pushed into the toon shadow band. Cover and wind speed come from the weather (D27) through `USkyLookData::WeatherLooks`; in the editor the controller's `PreviewWeather` and `PreviewWindYaw` stand in.
- Wind (D36): `WindRules` (pure) and `UWindSubsystem` (game and PIE) ease the wind towards the weather, drift gusts downwind and add the farmer's step and tool puffs; `ASkyController` writes it to `MPC_Sky` (direction, cloud drift) and `MPC_World` (sway, gusts, puffs), where the clouds drift by it and `M_ToonProp` sways each instance by its `WindResponse` (per-instance custom data 0). Tuning in Project Settings > Game > Wind.
- Weather visuals (D28): `USkyLookData::ApplyWeather` dims, flattens and greys the moment's look by the weather and thickens the fog; `M_PP_Toon` draws the rain (screen-space streaks, small flecks where drops land), falling snow (D60), the wet ground and lightning flashes from `MPC_Sky`'s `Rain` and `Wetness`. Puddles (D37) are drawn by the tile material `M_TileColor` on roads, dirt and farmland, from per-instance capacity and `MPC_World.Puddles`.
- `WeatherRules` (pure) and `UWeatherSubsystem` (game and PIE) are the weather (D27): each day's weather is rolled from the world seed and the day number (the odds are the season's, `WeatherRules::GetSeasonWeights`, D51), with a wind direction and, on wet days, the time the rain begins. Once it rains, dry farmland is watered in one `MutateTiles` call (`Simulation` / `Rain`). `CFG.Weather.Report` logs today's weather and the forecast. The player sees it in the HUD's day line (the sky now), the morning summary (today) and the bed's info (tomorrow), all through `WeatherRules::DescribeDay` / `DescribeNow` (D29).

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
- **Palette:** the tile materials were pure primaries (fully saturated green and orange). They now share a warm, dusty palette, in sRGB: grass 128,168,84; dirt 168,106,66; sand 228,200,146; rock 156,146,132; water 72,158,168; farmland 122,80,54 (watered 86,58,44). Cliff walls have their own `MI_Cliff` (150,118,92) instead of reusing rock. The `Param` vector on each `MI_*` is linear, so convert from sRGB when changing it. **Retuned 2026-11-28 to the concept palette (ConceptStyle.md):** grass 182,170,108 (a dry olive meadow, about 150,140,80 on screen at midday, close to the reference's meadows), dirt 196,150,104, road 226,140,86 (terracotta), sand 248,232,198, rock 232,218,190 and cliff 214,196,166 (limestone); farmland and water unchanged. The bases are set brighter than the target because the toon post-process renders a base colour at about 0.80, 0.86, 0.70 of itself per channel in daylight.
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
  - **Roads** (`URoadPass`, after Ramps): finds the sites, takes the best `NumConnectedSites` (8) and, best first, joins each one with A* to the roads already laid. The first site, and any site no road can reach (an island, the far side of a river), gets its own road to the map edge. A road steps only where a character can (`TileReachability::CanStep`: slopes and ramps yes, cliffs and water no), stays off tiles next to water (shores stay sand), ends beside a plot instead of on it, and costs more on sand, rock, slopes, in forest and mountains and on other sites' plots. Before searching, the pass labels the areas a road can move within, so it never starts a search that can only fail after visiting the whole map. Road is a new tile type (`ETileType::Road`, appended so saved values keep their meaning) with no fertility; height and slope stay, so a road on a ramp is drawn as a ramp in the road material (`MI_Road`, `DA_Tile_Road`). (`DA_Tile_Road` was missing from `DA_Tiles_Visuals` until 2026-12-03, so roads were not drawn and showed as gaps; the visual grid logs "Has no mesh for tile type" when that happens.)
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
- **Why:** the map is a function of the seed and the settings (D11, guarded by the determinism spec), so only what the player added needs storing: a few kilobytes instead of 7 MB. Saving the resulting tiles rather than a replay of every action keeps loading independent of gameplay rules that change later (a replay would re-run tilling rules and growth). The hash makes "this save belongs to this map" a check instead of a hope: a save is never pasted onto another seed's terrain (D44 covers the same seed after generation changed).
- **Cost:** any change to generation code or settings that changes the map gives old saves another hash. Until D44 they were refused; now a save of the same seed and size is carried over tile by tile. Hashing the map takes a few milliseconds per generation at 1024 x 1024. The chosen farm site is still a level setting, not part of the save, until the in-game site selection exists.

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
  - `AFarmStation` is one actor class with a kind (shipping bin, seed stall, bed, since D46 the workbench and since D47 the bank) and engine-shape looks. Its rules are `FarmStations` functions on an `FStationContext` (farmer, shipping, day cycle), so they are tested without a world: the bin offers "Ship all" and one choice per produce, the stall one and five of each seed it sells (disabled when the money is short), the bed "Sleep", which runs the night at once. The controller sends a tap or a hold on a station to them, with the same reach check as tiles; the wheel shows the station's info (bin value, money, day and energy).
  - The game mode places the stations near the home tile on flat dry land, nearest to a fixed offset, and marks their tiles `Occupied` so nothing is tilled under them. The spots depend only on the map and the home tile, so a loaded farm gets them in the same places; stations placed in the level by hand are used instead.
  - The morning after any night (bed or clock) the HUD shows the day and what was sold.
- **Why:** selling overnight instead of on the spot gives the day a rhythm (harvest, ship, sleep, see the result) and makes the night the one place money arrives, next to the save. Keeping the rules out of the actor keeps them testable and lets real art replace the shapes without touching them. One station class is enough while the three differ only in their choices.
- **Cost:** stations are spawned at runtime, so they are not visible in the editor until a level places them by hand. There is no passing out when the clock runs out late, and the stall sells only what its `StallSeeds` list (empty: the placeholder crop). Prices change since D47.

### D24. The sky follows a calendar, and the look is chosen by colour curves

- **Before:** one fixed warm sun (pitch -42, 8 lux), a fixed sky light and fog, auto exposure pinned at EV100 0. `M_PP_Toon` took the sun direction from the sky atmosphere and its band colours from fixed parameters. The day cycle counted time but nothing on screen showed it.
- **After:**
  - The day runs from 6:00 to 2:00 on the clock. Sunrise and sunset move with the season (`FarmCalendar`, `SkyMath`): about 5:20 to 21:10 at midsummer, 9:10 to 17:20 at midwinter, so winter mornings start in the dark. Seasons and the moon come from the day number, so a load shows the same sky and nothing new is saved.
  - Every colour and intensity is a curve in `USkyLookData`, keyed on the solar hour, so one set of curves fits every season. `ASkyController` applies them each frame to the sun, its own moon light, the sky light, the fog and a manual exposure, and writes them to `MPC_Sky`, which the toon material reads. Any later material (sky dome, clouds, tiles, crops) reads the same collection.
  - The toon image is base colour times a band colour, not the scene's light, so the night only gets dark because the band colours do: the look got a lit band curve next to the shadow tint (warm white by day, rose at dusk, dark moonlit blue at night; much greyer since 2026-12-24, because a deep blue band turned grey stone blue. The sky, haze and moon kept their blue). The toon material's cast shadow test is divided by the current sun and moon light (`LitTint.w`, a share of the 8 lux noon sun), so the same threshold works at noon and under the moon.
  - Night is dark but readable, and its brightness follows the moon: moonlight scales with the lit share of the disk and only falls while the moon is up (it trails the sun by its phase); at new moon the ambient and the toon bands drop to `NewMoonAmbient` (55%).
  - The level's exposure is now manual; `ExposureOffset` -0.26 on the controller matches the old fixed EV100 0, so the noon look is unchanged. The noon sun keeps the old sun's yaw (`NoonYaw` 145).
- **Why:** a cozy game reads time through colour, not physics: picking colours per hour gives full control and keeps everything on screen in step through one parameter collection. Keying on the solar hour instead of the clock keeps dawn colours at dawn in every season. Pure calendar and sun math is tested without a world, and the controller stays thin.
- **Cost:** the time jumps from 2:00 to 6:00 overnight without a fade. The first day of spring has its sunrise at about 8:35, so a new game starts in the pre-dawn dark. The sky atmosphere still drew the sky (replaced by the dome in D25), and only GenerationTest has the controller. Both lights cast shadows during twilight. Water keeps its saturated colour at night.

### D25. The sky is a drawn dome, not a simulated atmosphere

*The look of the sun, moon, stars and gradient was repainted in D60; the set-up below still holds.*

- **Before:** the sky atmosphere simulated the sky from the sun (with its physical sun disk), and a volumetric cloud layer from the level template drew realistic clouds.
- **After:**
  - `M_SkyDome` (unlit, two-sided, `Is Sky`) on the controller's `Dome` component draws the whole sky from `MPC_Sky` in one Custom node: a smooth horizon-to-zenith gradient (square-root curve, so the pastel horizon band the top-down camera sees stays wide), a warm glow towards the sun, a crisp sun disk with three stepped halo rings, a moon shaded as a ball lit from the sun's side with a hard terminator (so it shows its phase, lit limb towards the sun), and hashed twinkling stars that fade in with `Night`. A small dither stops the gradient banding. Sizes and strengths are named constants at the top of the Custom node (`SunRadius` 2°, `MoonRadius` 2.6°, `StarDensity` 140, ...), not material parameters (see D26).
  - The dome follows the player camera in play (the controller ticks after the camera), so a big map never shows its edge; in the editor it stays on the controller.
  - Because it is a sky material, the real-time sky light captures it, so the ambient light takes the sky's colours.
  - The height fog stops at half the dome's radius (`FogCutoffDistance`, set by the controller): fogged, the dome washed out to the fog colour. The ground is unchanged, since the toon material draws its own haze there.
  - The sky atmosphere and the volumetric clouds were hidden in GenerationTest at first (component `Visible` off), then deleted along with the template's own sky sphere, which sat behind the dome (D41). Lens flares are off on the controller's post-process.
  - **Engine quirk (UE 5.8, found 2026-12-03):** a sky material (`Is Sky`, drawn in the sky pass) renders black when it reads the *last* vector of a material parameter collection. Every collection therefore ends with an unused vector `Reserved` (`CollectionReserved`), and the setup commandlets keep it last whenever they add parameters (`MaterialSetup::KeepReservedLast`). The black sky after the wind work came from `WindPuffDir3` being added after the sky's colours; an earlier theory (an incomplete shader map at start, patched by re-applying the dome material once it compiled) was wrong, and that workaround was removed.
- **Why:** a painted sky gives the pastel look by colour and keeps it in step with the ground through `MPC_Sky`; a simulated atmosphere only gives its own physical colours. One unlit material on one mesh costs next to nothing.
- **Cost:** the dome drew no clouds yet (added in D26). Stars are fixed in the sky and do not turn through the night. The noon sky is pale near the horizon: the curves can be made bluer if it looks grey in play. At sunset, with the sun about 2° up, the ground shows streaky cast shadows.

### D26. Clouds are drawn on the dome; their shadows are drawn by the toon material

*The noise clouds and shadows became puffs in D60; the set-up below still holds.*

- **Before:** a clear sky, and sunlight on the ground was only broken by terrain.
- **After:**
  - `M_SkyDome` draws a cloud layer: four octaves of value noise on a flat layer above the camera, cut with a hard edge (`CloudEdge` 0.03) for clean shapes. A second sample nudged towards the sun splits each cloud into a lit side and a shaded side. Coverage comes from `MPC_Sky.CloudCover` and drift from `Wind`. Clouds are white tinted by the sun by day, take the horizon colour while the sun is low, and are moonlit blue at night. They fade out low in the sky, where the flat layer would stretch into streaks, and they cover the sun, moon and stars.
  - `M_PP_Toon` draws the cloud shadows: the same noise on the ground (patches of about 20 tiles drifting at about 1.5 m/s per unit of wind), projected along the key light from a layer 3,000 units up, so it slides as the sun gets lower and also moves under the moon. A shadow cuts the `Sunward` term (`ShadowStrength` 0.85), so shadowed ground falls into the mid and shadow bands like any other shadow.
  - `ASkyController` writes `CloudCover` and `Wind` to `MPC_Sky`; they were fixed values (0.35, yaw 30, speed 1) until the weather took them over in D27.
- **Why:** from the top-down camera, cloud shadows drifting over the fields are how clouds show most, so they must read as toon shadows. A light function on the sun would do it with an extra lighting pass and only darkens the light, so whether a patch reached the shadow band would depend on the threshold. In the toon material, one noise lookup per pixel decides the band directly. A light function was tried first, and under this set-up its output was unreliable (the sun's cast shadows vanished, and a world-position test pattern did not show).
- **Cost:** sky clouds and ground shadows match in kind (same noise, wind and cover), not cloud for cloud. Shadow edges are soft. Translucent and unlit surfaces get no cloud shadow, since only the toon pass draws it. The sky's and the toon's Custom nodes now take their tuning as named constants in the code, not material parameters: scalar parameter nodes added to these materials by script all reached the shader as 0 (the moon's radius became a division by zero and turned the whole sky black), and re-setting their defaults did not help. Collection parameters (`MPC_Sky`) are unaffected. The noise helper is repeated in both materials, because a Custom node cannot declare functions and helper structs inside it did not work here.

### D27. The weather is a function of the seed and the day, and rain waters the fields when it begins

- **Before:** every day was the same; farmland was only watered by the watering can.
- **After:**
  - `WeatherRules` rolls a day's weather from the world seed and the day number with independent, well-mixed hashes: the type by `FWeatherWeights` (Clear 50, Cloudy 25, Rain 20, Storm 5), the wind direction, and on rain and storm days when the rain begins (at dawn on 35% of them, otherwise between 10% and 60% of the day, about 8:00 to 18:00). A wet day is cloudy until then and turns to rain over about 30 game minutes (`TransitionDays`); the rain lasts until the end of the day.
  - `UWeatherSubsystem` (game and PIE, next to the day cycle) gives today, tomorrow and the weather now. Once the rain begins it waters every dry farmland tile in one `MutateTiles` call (`Simulation`, step `Rain`). Farmland tilled while it rains, or brought back by a save, is queued and watered on the next update, not inside the change broadcast. The overnight drying is a `Simulation` change and is ignored, so yesterday's rain never undoes it. The night then runs as before: crops grow from the water, the land dries.
  - The sky follows it: `USkyLookData::WeatherLooks` holds a cloud cover and wind speed per weather (Clear 0.2 / 0.8, Cloudy 0.6 / 1.2, Rain 0.85 / 1.8, Storm 0.95 / 3), blended from the weather before to the weather now; the wind blows the day's direction.
  - The log names each day's weather and the forecast; `CFG.Weather.Report` prints it on demand.
- **Why:** deriving the weather instead of storing it means no save change and no drift: a load mid-day finds the same weather, watering again after a load changes nothing (only dry farmland is watered), and the bed's forecast (step 6) is just tomorrow's roll. Rain starting during the day (chosen over watering at dawn) makes the forecast matter and gives rainy days a beginning.
- **Cost:** no mid-day clearing; a rainy day rains until night. The weights became seasonal in D51. The weather is only visible as cloud cover and wind until step 5 adds rain, wetness and storms, and only in the log until step 6 puts it in the HUD. Rain watering was checked by the specs, not yet on a rainy day in play.

### D28. Rain, wet ground and lightning are drawn by the toon material

*Streaks and splash rings were redrawn in D60, which also added falling snow and moved the rings onto water and puddles.*

- **Before:** the weather only changed the cloud cover and the wind.
- **After:**
  - `FWeatherLook` grew the weather's whole look: `LightScale` (sun and moon let through; below 1 the light also goes flat, the shadow band moving towards the lit band), `Desaturation`, `FogScale`, `FogPaleness`, `RainAmount` and `LightningPerMinute`, with defaults per weather (Cloudy: light 0.7, grey 0.25, fog x1.3; Rain: 0.45, 0.5, x2, rain 0.6; Storm: 0.3, 0.6, x2.4, rain 1, 4 strikes a minute). `USkyLookData::ApplyWeather` applies it to the moment's look before the controller sets the lights and `MPC_Sky`, so the sky dome, the fog, the ambient light and the toon bands all turn overcast together.
  - `M_PP_Toon` draws the rest from two new `MPC_Sky` values (`Rain`: amount, screen slant, flash; `Wetness`):
    - rain: thin streaks in screen space, three layers of size and speed for depth, leaning with the wind across the camera (the controller works out the slant from the day's wind and the camera's right), fewer and paler than real rain, brightening what is behind them so they stay faint at night; drawn over the sky too;
    - splashes: small rings spreading on ground facing up within about 15 to 35 metres of the camera;
    - wet ground: surfaces facing up darken and deepen towards the watered farmland colour (122,80,54 to 86,58,44), so tiles, crops and props get wet with no change to their materials;
    - lightning: for a moment everything goes into the lit band and the whole screen brightens; the sun also gets a burst.
  - `WeatherRules::GetWetness` makes the wetness a function of the days and the time, like the weather: it soaks up over about 48 game minutes once the rain begins and dries over the first 3 hours of the morning after a wet day. Nothing is saved.
  - Lightning strikes at random (it does not need to repeat after a load) while a storm rains; an optional `ThunderSound` on the controller plays 0.8 to 3 seconds later. None is set yet.
  - In the editor, `PreviewWeather` and `PreviewWetness` on the controller show any weather.
- **Why:** the plan named a Niagara system around the camera and wetness in every tile material. No Niagara authoring was available through the tools, and the map is render-thread bound, so particles are the expensive choice; screen-space streaks and procedural splashes are a few instructions in a pass that already runs, and read clearly from the top-down camera. Wetness in the toon material reaches every surface from one place, the same reason the bands live there (D15).
- **Cost:** the streaks are flat on screen (no depth, they do not hide behind objects), and splashes were drawn on every surface facing up, roofs and water included (since D36 they keep to the level planes of the ground). There is no thunder sound asset, so storms are silent. Lightning was not seen in play (it needs a storm day) and the frame time with rain was not measured with `stat unit`: unreal-mcp can run neither console commands nor key presses.

### D29. The weather is shown where the farmer plans the day

- **Before:** the weather was only in the log.
- **After:**
  - `WeatherRules::DescribeDay` names a day's weather for the player ("Clear", "Rain all day", "Storm from 14:30", the time rounded to the minute) and `DescribeNow` names what the sky is doing now (the weather it has turned to, or the one before while it turns). The log and `CFG.Weather.Report` use the same text.
  - The HUD's bottom line reads "Day 6   Clear   250g"; the panel widens so energy and day never overlap.
  - The morning summary after a night opens with "Weather: ..." for the new day.
  - The bed's info panel adds "Tomorrow: ...": `FStationContext` carries the weather subsystem, and `FarmStations::Describe` adds the forecast for the bed when there is one.
- **Why:** the weather matters where the choices are made: at the bed before sleeping (will tomorrow's rain water the fields, or is the can needed?) and at dawn (when does today's rain come?). Text through one pure function keeps the three places consistent and testable.
- **Cost:** words only, no weather icons yet. The morning summary and the bed's panel were checked by the specs, not seen in play (they need a night or a hold on the bed, which unreal-mcp cannot do).

### D30. Water is coloured by its distance to the banks, kept at tile corners

- **Before:** every water tile was one flat colour (`MI_Water` on `M_TileColor`), so banks did not read from above.
- **After:**
  - `FTileWaterBankField` (pure, `TileWaterBanks.h`) gives every tile corner its distance to the nearest bank, in tiles: a corner touching any tile that is not water is 0, the rest come from a two-pass chamfer (steps 1 and √2), capped at `ATileVisualGrid::WaterBankMaxDistance` (4). Tiles beyond the map edge count as water, so the sea runs off the map without foam. A chunk reads the grid that far past its border, so both chunks agree on their shared corners.
  - Water components get 8 floats of per-instance custom data: the tile's four corner distances, its minimum world corner, the tile size and which of its 8 neighbours are land (`GetLandNeighborMask`, a bit each). Water is its own tile type, so its components are its own and other tiles carry nothing extra. No change to `FTileData` or saves.
  - `M_Water` (opaque, default lit, like `M_TileColor`) finds where in its tile a pixel is from its world position. The colour comes from the four corners blended across the tile: shallow turquoise up to about 1.5 tiles from the bank, deep teal beyond. The foam comes from the mask: the exact distance from the pixel to the neighbouring land squares, foam within about 0.2 tiles, and a faint broken second ring at about 0.45. The edges wobble with slow world-space sine noise and the foam breathes over time. Colours and widths are named constants in its Custom node (scalar parameters made by script read 0). Without custom data (tile size 0) it draws deep water with no foam. `MI_Water` is now an instance of it.
- **Why:** a distance per tile would make the colour step follow the tile squares; corners shared between tiles give a field that is smooth inside a tile and continuous across tile and chunk borders. Corners alone cannot draw foam on a river one tile wide (every corner touches land, so the whole river was foam), hence the mask; any land within a tile of a shared edge is a neighbour of both tiles, so the foam has no seams either. Opaque keeps the toon post-process banding and haze on water and keeps it cheap.
- **Cost:** water never changes at runtime; if it does, chunks within `WaterBankMaxDistance` of a changed tile must be rebuilt too, not only the tile's own chunk. Eight floats per water instance, of which three could come from a grid origin parameter instead. Rivers one or two tiles wide are all shallow colour.

### D31. Each body of water is level with its shore or one level below it

- **Before:** every sea, lake and river sat one level below its lowest bank (D17), and the Terraces step limit lowered every higher bank to one level above the water, so every shore was the same small cliff.
- **After:**
  - `ULakesAndRiversPass` gives every body of water a bank height of 0 (level with its lowest bank) or 1, from `PickBankDrop`: the seed and the body's first tile, with `FlushShoreChance` (0.35) for 0. Keyed per body, so one body's choice does not move when another appears or disappears.
  - Seas from the Terrain pass (one level below the base after Elevation) are levelled against their lowest bank by this rule; lakes use it directly. A river takes the bank height of the lake or sea it ends in, so water never steps up where a river ends; a river that runs off the map picks its own. Where two rivers join, the lower one wins downstream, which leaves a one-level step on the higher branch.
  - Water is still never above a bank: flush lakes sit at the lowest bank, flush rivers are capped by their banks, and widened river tiles by their own banks too.
- **Why:** varying the height per body, not per tile, keeps every rule the map already has (flat lakes, rivers that never rise, the Terraces step limit, walkability, the water blockers) and needs no exceptions. A flush lake also gets a mix of shores: a beach where its banks were at its own level, one-level banks where the Terraces pass lowers higher ground.
- **Cost:** the steps where a flush river meets lower water are plain cliffs until waterfalls exist (roadmap step 3, water look step 6). Two-level banks were left out: they would need the Terraces step limit relaxed at water edges and taller water blockers. The terrain report numbers in D17 were measured before this change.

### D32. Resources are placed by a generation pass and mark their tiles occupied

- **Before:** nothing stood on the generated map except the stations the game mode places.
- **After:**
  - `UResourceTypeData` (one asset per kind: density per biome, allowed surfaces, fertility and moisture ranges, distances to water and roads, spacing, clumping, cliff tops, whether it blocks walking, mesh variants and scale) and `UResourceSet` (the list, placed in order) live in `Source/ChillFarmGame/Resources`.
  - `UResourcePass` runs last, after Farm Sites. Per type, every tile rolls its own chance from a hash of the seed, the type's id and the tile (times the biome density and an optional clump noise); the tiles that pass are taken in a random order and kept when no resource of the same type is closer than `MinSpacing` (random sequential placement, which spreads them like blue noise). Never on water, roads, farmland, slopes or occupied tiles, nor on the plot of a good farm site or the chosen one plus `SiteMargin` (1). Last, every kept site that could reach a road must still reach one: for one that cannot, a 0-1 search finds the walk to the road network through the fewest blocking resources and those are dropped. The kept resources mark their tiles `Occupied` (step Resources, reason the type's id) and go into `FTileGenerationContext::Resources` in grid order, as `FTileResource` (tile, type, mesh variant, seed).
  - The context also carries the generator's `ChosenFarmSite`, so the chosen plot stays clear whatever its score. Without a resource set the pass does nothing, so levels without one generate as before.
  - The terrain report gets a Resources column, filled once `GenerationTest/DA_ResourceSet` exists.
- **Why:** resources change the gameplay map (what can be tilled, where the farmer can walk), so they are placed where the rules that protect it already live: tile data and passes, deterministic and tested without a level (see WorldFilling.md). The chance per tile, keyed by the type's id, means adding, removing or retuning one type never reshuffles the candidates of the others; only the tiles they lose to earlier types change.
- **Cost:** the pass alone kept nothing at runtime and drew nothing; D33 adds both. Only farm sites are guaranteed a way to a road; a dense forest may still wall off land elsewhere. `FindSites` ignores `Occupied`, so the inspector still shows a poor site's plot as a site with trees on it. Yields, tools and regrowth come with interaction (step 5).

### D33. Resources live in a tile-keyed subsystem and are drawn by placeholders until PCG

- **Before:** the Resources pass (D32) left its list in the generation context; nothing kept it, drew it or named it.
- **After:**
  - `UResourceSubsystem` (world subsystem, next to `UCropSubsystem`) holds the resources by tile, plus a copy of what was generated (`WasGenerated`), so the save in step 5 can store only the differences. The generator hands over the pass's list right after `SetGrid` (`SetGeneratedResources`; their tiles are already `Occupied` in the grid). `RemoveResource` and `AddResource` keep the tile's `Occupied` flag in step through `UTileWorldSubsystem`, so history and saves see the change; `AddResource` refuses ground a resource cannot stand on (`ResourceRules::CanStandOn`, shared with the pass) and occupied tiles. It follows the tile world like crops: a resource whose tile stops being ground it can stand on or loses `Occupied` because of someone else (an editor tool, a loaded save) is dropped, and a dropped or replaced map drops them all. `OnResourcesChanged` lists the tiles, `OnResourcesReset` says redraw everything.
  - `AResourceVisuals` (transient, spawned by the subsystem in game, PIE and editor worlds) draws them: one instanced component per type and mesh, the type's mesh for its variant when it has one, otherwise its placeholder shape (`PlaceholderShape`, `PlaceholderSize`, `PlaceholderColor` on the type: an engine cone, sphere, cube or cylinder in a tinted `BasicShapeMaterial`). Each stands on its tile's surface whatever the mesh's pivot, turned and scaled by its seed within the type's `ScaleRange`. A change rebuilds only the types it touched; instances past 100 m are culled. Blocking types collide (`BlockAll`), the rest do not.
  - The tile wheel's info names the resource ("Oak tree stands here", "Berries grows here" for one that does not block) instead of "Something stands here", which stays for stations.
  - The game mode no longer puts a station on a tile with a resource.
  - **Starter data:** `GenerationTest/DA_ResourceSet` with `Resources/DA_Resource_Oak` (cone, forest 0.22, plains 0.02, clumped), `_Pine` (tall cone, mountains 0.12, forest 0.06), `_Rock` (flat sphere, mountains, desert, a few elsewhere) and `_Bush` (small sphere, plains, forest, desert), set on GenerationTest's Resources pass. `UResourcePass` is `BlueprintType` so editor Python can set it. The pine, bush and rock types now use the first generated meshes (`World/Trees/SM_PineUmbrellaA`, `World/Bushes/SM_BushScrubA`, `World/Rocks/SM_RockLimestoneA`, see AssetPipeline.md); the oak is still a placeholder cone.
- **Measured at 1024 x 1024** (seeds 1..12, starter set): 67,000 to 70,000 resources per map (about 25,000 oaks, 17,500 pines, 17,500 bushes, 7,000 rocks), the Resources pass 0.24 to 0.27 s (generation about 3.6 s per map), no resources cleared to keep sites joined to roads, the farm site check still passes for every seed. The site map pictures (`Saved/Reports/FarmSites_Seed1.png`) show resources as dots in their colour.
- **Why:** the subsystem is the part that does not depend on how resources are drawn, so it is built now; the PCG test (WorldFilling step 1) only decides what replaces `AResourceVisuals`. The placeholder drawer is the same shape as the plan's fallback (instanced meshes from the same data), so nothing in it is wasted whichever way that goes.
- **Cost:** (PCG now draws resources and `AResourceVisuals` is gone, D35.) The placeholder drew the whole map's resources (culled by distance, not streamed with the chunks) and rebuilds a whole type on a change: fine for a tree chopped now and then, too slow for many changes per frame. Resources do not change the navigation mesh, so click-to-move can plan a path through a tree and stop against it. Frame time with about 68,000 placeholder instances is not measured yet (step 7). A home tile at the PlayerStart (no farm site chosen) can still have a tree on it. Saving removed and added resources comes with interaction (step 5).

### D34. Terraces never leave water above its banks

- **Before:** the Lakes and Rivers pass put every lake and river at or below the land beside it, but the Terraces pass ran after it and clamped every tile, water included, to one level per step by lowering only. Where land fell away steeply behind a bank (a river along the edge of high ground), the clamp cut the bank down a level while the river stayed: a river on a one-tile embankment above the land beside it. `ChillFarmGame.Checks.WaterBelowBanks` found 680 to 880 such water edges on every one of seeds 1..12 at 1024 x 1024, every one of them land lowered by Terraces.
- **After:**
  - The Lakes and Rivers pass leaves its water rules in the context: `WaterBody` (the flat body, lake or sea, of each water tile) and `WaterNeverAbove` (pairs where the second tile is never above the first: each step of a river's flow, its last tile into the lake or sea it ends in, a widened tile beside its path tile).
  - Terraces clamps with `TileAlgorithms::ClampLevelsWithWater` instead of `ClampLevelSteps`. Besides "at most MaxStep between neighbours" it keeps "water at or below every land tile beside it", "one level for a lake or sea" and the `WaterNeverAbove` pairs. All are rules of the form `level[b] <= level[a] + weight` (weight MaxStep or 0), so the answer is, for every tile, the lowest "start level plus weights" over all paths: one Dijkstra with a bucket queue (levels are small, weights 0 or 1). Only lowers, like before: where a bank must come down, the water beside it comes down with it, then everything that flows from it, and the land around the lowered water is cut into valley walls in the same run. Without water it gives exactly the old clamp (tested).
  - The check runs over seeds 1..12 at 1024 x 1024 (`ChillFarmGame.Checks.WaterBelowBanks`, about a minute), and the Generation spec checks 8 seeds at 128 x 128.
- **Why:** water belongs in the low ground. Raising the banks back would keep the river on its ridge with terraces down from it; lowering the water with them puts it in a valley, which is what the Terraces pass was meant to do around rivers (D17). One solver for all the rules avoids a fix-up loop between the clamp and the water.
- **Measured at 1024 x 1024:** 0 water edges above their land on seeds 1..12 (was 680 to 880 each). Terraces takes about 0.7 s instead of 0.5 s; generation stays about 3.8 s. Farm sites and good sites per seed unchanged.
- **Cost:** a river that has to come down at one point stays lower all the way to its mouth, and a lake it ends in comes down with it, so a few lakes sit a level lower than before. The rules only hold if the Lakes and Rivers pass ran in the same pipeline; Terraces on its own (tests, tools) still keeps water below the land beside it, without river flow or flat bodies.

### D35. Runtime PCG draws resources and decoration, from graphs built in code

- **Before:** `AResourceVisuals` drew every resource on the map (D33), and nothing else stood on the ground.
- **After:**
  - The PCG plugin is on. `UWorldFillSubsystem` (world subsystem, game, PIE and editor worlds) spawns a transient `AWorldFillActor` over the map with two runtime-generated, partitioned PCG components on one hierarchical grid of 3,200 units (32 tiles, a visual chunk): resources within `ResourceRadius` (9,000) and decoration within `DecorationRadius` (5,000) of the pawn (and of the editor camera with `bPreviewInEditor`). Settings: Project Settings → Game → World Fill (`UWorldFillSettings`).
  - The graphs are built in C++ (`AWorldFillActor::BuildResourcesGraph`, `BuildDecorationGraph`) from three custom nodes in `WorldFill/PCGWorldFillNodes`: Tile Points, Resource Points and Decoration Points. The mesh and the placeholder tint pick per point by attribute (`Mesh`, `Material`); blocking resources collide, decoration and the rest do not, nothing affects navigation. Placement rules live in `WorldFillRules` (pure, tested); the resource look (mesh or placeholder shape and tint, placement on the surface) moved from `AResourceVisuals` into `ResourceLooks`.
  - Decoration comes from `UDecorationSet` (layers of meshes with density per biome and tile, soil, water, road, slope and clump rules); `GenerationTest/DA_DecorationSet` has seven layers using the first ground meshes (`World/Ground`).
  - Changes redraw only their cells: `OnResourcesChanged` regenerates the resource cells of the changed tiles; tile changes regenerate decoration cells only when a field decoration reads changed (a per-tile key), so watering costs nothing. A world rebuilt or reset re-fits the actor and regenerates everything.
  - `UResourceSubsystem` no longer draws, and `AResourceVisuals` is deleted: PCG is the only drawer.
  - A level without a PCG world actor gets a transient one, so GenerationTest is unchanged on disk.
  - Tools: `CFG.WorldFill.Report` logs what PCG drew per mesh and the frame time (also `Saved/Logs/WorldFillReport.txt`); `CFG.WorldFill.ClearAround N` removes the resources within N tiles of the pawn as gameplay would. `-CFGExecAfter="<sec>:<command>;..."` runs console commands that many seconds after the map loads, for checking a `-game` run without a console.
- **Measured at 1024 x 1024** (seed 5, standalone game, 1280 x 720, 2026-12-02): 11 cells around the player with 6,262 instances (4,100 meadow grass, 1,450 other decoration, 700 resources) in 208 instanced components. 9.8 ms per frame with about 1,000 draw calls; the old `AResourceVisuals` on the same view was 8.9 ms with about 490 draw calls and no decoration (before resources: 10.5 ms, roadmap 8). Clearing 6 resources redrew their cell within 0.3 s: the 6 meshes gone, 14 grass tufts added on the freed tiles. Specs: 311 passing.
- **Why:** PCG streams the instances around the player with the chunks instead of drawing the whole map, and scatters decoration by rules without anything in `FTileData` or the save. Placement of resources stays in the C++ pass (D32), where farm sites, roads and saving already work. Graphs built in code keep the whole setup in source: reviewable in diffs, tested by specs, no binary graph asset to merge. They can still be moved to an asset later if an artist wants to edit them.
- **Cost:** every cell has its own instanced component per mesh, so draw calls about double. The decoration redraw on a tile change does not widen to neighbours whose water or road distance changed (reeds and pebbles stay until the cell regenerates for another reason). The custom nodes run on the game thread and are not cached. The editor preview around the camera is wired (`bTreatEditorViewportAsGenerationSource`) but not checked yet. The home tile at the PlayerStart can still have a tree (D33). Grid sizes, radii and cull distances are first guesses (WorldFilling step 7).

### D36. Wind is one gentle function, eased and integrated on the CPU, drawn as sway in M_ToonProp

- **Before:** the wind was the day's direction and the weather's speed, written straight to `MPC_Sky.Wind`; the clouds drifted by `Wind x Time` and nothing on the ground moved. Because the drift was speed times the whole clock, the rain transition (speed 1.2 to 1.8) slid the cloud layer and its ground shadows by 0.6 x every second played so far, in about half a minute.
- **After:**
  - Two GDC talks shaped it. From *Blowing from the West* (Ghost of Tsushima): one base wind whose strength is varied by moving noise, so gusts are visible as waves rolling over a field, and one wind definition sampled by everything. From *Wind Simulation in God of War*: local wind motors, so the player sees their own actions in the wind. Their 3D fluid grid was left out: from the top-down camera a field of gusts plus a few local pushes reads the same, at a fraction of the cost.
  - `WindRules` (pure, `Sky/WindRules.h`): the steady lean (a share of a plant's height) is `MaxLean x (1 - exp(-speed x LeanPerSpeed))`, so it grows with the weather but never reaches the cap (0.12): at full strength a clear day leans 3.6%, a storm 8.9%, a storm gust at most 14%. Gusts are two octaves of value noise (a float-only hash, so the shader gives the same numbers), cut into calm patches and gusts, drifting downwind at 300 cm/s per unit of wind and repeating every 64 gust sizes so their offset wraps without a seam. Puffs are discs that push outward, along a direction and/or round their centre (`(1 - x^2)^2` falloff), at most four at once.
  - How windy it is varies on two scales, and only ever calms the weather's wind. Each day rolls a `WindStrength` with the weather (`FDayWeather`, 0.5 to 1.1 of the weather's speed, the roll squared so about 70% of days are below 0.8: most days are calm, a few breezy). On top, lulls (`WindRules::GetLull`, two slow sines) let the wind drop to 65% and pick up again over a few minutes (`LullDepth` 0.35, `LullSeconds` 150). So a calm clear day leans about 1.5%, the median one about 2.4%.
  - `FWindState` is integrated frame by frame (`WindRules::Advance`): yaw and speed ease towards the weather over `EaseSeconds` (4 s, the short way round), the direction wanders up to 12 degrees either side of the day's, and the cloud offset, gust offset and sway phases are added up rather than computed from the clock. A change of speed or direction never jumps; that also fixes the cloud slide above.
  - `UWindSubsystem` (game and PIE) advances it towards `UWeatherSubsystem`'s direction and the sky look's `WeatherLooks` wind speed times the day's strength, keeps the farmer's step puff (parts the plants around their feet while walking) and adds a tool puff when a farm action succeeds (a short rustle around the tile). `SampleAt` gives gameplay the same wind as the shader. `CFG.Wind.Report` logs it; `CFG.Wind.Debug 1` draws the field around the player.
  - `ASkyController` stays the only writer of the collections: `MPC_Sky` keeps `Wind` (direction, speed, lean) and `WindDrift` (cloud and gust offsets), which the sky reads; `MPC_World` (`Content/ChillFarmGame/Rendering`, `WorldParameters` in `SkyController.h`) holds what only the ground and props read: `WindSway`, `WindGust`, four `WindPuff`/`WindPuffDir` slots and `Ground`. A material can read at most two collections, and the ones on the ground read both. Both end with `Reserved` (D25). Values come from the subsystem in play and from its own preview wind in the editor (it now ticks in the editor for that, wind only). The rain's slant follows the eased wind.
  - `M_ToonProp` bends low plants (instances up to 180 cm tall) by their height above the lowest point (`h^2`, so the base stays put), plus a rocking wave travelling downwind and a small flutter, and lowers the tip so the plant keeps its length; capped at a third of the height and `MaxWorldPositionOffsetDisplacement` 80 cm. Trees (260 cm and up, blended between; `WindRules::GetTreeBlend`) do not bend: the crown and branch ends are pushed downwind and held there, farther in gusts, and wobble slightly about that push along the wind, with the ripple travelling downwind (`GetCrownOffset`: wobble 30% and flutter under 4% of the push, so wind and gusts never carry a leaf upwind of rest; local puffs push their own way). They are weighted by position (`GetCrownWeight`: nothing below about a third of the height or near the trunk's axis under the crown, full on the outer and top parts) and capped at 35 cm. In strong wind (steady lean 0.042 to 0.072, above any clear day) the push grows to 2.5 times, the wobble and flutter shares double and the cap rises to 70 cm (2026-12-11, not seen in play) (T-024, 2026-12-05; in a forced storm on a day of minimum strength, lean about 0.048, crowns stood shifted downwind by a few to 25 px at 1920x1080 and trunks did not move; a full-strength gust was not seen). Height and up come from the instance (Bounds node set to Instance Local, Transform from Instance space): Object Local bounds on an instanced mesh are the whole component's, which made every tuft count as metres tall and bend to the 80 cm clamp (the first build looked far too windy). How much a mesh moves is per-instance custom data 0, from `WindResponse` on resource types (0 by default; oak 0.25, pine 0.18, bush 0.45, rock 0), decoration layers (0.8 by default; meadow grass 1, pebbles and mushrooms 0) and crops (0.6). The PCG spawners pack the `Wind` point attribute into it; `ACropVisuals` writes it itself. Without custom data the material does not move, so stations and placeholders stay still.
  - Sway stops beyond `ResourceSwayDistance` (6,000) and `DecorationSwayDistance` (3,500), Project Settings > Game > World Fill: moving instances redraw their virtual shadow pages every frame.
  - The assets are set up by `UWindSetupCommandlet` (`-run=WindSetup`, editor module; the helpers it shares with `-run=PuddleSetup` are in `Setup/MaterialSetupUtils`): the collection parameters (moving the ground's ones from `MPC_Sky` to `MPC_World` and retargeting the nodes that read them), the cloud drift in `M_SkyDome` and `M_PP_Toon` (`WindDrift.xy` instead of `Wind.xy * Wind.z * Seconds`), the sway node in `M_ToonProp` (the HLSL lives in the commandlet's source), the splash ground test in `M_PP_Toon` and the starter responses. It updates what is already there and saves nothing when nothing changed, so it can be run again after changing the shader code.
  - Tuning: Project Settings > Game > Wind (`UWindSettings`), read every frame. `MaxLean` is the one knob for how windy the farm looks.
  - Rain splashes stay on the ground: `MPC_World.Ground` holds the tile grid's origin height and level height, and `M_PP_Toon` drops splashes on pixels more than a few cm off every level plane, so beds, crates, roofs and canopies stay dry. Without tiles the test is off.
  - `CFG.Weather.Force 1..4` (debug) makes today clear, cloudy, rain or storm from dawn; 0 goes back to the seed.
  - Painted wind lines (play only): `UWindGustComponent` on `ASkyController` draws flat ribbons around the farmer, 6.5 m over the highest ground under each (at least over the farmer's), to clear the crowns; the lift runs along the camera's view with a matching shrink, so on screen they sit and size as at 4.5 m, and it is less when zoomed in close. A line draws itself in place from its upwind end, holds, then thins and fades; the wind sets how fast, how heavy, how often and which of 13 shapes (`WindGustShapes`: 4 breeze, 4 windy, 5 storm; curls and loops rare). At most 7 ribbons, none covering the farmer on screen, none under wind 0.3. The rules are pure (`WindGustRules`, specs `ChillFarmGame.Sky.WindGusts`). Meshes are pooled and built once per spawn; per frame only custom primitive data changes. The brush `M_WindGust` (unlit translucent, dimmed by `LitTint`) is made by `-run=WindGustSetup`. `CFG.WindGusts.Enable 0` hides them; `CFG.WindGusts.ForceWind 0.8..3` previews a strength.
  - Specs: `ChillFarmGame.Sky.Wind` (29): the tree blend and crown weight (base and trunk still, crown free, monotonic outward), the crown's push (never upwind, larger in a gust, capped, ripple moving downwind, puffs their own way), the lean's cap and the weather's leans, gusts in range, travelling with their offset and wrapping without a seam, easing the short way without jumps, cloud drift smooth through a change of speed, wander bounds, puff falloff, swirl, fading and slots, step puffs, the sample, the day's strength and lulls that only calm and never jump; the weather specs check the day's strength range and spread. The world fill graph specs check the packing and the sway distances. All 333 specs pass.
- **Checked in play** (GenerationTest, standalone game, 1280 x 720, 2026-12-02): the three materials compile with no shader errors and draw as before; `CFG.Wind.Report` on day 1 (clear) gave the wind towards 149 degrees (the day's 155 with the wander), speed 0.8, lean 0.036. Two frames 0.6 s apart with the camera still show canopy edges and ground cover moving while trunk bases and the farmer stay on the same pixels. After the per-instance fix and the day's strength (same day 1, strength 0.5, in a lull): speed 0.30, lean 0.015; with `CFG.Weather.Force 3` speed 0.71, lean 0.033. Between frames canopy and grass edges move by about a pixel. In the rain the splash rings sit on the grass and the raised tile, none on the bed, crates or roofs. Frame time with sway, the step puff while walking and the tool puff were not checked in play (no input in a scripted run).
- **Why:** a function of position and integrated offsets gives the CPU and the GPU the same wind for a few dozen shader instructions per vertex, keeps everything nothing has to save, and can be tested without a world. Integrating instead of using the clock is what lets the weather change the wind while it is on screen. A per-instance response, not a material parameter, keeps one material for every prop (scalar parameters made by script read 0 here, D26) and lets the data decide what is stiff.
- **Cost:** the shader repeats the noise and puff code of `WindRules` by hand; changing one means changing the other (the commandlet holds the shader copy next to a comment). Only real meshes on `M_ToonProp` sway: placeholder shapes, the crops' current meshes and anything on another material do not. The step puff follows the first player's pawn only. Nothing pushes back on gameplay yet (no wind on particles, smoke or the rain's splashes). The splash test only knows level planes: ramps and anything not on a whole level get none, and a prop whose top happens to sit on a level would get them, and gusts do not darken or brighten the grass the way Tsushima's fields do. The shaders could not be compiled by the commandlet (no GPU in a commandlet); they were checked in a `-game` run.

### D37. Puddles gather on bare ground, by tile, and fill and dry with the weather

- **Before:** rain darkened the wet ground (D28) and the farmland was watered, but no water lay anywhere; splash rings were the only sign of standing water.
- **After:**
  - **Where** (`TilePuddles`, pure grid maths, `WorldGeneration/TilePuddles.h`): bare ground holds water and nothing else does. Each type has a capacity (the share of the tile that full puddles cover, before the shader's coverage): road 0.65 (ruts), dirt 0.55, farmland 0.5; grass, sand, rock and water 0, and slopes 0 because they shed it. A tile with higher ground among its eight neighbours is a low spot: each one adds 0.08 (a slope at the same height counts, since it drains in). A per-tile hash scales the result by 80 to 120%, so a stretch of road does not flood evenly. Each tile also records its *dry sides* (a 4-bit mask): sides whose neighbour holds no water, stands on another level or is off the map.
  - The tile visual grid gives every road, dirt and farmland instance two floats of per-instance custom data, [capacity, dry sides], when it builds a chunk, the same way the water gets its bank distance (D30). Like the banks, it is derived from the grid, so nothing is saved, and a tile edit rebuilds the neighbouring chunks too. Grass and every other type get no custom data and read 0.
  - **When** (`WeatherRules::GetPuddleLevel`, pure): how full the puddles are, from yesterday, today and the time of day, the way `GetWetness` is (D28). While it rains they fill over `PuddleFillDays` (0.12 of a day, slower than the ground soaks) towards `RainPuddleLevel` 0.75 or `StormPuddleLevel` 1. Afterwards they dry over `PuddleDryDays` (0.35), longer than the ground's `DryDays`, so the morning after a rain shows dry soil with puddles still on it. Rain that starts while puddles are still drying fills from the level they had then, so the level never dips. `UWeatherSubsystem::GetPuddleLevel` applies it; `CFG.Weather.Report` logs it.
  - **Drawn** by `M_TileColor` (every tile's parent material) in one Custom node, `CFG Puddles`, between its colour parameter and the base colour. A 2-octave value noise on a 70 cm world-space lattice decides where water lies first: the water covers the noise below `capacity x level x Coverage` (0.7), so puddles start as small pools in the noise's hollows and spread as they fill. Near a dry side the noise is raised over the outer 30% of the tile, so pools end before the grass instead of being cut by it. Pools have a hard edge (the toon look), a band of darker wet soil around them, and a dark colour tinted by the sky's horizon hue. It is base colour only: the toon bands light it, as they do the wet ground.
  - `ASkyController` writes `MPC_World.TileGrid` (the grid's origin and tile size, so the shader knows where a pixel is in its tile) and `MPC_World.Puddles.x` (the level; `PreviewPuddles` in the editor).
  - Set up by `UPuddleSetupCommandlet` (`-run=PuddleSetup -AllowCommandletRendering`, editor module, the HLSL in its source): adds the two parameters to `MPC_World` (keeping `Reserved` last), inserts the node and turns on instanced-mesh usage. Run again, it updates the node's code, and saves nothing when nothing changed.
  - `CFG.Puddles.Report` logs how many tiles of each type hold water and the nearest full-capacity tile of each type, with a `BugItGo` line to go and look. `-CFGExecAfter` commands now run through the player controller, like the console, so cheats such as `EnableCheats` and `BugItGo` work in scripted runs.
  - Specs: `ChillFarmGame.Weather.Puddles` (13): types that hold water and their order, the per-tile variation's bounds, low spots holding more, the cap at 1, none on slopes or off the map, the dry sides, the custom data, and the level through dry days, filling slower than the ground soaks, storms filling fuller, drying after the ground does, and rain after a drying morning rising without a dip. All 346 specs pass.
- **Checked in play** (GenerationTest, standalone game, 1280 x 720, 2026-12-03): `M_TileColor` compiles; with `CFG.Weather.Force 4` and a 120 s day the level reached 100%. On the road the pools sit in the middle, broken up, with brown edges where grass is next to them; the farmland next to it has smaller pools; grass stays dry; splash rings fall on the water. The sky stays drawn in the storm. 206,040 dirt and 4,248 road tiles hold water on this 1,024 x 1,024 map (dirt is the forest floor, mostly under canopies). The morning after was not seen in play: `CFG.Weather.Force` changes today only, so after `CFG.Farming.NextDay` yesterday is the seed's weather; the drying curve is covered by the specs.
- **Why:** water belongs to the ground, so the tile map decides where it goes, and the tile material, which already draws every tile, draws it at no extra draw call. Capacity and dry sides are cheap to derive and need no save. A level that is a pure function of the weather and the clock shows the same puddles after loading a save, like the wet ground.
- **Cost:** puddles are flat colour, with no reflections or depth: the toon look does not need them yet (the terrain's got a painted reflection and rain ripples in D60). They show only above about 40% full (the noise rarely reaches below 0.15), so the first few minutes of rain and the end of drying show none. Water does not flow from tile to tile: a low spot is a property of the tile, not of the water. Ramps and slopes never hold water. The noise is a world-space pattern, so a tile's puddles stay where they were from rain to rain. The setup changes `M_TileColor`: its edits in the editor are overwritten by a run of `-run=PuddleSetup` only inside the puddle node.

### D38. The ground is one smooth heightfield mesh per chunk, drawn over the tile grid

- **Before:** every chunk was many HISM components: one per autotile piece and type, slope pieces and stretched cliff walls (D12, D14). The land read as blocks, type borders as tile squares, water as square tiles, and a chunk with collision on every instance cost a lot of memory.
- **After:**
  - **Shape** (`TileTerrain`, pure, `WorldGeneration/TileTerrain.h`): the tiles stay the gameplay grid; the ground is drawn as one heightfield sampled 4 times per tile edge. A sample's sharp height is its tile's level (along the slope for a slope, `WaterBedDepth` below for water), averaged over a quarter-sample square and taken at a point moved by slow value noise (`EdgeWobble` 0.1 tile), so outlines meander. Then each whole level is terraced on its own: the share of ground at or above it is blurred (`Softness` 0.35 tile) and pulled back to 0 or 1 except around its half-way line (`BankRoundness`). Level tops stay flat and tile centres stay within a tenth of a level of their level, while banks run along smooth curves and a drop of several levels is one steep bank. Slopes keep the plain blurred height. A ramp flares `RampFlare` (0.4) tiles into the flat tiles beside it, because the rounded banks beside a one-tile ramp would otherwise leave about 0.4 tile gentle enough to walk. The blur does not depend on the chunk window, so neighbouring chunks agree to the bit and meet without seams.
  - **Colour** per vertex: each of the four tiles around a point weighs from 1 at its centre to 0 at its neighbours' (smoothstep each way), and the types' colours are blended by their weights raised to `1 / ColorSoftness` (0.25). A tile's middle is always its own colour, a lone tile is a rounded square, a diagonal stair is one waving border. Steep ground takes the cliff colour from `CliffAngleStart` to `CliffAngleEnd` (40 to 55 degrees). Colours come from the tile materials' `Param`, so a type is still coloured in one place.
  - **Water** is a second, flat section `WaterSurfaceDrop` (0.1 level) below each water tile's level, reaching a tile under the shore and kept where the ground dips below it, so the shoreline is wherever the terrain rises out of it. UV1 carries the depth (foam where it is shallow) and the bank distance (D30's corner field, bilinear).
  - **Materials:** `M_Terrain` (vertex colour through the same `CFG Puddles` code as D37, puddle data in UV1) and `M_WaterSurface`, both built by `UTerrainSetupCommandlet` (`-run=TerrainSetup`).
  - **Drawing:** `ATileVisualGrid` makes one `UProceduralMeshComponent` per chunk, ground with collision (complex as simple) and the water without. The water section goes in first, because every new section cooks collision again. Chunks streamed in away from the focus cook it on a worker (`bInCollisionLater`) and are handed to the navigation again once it is in, since the navigation keeps the geometry it read first. Decoration is put on the surface with `TileTerrain::GetSurfaceZ`, which interpolates on the mesh's own triangles.
  - **Navigation:** in a game the level's navmesh bounds volume is stretched over the whole map; it covered only the first 320 tiles of a 1,024 map.
  - **Settings:** Project Settings > Game > Terrain (`UTerrainSettings`); `CFG.Terrain.Smooth 0/1` compares with the pieces after a rebuild. `CFG.Terrain.CheckRamps [tiles]` asks the navigation for a path up every ramp around the player.
  - Specs: `ChillFarmGame.WorldGeneration.Terrain` (13): tile centres, banks, walls without softness, slopes, a one-tile ramp at least 0.9 tile walkable, the water bed and sheet, mesh counts, winding, skirts, seams between chunks, colours. All 359 specs pass.
- **Checked in play** (GenerationTest, 1,024 x 1,024, 2026-12-03): streamed chunks build in about 23 ms (22 ms mesh, collision on a worker), about 70 ms for the chunk under the player; they were about 115 ms before the collision changes. `CFG.Terrain.CheckRamps 40` at three places: 269 of 270 ramps walkable (the last has a tree on an end).
- **Why:** one mesh per chunk decouples how fine the ground looks from the tile size, so the tiles stay 100 units (cheap grid, saves and gameplay) while the land reads as rounded terraces instead of blocks. Keeping the shape a pure function of the grid means the mesh, the decoration and the specs all see the same ground, and nothing new is saved.
- **Cost:** about 33,000 triangles per chunk. Thin cliff-coloured lines show along one-level banks. Tile edits rebuild a whole chunk and cook its collision on the game thread (about 70 ms). The tile, slope and cliff pieces stay in the visual set for the comparison toggle.

### D39. Click paths, keys that take over, a tilted camera and trees that fade around the farmer

- **Before:** the controls were the engine's top-down template: a short click paths on the navmesh, a held click walks at the cursor, nothing else. The camera hung on a spring arm 500 cm back at 25 degrees that turned with the farmer. Trees, rocks and banks hid the farmer, and a click on a canopy walked to the canopy.
- **After:**
  - **Movement** (`PlayerMoveRules`, pure, `Player/PlayerMoveRules.h`): one small state machine (Idle, Path, FollowCursor, Direct) decides what each input does. A short click paths on release (`SimpleMoveToLocation`, as before), a click held past `ShortPressThreshold` follows the cursor, and WASD (or the left stick) walks directly, relative to the camera's yaw. Keys win: pressing one aborts a path (only the path follower, so the walk carries on without a stop), a click made while keys are down is ignored, and a click after they are released paths again. Path mode ends when the path follower is idle. The controller only carries out what the machine says (`ApplyMoveCommand`).
  - **Camera** (`CameraRigRules`, pure; `FCameraRigTuning` on the character): the spring arm keeps its own world rotation, so the farmer turns without swinging the view. Pitch 50 degrees close in to 60 far out, distance 1,000 to 3,600 cm (start 2,000), each wheel notch a factor of 1.15, field of view 55. Q/E turn it by 45 degree steps, a middle-mouse drag turns it freely; distance and yaw ease frame-rate independently, the follow lags slightly. No collision test: whatever is in the way fades instead.
  - **Input** without assets: the move, zoom, step and drag actions are made at runtime when the controller blueprint leaves them empty (`CreateFallbackInput`, now per action, like the tool wheel's): WASD with swizzle and negate modifiers, the wheel, Q/E, the middle button and Mouse X.
  - **See-through** (`OcclusionRules`): each frame the controller writes the camera, the farmer, the ground under the cursor and the opening's shape into `MPC_World`. **One opening** (2026-12-22, replacing the dithered cones, parted pads and leaf garland): tree crowns, trunks, branches and terrain that cover the farmer are cut by the same shape, so no bare branch or loose leaf is left in the hole. The shape wraps the farmer from boots to hat, `SeeThroughFarmerOpening` (130 cm) around them, or 0.6 of the tree's half width when that is less (at least 65 cm), so a small tree keeps its crown; it keeps its size relative to the farmer at any zoom and trees that do not cover them stay whole. **Leaf rim:** each tree's material picks the rim's shape through `RimStyle` (broadleaf leaves, notched needle sprigs, or plain; `tools/tree_styles.json`, applied by `.claude/scripts/add-tree.ps1`, see AssetPipeline.md). Crown pixels inside these small shapes at the opening's edge are kept and slightly toned (`SeeThroughRimLeaf*`: length 46 cm, spread, tone). Each leaf has a fixed place on one camera-facing plane per tree (`LeafPlaneHeight` above the root), so every layer of the crown shows the same whole leaf, and its own random distance at which it lets go; it grows and shrinks towards its stalk as the opening passes, and points at the farmer. Wood and terrain have no leaves. A Custom output `Tone` on `CFG Tree Fade Mask` multiplies the base colour (`CFG Leaf Rim Tone`). Banks get a smaller opening (`SeeThroughTerrainOpening`, 80 cm) that never reaches below the feet, where the view would come out under the ground. The outline is scalloped (`SeeThroughScallop`, `ScallopCount` lobes) and its edge is hard: nothing is half faded, temporal AA smooths the rim. The cut stops `SeeThroughFrontMargin` (40 cm) in front of the farmer, except in trees rooted on the camera's side of them: those are cut right through, so a trunk beside the farmer is not sliced into a ring. The cursor has a smaller one (`SeeThroughCursorOpening`, 80 cm). Terrain less than 60 cm above the feet is never cut; trees are cut down to the roots. Bushes, rocks, logs, stumps and other props stay solid: only vertices with baked tree data are cut.
  - **Shoulder view:** trees open the same way, leaves included, a little narrower (`SeeThroughShoulderOpening`, 90 cm). Leaves on a tree near the lens halve in size in steps (`ComputeLeafLength`), so they stay leaf-sized on screen without swimming. The terrain and cursor openings close on the way down. Going without see-through there was tried on 2026-12-22 and dropped: trunks hid the farmer. A Shadow Pass Switch keeps the full shadow of anything cut. `CFG.SeeThrough.Enable 0` turns the effect off.
  - Each HLSL rule sits beside its C++ twin (`IsCut`, `ComputeLeafRim`) in `OcclusionRules.h`; the specs test the C++ ones.
  - **Pad data in the tree meshes** (`Setup/TreePadSetup`): the trees are made of separate parts. The bake welds each mesh by position, picks the crown pads (broadleaf: rounded parts above 25% of the height; umbrella pine: flat parts above 60%) and writes into the vertices' UV2 and UV3 the pad's centre and radius, or a marker for "tree wood" (trunks, branches, dry trees, one-part trees). Vertices without data read zero and stay solid. The shader now only uses it to tell crown from wood from everything else; the opening runs per pixel. Re-importing a tree drops the data: run `-run=SeeThroughSetup` again. The Tripo trees get theirs from Blender instead and are re-imported with `add-tree.ps1`.
  - Set up by `USeeThroughSetupCommandlet` (`-run=SeeThroughSetup`, editor module, helpers in `Setup/SeeThroughSetup`): bakes the trees, adds the collection vectors (Reserved kept last; run it with `-AllowCommandletRendering` so the materials are compile-checked), the Custom nodes (`CFG See Through` on the terrain; `CFG Tree Pad Opacity` and `CFG Tree Fade Mask` on `M_ToonProp`), makes the materials Masked and keeps any opacity mask they had (multiplied in). `-run=TerrainSetup` rebuilds `M_Terrain` and adds the mask itself, so the two run in either order. Run again, it only updates what changed.
  - **Clicks through faded things:** a trace channel `Ground` (`CFGCollision::Ground`, `ECC_GameTraceChannel1`, default Ignore) that only the terrain chunks and tile pieces block. Move clicks, the cursor point and the tile under the cursor trace it, so a click on a tree or rock lands on the ground behind it; stations are still picked on Visibility.
  - Dev commands (`Player/PlayerControlsDebug.cpp`, not in shipping): `CFG.Player.Report`, `CFG.Player.ClickScreen X Y`, `CFG.Player.GoToRamp` + `CFG.Player.ClickRampTop`, `CFG.Player.GoBehindTrees`. With Enhanced Input's `Input.+key W` / `Input.-key W` they check the controls in a scripted `-game` run without a hand on the mouse.
  - Specs (39): `ChillFarmGame.Player.Move` (12: clicks, held clicks, keys cancelling a path and winning over clicks, paths resuming, camera-relative directions), `ChillFarmGame.Player.CameraRig` (8: zoom steps and range, tilt, easing at any frame rate, the short way round, Q/E steps), `ChillFarmGame.Player.SeeThrough` (the opening, behind and beside it, the feet, banks, trunks, the cursor, the leaf rim and its styles, small trees, and the editor module's pad classification).
- **Checked in play** (GenerationTest, 1,024 x 1,024, seed 5, editor binary with `-game`, 1280 x 720, 2026-12-03): `CFG.Terrain.CheckRamps` 60 of 60 ramps walkable; a click on the flat ground two tiles above ramp (9, 12) walked the farmer from level 2 up onto the level 3 plateau and stopped there; W walked along the camera's forward at 600 cm/s and stopped on release; D during a click path took over (Direct) and a click afterwards pathed again; the wheel zoomed to 1,000 cm at 50 degrees and out to 3,600 cm at 60; E turned the camera from -45 to 0. Parted leaves (2026-12-05, `-game -RenderOffScreen`): behind trees whole crown pads vanish, trunks and branches over the farmer fade to a faint dither, bushes, rocks and ground stay solid; no shader errors. The cursor opening was not exercised. The wider wood fade and the garland (2026-12-06) build and compile as shaders; their specs were not run and they have not been seen in play.
- **Why:** the machine keeps the "who is in charge" rules in one testable place instead of spread over input callbacks. A material fade keeps every tree drawn and casting its shadow, costs no per-actor work (one collection update per frame) and covers instanced PCG props and the terrain mesh alike, which per-actor hiding cannot. Screen-space openings stay the same size whatever the zoom. A hard, scalloped cut replaced the haze, the parted pads and the loose leaves because half-faded patches and bare branches looked messy against the flat toon look.
- **Cost:** `M_ToonProp` and `M_Terrain` are Masked now, which costs a little in the depth pass, most on the full-screen terrain; not measured yet. The cone is round on screen only near the middle; the cursor's is a little stretched near the edges. The circle does not grow when the camera is close, so at 1,000 cm it clears the farmer's middle, not all of them. Resources still do not cut the navmesh (D33), so a click path can stop against a tree or bush. The game (non-editor) target does not build on this branch because of the `SkyController.cpp` errors fixed on `BuildPipelineCI`.

### D40. The farmer moves in a bouncy cartoon style, driven from C++

- **Before:** `ABP_Farmer` played the UE mannequin's walk, run and jump clips retargeted onto the farmer, and its event graph worked out the speed and falling in Blueprint. Farm actions played no animation.
- **After:**
  - **Clips** (`Characters/Farmer/Animations/Stylized`, `A_Farmer_*`), retargeted onto `SK_Farmer`: locomotion from KayKit Adventurers (CC0: idle, walk, run, jump, fall, land), harvest, plant and water from Quaternius' Universal Animation Library 2 (CC0, free tier), and KayKit's two-handed chop for tilling. Edits on top of the retarget: KayKit's arms are turned 28 degrees down at the shoulder (its chunky body holds them out wide); the idle's left foot mirrors the right one (the source stands with it turned out and rolled); the run's pelvis height is smoothed (the source hangs, drops and snaps up in two frames, which read as a stutter) and its bounce raised to 36 cm, with the legs re-solved by two-bone IK so the feet stay where they were.
  - `BS_Farmer_WalkRun` places the clips at speeds measured from each clip's planted foot: the walk at 0 (35% rate) and 135, the run at 495 and 600 (121% rate).
  - `UFarmerAnimInstance` (Player) is the parent of `ABP_Farmer_Stylized` and works out what the graph reads: `GroundSpeed`, `bShouldMove`, `bIsFalling` and `Velocity`. `bShouldMove` needs the farmer to be pushing on, by keys (input acceleration) or a click path (the path following's requested velocity; it leaves the acceleration at zero), so the idle comes in while he brakes. The Blueprint keeps only the graph: no variables or event graph of its own. `PlayFarmAction` plays the action's clip once on the `DefaultSlot` with 0.2 s blends, and walking off stops it.
  - Meshes of the same skeleton with other leg lengths (the modular farmers): `UFarmerAnimInstance` plays the walk and run faster or slower by skeleton leg length over mesh leg length (`GlobalAnimRateScale`, 1 when standing, in the air or acting), so the shared blend space keeps its speeds. The skeleton's translation retargeting takes bone lengths from each mesh.
  - `AChillFarmGameCharacter::AnimStyle` picks the set: `Stylized` (default) or `Classic` (`ABP_Farmer` as it was, with no actions). `CFG.Farmer.AnimStyle stylized|classic` switches it in play. The controller calls `PlayFarmAction` after a farm action succeeds.
  - Movement is snappier: acceleration 2,400 (was 1,000), braking 3,000 (was 1,000), turning 900 degrees/s (was 640).
  - Editor: `UAnimEditorScriptLibrary` for asset scripts. `RebuildBlendSpace` exists because setting a blend space's samples from Python leaves its lookup grid stale, so the wrong clip plays at a speed (the slowed walk played at full run speed, and the farmer floated). `MoveBlueprintLogicToParent` empties a Blueprint's event graph and hands its variables to a C++ parent. `-run=DumpBlueprint` writes a Blueprint's graphs out as text.
- **Checked in play** (GenerationTest, standalone game, 1280 x 720, 2026-12-03): the farmer starts on `Stylized`. A scripted run (`CFG.Test.AutoWalk`, test commands not in the repo) logs the planted foot drifting 1 to 5 cm/s at 600 cm/s, against 565 cm/s with the stale grid. Harvest, plant, water and till play at the stops; `CFG.Farmer.AnimStyle classic` and back switch the set while walking. These checks predate merging D39's click-to-move: walking a click path with the stylized set is not checked in play yet.
- **Why:** the GASP motion-matching sample was tried first and looked too realistic next to the toon art. KayKit's run is the most cartoony of the free packs tried, and Quaternius has the farm actions. In C++ the logic is reviewable in diffs, and the Blueprint is left as the graph alone.
- **Cost:** mid speeds (around 400 cm/s) blend the walk and the run and slide 50 to 130 cm/s. The actions are whole-body: the farmer does not turn to the tile and holds no tool. Tilling uses a sword chop, and there is no fishing yet (UAL2's paid tier has it). The source packs and the Python scripts that retargeted and edited the clips are not in the repo, so redoing a clip means importing it again.

### D41. Art is referenced softly and loaded ahead of use; data stays hard

- **Before:** every asset reference was hard. Loading a tile visual data asset loaded its meshes and materials; loading the player controller Blueprint loaded the cursor effect; the placeholder crop's constructor force-loaded two engine meshes.
- **After:**
  - **The rule:** a reference to *art* (mesh, material, texture, sound, effect, widget class) is a `TSoftObjectPtr` / `TSoftClassPtr`. A reference to small *data* the game needs from its first frame (data assets, rule sets, input actions, material parameter collections) stays hard, as do pointers to actors in a level and to components. Runtime state (a planted crop's type, an inventory entry) points at loaded objects and stays hard.
  - **Converted:** `FTileTypeVisualVariant` (mesh, material, watered material), `UTilesVisualDataSet` (cliff mesh and material, the three slope meshes), `FCropStage` (mesh, material), `AChillFarmGamePlayerController` (HUD and wheel widget classes, cursor effect), `ASkyController::ThunderSound`. Resource and decoration meshes already were soft (D33, D35).
  - **Loading:** everything that reads a soft reference resolves it with `LoadSynchronous`, so the editor, tests and commandlets keep working without any setup. In the game each owner asks for its art in the background before it is needed, through `UAssetManager::GetStreamableManager()`, and keeps the handle so it stays loaded: `ATileWorldGenerator::GenerateWorld` calls `ATileVisualGrid::RequestAssets` before running the passes, so the tile art loads while the ~4 s of generation runs (with the smooth terrain, D38, only the tile materials it takes its colours from and the cliff mesh for the water blockers: the tile and slope meshes aren't drawn); the seed stall loads the crops it sells at `BeginPlay`; the player controller loads the wheels and cursor effect at `BeginPlay` (the HUD at once, it is shown immediately); the sky controller loads the thunder sound at `BeginPlay`.
  - **Assets** were converted in place: the engine reads a saved hard reference into a soft property, so all 121 values carried over (checked by dumping every converted property before and after), and the 9 assets were resaved so they store soft references.
  - **Effect** (hard-reference closure, asset registry): `DA_Tiles_Visuals` 35 packages / 526 KB to 7 / 22 KB, each `DA_Tile_*` ~240 KB to nothing, `BP_CFG_PlayerController` 62 / 489 KB to 5 / 10 KB, GenerationTest 75 packages to 35 / 0.5 MB.
  - **The map's leftovers:** after the conversion GenerationTest still pulled ~50 MB, almost all engine sky. The dome used the engine's `SM_SkySphere`, whose own default material brings ~16 MB of sky textures even though the dome overrides it, so the dome now uses `SM_SkyDome` (the same mesh, its own material `M_SkyDome`). The level template's sky atmosphere and volumetric clouds, hidden since D25 (~32 MB of cloud textures), and the template's own sky sphere (16 km, always behind the 4 km dome) were deleted. The packaged game looks the same before and after.
- **Why:** an asset that only *mentions* another (a data asset, a Blueprint, a list of seeds) should not drag its art into memory, into the editor when it is opened, or into a cook. As crops, items and biomes multiply, only what a map uses loads. Data stays hard because it is small, and a soft reference to something always needed only moves the load.
- **Cost:** the art no longer loads with the map, so the first use of anything nobody asked for ahead would load it on the spot (a short hitch). Each new soft property needs its owner to list it for the background load. An engine asset can bring more than it shows: the engine's `SM_SkySphere` carries its own sky material and its textures even when the dome overrides the material, hence the project's own `SM_SkyDome`.

### D42. Regions are inputs to the passes, not a second generator

**Problem:** a mixed world (meadow, mountains, autumn, badlands) needs different height, water, trees and biomes in different places. A separate set of regional steps grew its own water, terrain and tree rules, so every change had to be made twice.

**Decision:** one pass list. A Regions pass (every game world since D86) goes first and writes only the region field: the two strongest regions and their weights per tile, plus one `FRegionSettings` profile per region. The ordinary passes read the values they need, blended across borders. Terrain Noise adds mountain relief to the same height field, Lakes and Rivers is the only source of water, Farm Sites prefers the meadow and Resources thins trees by region.

With regions off (a development switch, D86) the field is empty, a neutral profile answers, and the map matches the one generated before regions, tile for tile. A new region is a profile, plus a `URegionData` asset to override a built-in one (`RegionOverrides` on the generator). The built-in profiles are used unless a generator overrides them. Ids are never saved into tiles. See `Docs/RegionsPlan.md` for the plan.

### D43. The ground is painted with brush dabs in its material

**Problem:** the smooth ground (D38) is one flat colour per tile type, which reads as unfinished. Flat 2D touches in concept art were rejected as old-looking; the painterly 3D look was picked (T-063, `Art/Generated/T-063/scenes/v2_painterly.png`).

**Decision:** `M_Terrain` gets a `CFG Ground Paint` node between the vertex colour and the puddles: large warm and cool patches everywhere, then a look per surface, told apart by the vertex colour and normal: soft brush dabs on grass, small pebbles on bare earth (red beats green), and wavy layered strata with dark seams on walls. Dabs and pebbles fade out with distance. Leaf-like dabs on dirt and rock were rejected. No texture assets; tile colours still come from the tile materials. This replaces the "no detail on the ground" part of the earlier art direction. Puddles and snow lie on top. Ragged type borders and the grass lip over cliffs are not part of it: they need the mesh to carry more than one blended colour.

**Cost:** nine cells per pixel on grass or earth, none on walls. `-run=TerrainSetup` rebuilds the graph and drops the snow layer, so `-run=SnowSetup` must follow it.

---

### D44. A save follows its seed when generation changes

**Problem:** a save is bound to the hash of its generated map (D20), so every change to a pass or its settings threw old farms away.

**Decision:** the same seed and size is the same world, even when its hash differs. Such a save is migrated instead of refused. Another seed or size is still refused.

- **Version:** `TileGeneration::WorldVersion` (`WorldGenerationVersion.h`) goes up by one when a code change gives an existing seed another map. Saves store it (`GenerationVersion`, 0 in older ones). It serves the log and refuses a save from a newer generator. The hash decides whether a migration is needed, so changed data assets, `CFG.World.Regions` and a forgotten bump are noticed too.
- **Unchanged ground:** each saved tile also stores its generated value (`FSavedTile::Generated`). When the generator still makes that value, the saved tile goes back exactly.
- **Changed ground:** what the player did is done again on the new tile if the rules allow it: tilled, watered, gone back to dirt or grass, resource cleared. Height, biome, fertility and moisture come from the new map. Where it cannot be done (water, road, slope, rock or sand under a field) the tile stays as generated.
- **Crops** go back with their field and their growth. A crop whose field is gone comes back as one seed in the inventory.
- **Resources** come from the new map. A field wins over a tree that now grows on it, and a cleared tile stays clear.
- **What grew back:** felled trees go on growing, and picked bushes, forage, taps and pots are kept, wherever the new map still has what they belong to (`UWildSubsystem::Restore`). A rock where a tree was stays a rock.
- **Placed things** go back on their tile when its ground still allows them, also when the new map has a tree or rock there. The others come back as items.
- **Stations:** their saved `Occupied` flags are not carried, because home can move; the game mode places the stations again. The log does not count those tiles as dropped (`ETileCarry::NoWork`): nothing of the player's is lost with them. Stations already standing during a load keep their tiles. The henhouse stays on its saved lot while the ground there allows it.
- **Player:** back on the saved tile, in its middle and on its new height (`UFarmSaveSubsystem::FindPlayerPlace`). Starts at home, or stays put when loading during play, when that tile is under water or taken now. Day, money, items and the shipping bin load as usual.
- **Old save kept:** after a migration the save is copied to `<Slot>_Gen<version>_<hash>` (for example `Farm_Gen0_1a2b3c4d`), because the next morning's autosave replaces the original.
- **Another farm in the slot:** a save never replaces a farm it did not come from. After New Game, a refused load or a new map, the file in the slot is first copied to `<Slot>_Old_<crc of the file>`; when that fails, nothing is written (`UFarmSaveSubsystem::KeepReplacedFarm`). There is no menu for the kept farms yet: to go back, rename the file to `Farm.sav` with the game closed.
- **Saves from before this:** they lack the generated values, so every tile takes the changed-ground path. Play only changes a tile's surface and flags, so the result on the same ground is the same, except that a field gone back to dirt takes the new map's surface.

`FarmSaveMigration::CarryTile` holds the tile rule as a pure function. The save format only gained fields, so `UFarmSaveGame::CurrentVersion` stays 1.

**Cost:** 14 bytes of tile values per changed tile instead of 7. Fields stay at their coordinates: when a change moves the rivers or the home site, a farm can end up far from home or partly lost, and the kept slot is the way back. A new kind of player change to tiles (buildings, terraforming) needs its own rule in `CarryTile`; until then it only survives on unchanged ground.

---

### D45. The farmer's energy, effects and farm actions use the Gameplay Ability System

- **Before:** energy was a float on `UFarmerComponent`, and the controller did the farm actions itself. A buff or debuff would have needed its own timer, stacking and save code.
- **After** (the design is in `Docs/GASPlan.md`):
  - The ability system and `UFarmerAttributeSet` (energy, maximum energy, energy cost multiplier, walking speed multiplier) are on the player controller, like the farmer, because pawns come and go. The pawn is the avatar. `UFarmerComponent` stays the way in for the HUD, stations, wheel and save.
  - `UFarmActionAbility` has one small class per action, because the ability system checks the cost before an ability hears which tile it is for. The work is `FarmActions::Execute`; energy is taken only after it succeeded.
  - `UFarmerEffect` is a buff or debuff that lasts clock hours (an hour is 30 s of the 600 s day) and always ends with the night. The farm's save keeps its class and the hours left; older saves have none.
  - The first is `UFarmerEffect_Tired`: a farmer still up when the clock runs out wakes up tired, and until noon actions cost 1.25x energy and walking is 0.9x as fast. Costs are whole numbers: till 5 instead of 4, water 3 instead of 2, plant and harvest still 1.
- **Why:** food, illness and tool bonuses are coming, and they all change the same few numbers for a while. Moving energy later would have meant rewriting every action added until then. Money stays outside: it is a count that nothing modifies for a while.
- **Cost:** an engine plugin and three modules, and specs for energy need a game world. Nothing is set up for co-op. An effect that lasts several nights needs an addition to the night step.
- **Not checked in play yet:** only the builds and the specs.

### D46. Stamina, sprinting, tools, load and experience are wired to the farmer

- **Before:** nine rules (`Stamina`, `Sprint`, `ToolWear`, `ToolUpgrade`, `ToolArea`, `WateringCan`, `CarryLoad`, `StorageStacks`, `Experience`) existed as pure functions that the game did not call.
- **After:**
  - **Energy:** the bedtime decides the morning's energy: full up to midnight, 75% later, 50% (and Tired) when the clock ran out.
  - **Sprint:** left Shift or the left stick's button. 1.6x speed while moving, for 0.5 of the day's energy a second, and only from 10 energy up. Nothing comes back until the night; the rule's old recovery would have refilled a whole day in 50 s.
  - **Walking speed:** sprinting and the load are `UFarmerSpeedEffect`s on `MoveSpeedMultiplier`. They follow from the keys and the inventory, so the night does not end them and the save does not keep them.
  - **Load:** produce weighs 1, a seed 0.1, against a capacity of 100. Stacks hold 99, then another starts; there is no slot limit.
  - **Tools:** `UFarmerComponent` holds the hoe's wear and level and the can's water and level. Wear and water are part of the action's cost (`UFarmActionAbility::CheckCost` and `ApplyCost`), and `GetActionBlock` gives the ability, the wheel and the messages the same answer. The cost is checked again after the work, so the work itself must not spend any of it.
  - **Upgraded tools** work their tiles away from the farmer, on the target's height, in one tile change, for one use of energy and wear. The can spends one water per tile.
  - **Only the hoe wears out.** The can is limited by its water: filled for free at any water tile in reach (`EFarmAction::Refill`), and overnight.
  - **Workbench:** a fourth station, for the repair (10g a point) and the upgrades.
  - **Experience:** 1 per tile worked, 3 per harvest. The level is on the HUD and changes nothing else yet.
  - `FSavedFarmer` has five new fields; older saves get a whole hoe, a full can and no experience.
- **Cost:** the prices and weights are first guesses. `Stamina::Eat` waits for a food item, and nothing uses `StorageStacks::GetSlotsNeeded` before there is an inventory screen.
- **Not checked in play yet:** only the builds and the specs.

### D47. Prices react to sales, and the farm has a stall with seasons, a bank and a season tax

- **Before:** every crop sold for its full price however many were shipped, the stall sold everything all year, and money was one number on the farmer. The rules for markets, shops, savings, loans, tax and milestones existed as pure functions.
- **After** (the design is in `Docs/EconomyPlan.md`):
  - **Money:** `FFarmAccounts` holds the wallet, savings, debt and the earnings of every day. `UFarmerComponent` owns it and stays the way in.
  - **The night's money has one order**, in `UFarmerComponent::RunAccountsNight`: sell the bin, let the market recover, pay in, savings interest, then the tax on a season's last night. `FNightReport` keeps what happened, for the morning summary.
  - **Market:** `UShippingSubsystem` remembers the units of each crop sold recently. Every ten take 5% off, down to half price, and ten are forgotten a night. Units are priced one by one, so the value shown is the gold paid.
  - **Stall:** today's season decides what is sold, and every seventh day is 20% off. A seed says what it earns a day and warns when it cannot ripen before the season ends. A station can keep opening hours; the farm's own stall never closes.
  - **Bank:** a fifth station, placed last. Savings earn 1% a night, 50g at most, and nothing while there is a debt (or a loan would pay for itself). One loan at a time, 10% on top, no date to pay it back by.
  - **Season tax:** 10% of what was earned above 1,000g in the season, 20% above 5,000g. It leaves 100g in the wallet, then takes savings, and forgives the rest.
  - The save has new fields only: savings, debt and earnings in `FSavedFarmer`, and `RecentlySold`. Older saves start with none of them.
- **Why:** one struct and one night step, because every part reads what the one before it did. A subsystem of its own would have needed a second `OnNight` listener, and listeners have no order.
- **Cost:** a very large sale is remembered for long: 500 carrots keep their price down for 50 days. A free seed is not in stock.
- **Not checked in play yet.**

---

### D48. Villages: one near the farm, a road to each, box buildings and three villagers

- **Before:** the Villages pass picked tiles and nothing was there. The layout, schedule and shop hour rules existed as pure functions.
- **After** (the goal is in `Docs/VillageSlice.md`):
  - **Near the farm:** the first village is the best place 48 to 144 tiles from the farm that can be walked to from it (`FVillageSettings::HomeNear`, `HomeFar`). The others go where the land is best. Without this rule the nearest village by road was 933 tiles away on seed 5.
  - **The farm in generation:** `FTileGenerationContext::HomeTile` is the PlayerStart's tile, and `FindHomePlot` gives the farm's plot from it (the chosen site, else flat land around the start, else the best site). Passes keep villages and roads off it.
  - **Roads:** the Village Roads pass runs after Villages. The first village's road goes all the way to the farm; the others join the farm's road network. Farm sites that a new road crosses are dropped.
  - **Nothing is saved.** Villages follow from the seed, like weather. `UVillageSubsystem` lays the buildings out after the map is hashed and keeps resources off the tiles around each door and the well: an oak one tile further out still blocked a stall.
  - **Old saves** (`WorldVersion` 3): a saved field under a building is dropped and its crop comes back as a seed.
  - **In the world:** `AVillage` spawns boxes sized to their footprints, the stall and the villagers (three then, six since D72). The stall is an `AFarmStation` with opening hours, so buying, prices and money are the farm's own (D47). `FShopCounter` is not used: it would have been a second wallet.
  - **Villagers** stand where `VillagerPosts` puts them for the day, hour and rain, and are hidden while indoors. `VillageSchedule::GetShopHours` is read by the stall and the villagers, so both have the third day of the week off.
- **Testing:** `CFG.Village.Report`, `.GoToStall [N]`, `.GoToWell [N]`, `.Buy` and `.SetTime D H`.
- **Cost:** existing seeds get other maps. Villagers have no collision. They jumped between places until D68. The stall stays open while its seller is at lunch. The boxes do not use the see-through cut. Grass may grow at doors.

---

### D49. Things are crafted from goods, placed on tiles and work overnight

Plan, numbers and open questions: `Docs/CraftingPlan.md`.

- **Before:** an item could only be a crop's seed or produce. `Crafting`, `FenceShape`, `Sprinklers`, `RainBarrel`, `Beehive`, `PreserveJar`, `Scarecrow`, `Campfire`, `PathWear`, `PathSpeed`, `ChopHits` and `BuildingCost` existed as pure functions that the game did not call.
- **After:**
  - **Items:** `EItemKind::Goods` is a `UItemType` (wood, honey, a fence) and `Preserves` is still a crop's. `FItemKey` names any item; the functions that take a crop stay. `ItemRules` answers name, price and whether "Ship all" takes it.
  - **One book:** `UCraftBook` holds every item, recipe and gathering yield. Its class default object is a working book in code, like `UCropType`'s placeholder crop; an asset set in Project Settings > Game > Crafting replaces it. Saves point at the items by path and find the same id in the book of the day.
  - **Gathering:** the axe and the pickaxe are tools with their own abilities (`Chop`, `Mine`). Four hits clear a tree or rock; the hits are forgotten when turning to another one and are not saved. Nothing grows back.
  - **Workbench:** one choice per recipe after the repair and the upgrades (`CraftingBench`).
  - **Placed things:** `UPlaceableSubsystem` keeps `FPlacedThing`s by tile, like `UResourceSubsystem`, and owns their `Occupied` flags. Farmland under a thing turns to dirt, because planting only asks for farmland. `PlacedThings` holds what the farmer does with them, like `FarmStations`.
  - **The night** calls it directly rather than through `OnNight`, whose listeners have no order: the water must be there before the autosave.
  - **Saves:** new tagged fields only, no version bump. A load picks everything up, sets the tiles, puts generated resources back on tiles that are `Occupied` again, then places the saved things, which win over a resource on their tile. On a changed map a thing without a place comes back as items.
  - **Worn paths:** `UPathWearSubsystem` counts steps on grass next to the tiles; the tile stays grass.
  - **With the economy (D47):** goods and preserves go through the same market as crops; `UShippingSubsystem` keys everything by `FItemKey`.
  - **With soil water:** sprinklers fill a field up to what its crop wants (`WaterRange.Min`), less tomorrow's rain, and never add to one that has enough, because too much water stops growth. A wet day's night begins with one more top-up, for a farmer who slept before the rain came.
  - **With villages (D48):** nothing is placed on the tiles villages keep clear. A saved thing that would stand in a building comes back as items.
- **Why a book and not one asset per recipe:** the whole system can be played and tested before any asset exists, and the first numbers are read in one place.
- **Cost:** Blocking things cut the navmesh, which is rebuilt around the farmer.

---

### D50. Animals live in one yard, fishing is an ability that takes time

- **Decision:** `UAnimalSubsystem` holds one `FAnimalYard` (henhouse, hens, feed, eggs, incubator, dog) and the save stores that struct as it is. The actors (`AFarmAnimal`) only show it. Fishing is `UFishingAbility`, active from the cast until the line is in, around the plain `FFishingCast`.
- **Why:** hens are found by id and not by tile, so a changed map cannot lose them, and the whole night is one function that a spec runs without a world. A cast lasts many seconds, so it cannot be one of the instant farm actions (D45).
- **How:**
  - `UDayCycleSubsystem` calls the yard's night directly, after the land dries and the placed things work, and before `OnNight`: the morning's autosave has the eggs.
  - The henhouse is an `AFarmStation` kind with its choices in `HenhouseStation`. Its 3x2 lot is reserved from the first day and its corner is saved with the yard; on a changed map a new spot is found.
  - The lot keeps off village doors and wells (D48). A tree felled there before the lot was chosen comes back with a load, so the saved lot is cleared again first.
  - Placed things close a tile to hens, so fences keep them in (D49). Eggs and fish go through the same market as crops (D47).
  - Eggs and fish are goods: `UItemType` assets (`UFishType` adds shore biomes and lengths) in `/Game/ChillFarmGame/Items`, made by `.claude/scripts/make_farm_items.py`.
  - Affection is stored as the level at the last petting and its day, because `PetAffection::Neglect` counts all the days at once.
- **Cost:** hens step from tile to tile without a navigation mesh, and the dog walks straight at the farmer, through trees and over water. The animals and the float are engine shapes until there is art (D96 has the henhouse). Prices and reasons: `Docs/AnimalsFishingPlan.md`.

### D51. Frost kills what does not grow in winter, and the seasons have their own weather

- **Before:** every season had the same weather odds, so it never snowed. A crop left out of season waited forever.
- **Decision:** `UWeatherSubsystem` rolls each day with its season's odds (`WeatherRules::GetSeasonWeights`; `Weights` overrides them). `NightFrost` turns the season, the weather and the day's roll into a temperature and says which nights freeze. A frost removes every crop whose type does not grow in winter, ripe ones too. Snow slows the farmer by up to 15%, except on roads.
- **Why:** the rules only add things the farmer can see coming. There is no hunger, cold or wetness to manage (decision of 2026-12-22). `UCropType::Seasons` already says what stands the winter, so crops need no new setting.
- **How:**
  - Everything follows from the seed and the day, so nothing is saved.
  - A day at 0 °C or below always has a frost night; above that the roll decides. About 85% of winter nights freeze.
  - Snow stays at full cover from one snow day to the next.
  - The frost comes after growth and after the neglected land, and before the soil dries.
  - The morning summary shows the temperature, last night's losses, tonight's frost and the last three days before winter. It mentions frost only when crops that would die are planted. The bed shows "Frost tonight".
  - `FrostRisk` and `Temperature` give no frost outside winter in the valley. The height of a field is ignored: one degree per level would freeze a high farm in summer.
  - `CFG.Weather.ForceFrost 1` freezes every night, `CFG.Weather.Force 5` makes today a snow day, and `CFG.Weather.Report` prints the temperatures and the snow.
- **Cost:** a farm saved before this gets other weather from its next day on. The only crop so far is the all-year placeholder, which frost does not touch, so frost kills nothing until there are seasonal crops. Heatwaves wait for the field batch, because they make watering harder.

### D52. The field answers to care, and neglect never kills

- **Before:** every watered night was worth the same on any soil. A ripe crop waited forever, every harvest was the same, and the only crop was a placeholder.
- **Decision:** a crop's night is worth `UCropSubsystem::GetGrowthSpeed` times how well the water suits it. The speed comes from the soil's fertility, the light tall neighbours leave, companions beside it, what grew there before and compost. Its health sets the size and quality of the harvest, and quality sets the price (75, 100 or 125%).
- **Why:** care should pay, and a day away from the farm should not cost it (decision of 2026-12-22). So health stops at 10, storms cost health and not the crop, and only frost and three weeks of not harvesting remove one.
- **How:**
  - `UCropBook` holds ten crops in code, like `UCraftBook`: at least two for every season so fields can be rotated, two that stand the winter, one that is tall and two that restore the soil. They are drawn with tinted engine shapes until there is art.
  - `CropGrowth::BaseRate` makes ordinary land (fertility 50) worth one night a night. `FCropState` keeps the rest in hundredths.
  - Each night a crop grows, it changes the soil: -1, -3 or +2, restoring up to 80. Compost adds 10, up to 100, and also speeds up the growing crop.
  - A ripe crop stays good for 7 nights, is overripe for 7 (half of it, one quality lower) and rotten for 7, then falls. Harvesting a rotten one clears the field and gives a rotten crop for the compost bin.
  - Quality is part of `FItemKey`. Calls that ask for a crop without a quality count all of them and take the worst first. The market sees one crop, whatever the quality, and takes the best first.
  - The compost bin and the seed maker are placeables. Compost is spread from the tile wheel only, so a tap never spends it.
  - Three hot days in a row are a heatwave (about one a summer): the soil dries faster. The morning summary says so, and counts battered, overripe and rotten crops.
  - Saved: the new fields of `FCropState`, quality on item stacks, what each field was planted with last, and what is in a bin. Older saves read as healthy, normal and never planted.
- **Cost:** a tended harvest is Good and sells for 25% more than before. `WorldFill` ignores the fertility of farmland, or every field would redraw its surroundings each night. Pests came later (D61). `GiantCrop` is left out: a giant crop needs art and crops that cover several tiles.

### D53. The wild recovers by itself

- **Before:** a felled tree was gone for good, bushes were only in the way, and nothing outside the farm was worth a walk.
- **Decision:** `UWildSubsystem` remembers days, not things: when the farmer felled a tree, when a bush was picked. Each morning it sets the tree's size (`FTileResource::Growth`): a sapling after 3 days, young after 10, grown after 21, winter days not counted. `UResourceSubsystem` still says what stands where.
- **Only the axe is remembered.** What a village, the henhouse or a placed thing cleared stays gone. Used ground (farmland, anything `Occupied`) drops the memory, and a tree never comes up in or next to the farmer. A small tree gives less wood; cutting a sapling clears the spot for good, so land can be kept open.
- **Berries:** one bush in six bears, decided by its seed. Only picked bushes are saved. None in winter.
- **Forage** (herbs, and mushrooms beside trees) lies within 40 tiles of where the farmer wakes, for one day, by season and yesterday's rain. It is not a resource and its tile is not `Occupied`, so it can never block building or be left behind by a load.
- **Sap taps, crab pots and fruit trees** are placed things (D49). A tap needs a grown tree beside it, a pot needs water and berries as bait. A fruit tree grows for 28 nights and bears in its season.
- **Saving:** `FSavedWild`, empty in older saves. A load never brings up a new tree, only sizes those that stand. After generation changed it starts empty.

### D54. The village by the farm has people to know

- **Before:** villagers walked their day and could not be talked to; nothing but the stall was in use.
- **Decision:** `UVillageLifeSubsystem` holds one `FVillageLife`: friendships, reputation, donations, this week's filled orders and the last ticket. Orders, letters and the draw are not saved: `VillageLife` works them out from the seed and the day. Only the home village (the first) counts; the others keep their stall.
- **People** are an `AFarmStation` each, invisible, that follows the mannequin and blocks only the cursor. A tap talks, the wheel also gives: one gift a day, any quality, by each villager's taste. Indoors they cannot be reached, so on a birthday they are in the square from 16:00, rain or not.
- **The noticeboard** has one to three orders a week, by village rank. They ask only for crops that ripen within the week or things found in the season, pay 150% and take the worst quality first. It also takes donations and, on a festival, sells one ticket. If the village has no room for a board, it stands in place of the well.
- **Hearts** with the seed seller lower the prices at their own stall only.
- **Shipping** something every night adds 2% a night, up to 20% (`FShippingPayout::StreakBonus`). It is part of the value shown on the bin.
- **Cost:** money from orders is not in the ledger, so it is neither taxed nor a milestone. `Bundle` came later (D62).

### D55. Workshops turn goods into better ones

- **Before:** a harvest was sold as it was or preserved in a jar; fish, herbs and apples had no other use.
- **Decision:** six more placed things. The mill (3 wheat, 2 flour), the oven (2 flour and 1 wood, a loaf) and the cider press (5 apples, a bottle) work at once. The smokehouse, the drying rack and the cider cask hold up to 10 pieces of one kind and work by the clock, day and night. `Workshops` says what goes in and what comes out; the sums are the rules of each one.
- **Time** is counted in clock minutes by `UPlaceableSubsystem::Work`, like fuel in a fire. A night adds the rest of the day and the four hours until morning, so going to bed early loses nothing.
- **Results** are ordinary goods in the craft book: two grades of smoked fish (4 and 12 hours) and five of aged cider (by the week). Inventory, saves and the market need nothing new for them. The raw fish are assets, so their prices are repeated in the book; a spec compares them.
- **Rain** slows a drying rack. What has dried stays dry (`FPlacedThing::Amount`).
- **A tap** takes goods out only when waiting makes them no better. The wheel takes them earlier.
- **Wheat** is a new crop (`UCropType::bGrain`). It cannot go into a preserve jar, which would pay more than the bread. Prices of flour, bread, cider and dried goods are chosen here, not by a rule.
- **The wheel** grows with more than 12 slices and staggers its labels, for the 22 recipes of the workbench.
- **Cost:** each grade has a market price of its own, so selling several grades side by side lowers no price as fast as selling one.

### D56. Clicks on things go through trees

- **Before:** the view opens trees and rocks at the cursor (D39) and tools reach the ground behind them, but a click on a station, an animal or a placed thing stopped at the tree. The village's stall, among trees and houses, could hardly be used.
- **Decision:** `ClickTrace` passes over what the world fill grew (its components carry the PCG tag). Buildings and the ground still stop a click.
- **Check:** `CFG.Village.Report` says from how many of eight sides a click reaches each villager, the stall and the board, and what stops the others.

### D57. Upgrades, gems and clay

- **Tools and backpack:** the pickaxe and the axe have levels like the hoe and the can. They need fewer hits. The backpack has no slots, because a load slows the farmer instead (D49), so `BackpackUpgrade`'s slots scale `CarryCapacity`: a level adds half of the first backpack.
- **Henhouse:** `FAnimalYard::Tier` gives 4, 8, 14 or 24 places for `BuildingCost`'s gold and wood. The lot never changes, so a bigger house is a higher one.
- **Gems:** one rock in forty holds a gem, decided by the rock's seed (`GemRocks`), so nothing is saved and a reload changes nothing. It gives the gem instead of stone, and `OreHits` says how many hits it takes. One item is one carat, so a stack sells for `GemValue`. Crystals around the rock show it.
- **Clay:** three spots beside water each morning are a third kind of forage. Unlike the others it lies on sand, which is what shores are. A better hoe digs out more. Clay pots are its use.
- **The workbench wheel** offers a better sprinkler only while its base is carried, to stay readable.
- **Not wired:** insurance (see `QwenWiringPlan.md`). Bridges and the mine came later (D91, D92).
- **Check:** `CFG.Upgrade.Give`, `.All`, `.MineGem`, `.PickClay` and `.Report`.

### D60. A painted sky, sunny days, and weather with body

- **Before:** a clear day always had a cloud cover of 0.2, so there was no cloudless sky. Clouds were cut noise, rain left thin single rings, snow never fell, and snow on the ground was a flat colour.
- **Sunny days:** a clear day also rolls its `Cloudiness` (`WeatherRules`): 45% have none, the others 0.5 to 1.4 times the usual cover. A sunny day has no clouds and no cloud shadows, and is called "Sunny". It is still `Clear` to every rule, so the odds, frost and saves do not change. `CFG.Weather.Force 6` makes one, and the controller's `PreviewCloudiness` shows it in the editor.
- **Sky:** a washed gradient, a large two-tone sun with two soft halos, a larger moon with seas, craters and its phase, stars of mixed sizes, and cumulus clouds built from puffs in three flat tones with a flat base. High cover closes them into a sheet. They now drift the way the wind blows.
- **Rain:** fewer, bolder, tapered streaks. Rings form only on standing water, as in life: `M_WaterSurface` and the terrain's puddles share one node (`RainRippleShader.h`). Each drop sends out a short train of waves that spreads, flattens and passes through its neighbours, with the side that mirrors the sky pale and the other dark, seen from wherever the camera is. The toon pass keeps only a small, brief fleck where a drop hits the ground; in a storm there are more of them, bigger and softer (a crown of droplets was tried and looked like small flowers). The terrain's puddles mirror a painted sky (pale patches in the horizon's hue) that slides with the camera and bends with the ripples; `M_TileColor`'s stay flat. (A first version drew flat white double rings everywhere; the user found them odd.)
- **Falling snow:** flakes in five shells around the camera, fixed in the world, hidden by whatever is nearer. The amount is `FWeatherLook::SnowAmount`, sent in `MPC_Sky.Rain.z`.
- **Lying snow:** flat ground rises by up to 4 cm with the cover (a planted seed is 6 cm tall and must still show). Its normal carries low drifts and the walls and rims of footprints from the trail mask, so the toon bands shade a print as a dent. Snow edges turn blue, like the shaded side of a layer. Under it, green leaves on `M_ToonProp` fade to a dry olive as the cover builds. Props get the colours but no thickness: lifting hard-edged meshes opens cracks, and the wind owns their vertex offset (D36).
- **Set-up:** the sky and toon code live in `SkyShader.h`, put into the assets by `-run=SkySetup`. The ripples come with `-run=TerrainSetup` and the snow with `-run=SnowSetup`, in that order, all with `-AllowCommandletRendering`.
- **Cost:** prints are dented by light, not geometry (a vertex every 25 cm is too coarse). Sky clouds and ground shadows still match in kind, not cloud for cloud.
- **Check:** `ChillFarmGame.Weather` (sunny share, cover and names), `ChillFarmGame.Weather.Snow`; in play `CFG.Weather.Force 1..6`, `CFG.Snow.Force 1`, `CFG.Player.LookAt Sun|Moon` and `CFG.Player.GoToWater`. Looked at in GenerationTest on 2026-12-23: noon, sunset, two moon phases, rain, snow. GPU time at 1280 x 720 (no timing from before to compare with): with the camera on the sky, the sky pass 0.12 ms on a sunny day and 0.35 in rain; from the farm camera at noon, the sky pass 0.08 and the toon pass 0.08; looking down in snowfall, the toon pass 0.31. Keeping the ground's cached shadows from redrawing for the snow's vertex offset changed nothing measurable, so it is not set.

### D80. A region dresses the things standing on it, by weight, in copies of their materials

**Problem:** with regions on, autumn hills had green trees and the badlands pale limestone and green tufts. Meshes and resource types are shared by all regions, and `M_ToonProp` has no tint parameter (only `RimStyle` and `BaseColor`).

**Decision:** recoloured copies of the textures with material instances of `M_ToonProp` in `World/Regions` (always cooked). `FRegionSettings` lists them as swaps (`Materials`: from one material to any of several) and has `GroundCover`, the share of decoration that grows. `RegionLooks` draws one profile per instance in proportion to the region weights at its tile, so a border mixes both looks instead of switching along a line, and the world fill writes the swap into the point's `Material` attribute. The draw is seeded by the resource's seed or the tuft's spot, so it does not change when a cell is scattered again. Looks only: the resource and decoration maps and `FTileData` are untouched, and without regions no swap or thinning happens. No branch on a region id. No new plant species.

**Cost:** 86 small assets (43 textures and their instances; the tree and rock textures are 512 x 512, the rest 64 x 64). The swaps are soft paths in `BuiltInProfiles`, so a renamed asset silently keeps the original look; a `URegionData` override replaces the list. Rocks are swapped as meshes, not tinted (D85).

### D81. Autumn hills: grass on low ledges, broken outcrops, no moving of shelf edges

**Problem:** the hills read as dark regular staircases.

**Decision:** the terraced height stays, since the tile grid makes every level an edge. `HillLevels` warps the outlines and lets rock break out in patches. `FRegionTerrainSettings::GrassyLedgeLevels` keeps grass on a bank where the ground around it rises less than that, so only taller faces show rock; near and far terrain share the paint. Rock tiles keep the default warm brown: a darker slate came too close to the range's rock colour, which the specs keep apart.

**Taken out:** noise that moved the shelf edges up and down, and taller shelves (3.5 levels). Both went while chasing a lost main river on seed 1. The suspicion is that the edge noise's slope dams the treads, but it was not isolated, and the looks of the two shelf heights with grassy ledges were not compared.

**The dark dashed lines:** diagnostic pictures (unlit, shadows off, toon pass off) showed them to be light: the faces of one-level ledges turn from the sun and the toon bands make each a hard dash; thin wavy seams from `M_Terrain`'s wall strata sit on the same faces. So on low ledges (by the profile's `GrassyLedgeLevels`, 2.5 in autumn) the vertex normal is tilted to the hill's broad slope, after the colours are worked out. Drops over 3 levels are ignored in that slope, so a cliff does not tilt the ground beside it. Geometry, collision and tiles are unchanged. A few soft dark patches remain where ledges stack higher.

**Softer patches:** `PatchContrast` draws dirt and sand closer to the grass and `PatchSoftness` widens their borders (not at water, roads, fields or wet soil). Meadow and badlands profiles set both, autumn only the softness; without regions nothing changes.

**State (2026-12-23):** 88 of 88 specs passed with regions-off CRCs unchanged. 2026-12-24, after D84 to D86: 190 of 190 related specs pass.

### D82. Far terrain keeps the near mesh's colour sampling

Since T-069 a far patch takes about 2.3 to 2.9 times as long (measured then, 0.34 to 0.98 ms), two thirds or more of it the colour at banks (`ComputeLevels` once per bank point). Two cheaper ways were measured and rejected. Sampling banks at half the subdivisions is 1.36 times faster per patch, but the far colour no longer matches the near one (0.16 to 0.25 against a limit of 0.08). An extra sample on tall edges, to keep cliff outlines, costs 1.75 times more and showed little difference. Far patches exist only with regions on.

**Cliff colour bands** are vertex colour, one value per 25 cm sample and per 8 tiles far off, so steep faces smear and far ones lose their bands. Drawing them per pixel is a change to `M_Terrain`, not made (another branch owns it):

- `TileTerrain` and `FarTerrain` give the ground colour without `BandedRock`, and add per vertex: `UV2 = (band weight, rock share)`, `UV3 = (period in levels, band R)`, `UV4 = (band G, band B)`. Band weight is the summed region weight of the profiles that band; rock share is how much of the vertex is painted rock or cliff.
- They stay separate because a far triangle often spans a whole wall from a flat floor vertex to a flat top vertex, both with no rock, so the shader must find the wall itself.
- In `M_Terrain`'s `CFG Ground Paint` node add inputs `Band` (TexCoord 2), `BandPR` (TexCoord 3) and `BandGB` (TexCoord 4). Put this **above** `if (Detail <= 0.0) return Base * Tint;`, or distant pixels never reach it:

```hlsl
float WallHere = 1.0 - smoothstep(0.55, 0.8, abs(normalize(cross(ddx(P), ddy(P))).z));
float Period = max(BandPR.x, 0.001);
float Stripe = 0.5 - 0.5 * cos(6.2831853 * P.z / 100.0 / Period);
// Settle on the average once a pixel covers a good part of a band, so it doesn't shimmer.
Stripe = lerp(Stripe, 0.5, smoothstep(0.2, 0.5, fwidth(P.z) / 100.0 / Period));
Base = lerp(Base, float3(BandPR.y, BandGB), Band.x * max(Band.y, WallHere) * Stripe);
```

- 100 is the level height in cm: check it against `FTileGridLayout::LevelHeight`, and measure `P.z` from the grid's origin.
- A mesh without these channels has band weight 0 and looks as before. Run `-run=TerrainSetup`, then `-run=SnowSetup`.
- Near/far specs that compare vertex colours then need the band data compared as well.

**Waiting (2026-12-23):** not to be made until the other branch's `M_Terrain` is merged; its changes are uncommitted in the `field-batch` worktree. What it would and would not mend:

| Flaw | Mended by the change |
|---|---|
| Far walls lose their bands | Yes |
| Badlands band colour smears on near cliffs | Yes, the colour |
| Badlands regular wavy stripes | No: `M_Terrain`'s own wall strata (`GroundPaintShader.h`) |
| Badlands pale flecks | No: probably sand colour on small lips, not diagnosed |
| Autumn grey vertical smears | No: autumn has no bands; not diagnosed |

### D83. Water keeps one colour in every region, for now

**Problem:** autumn streams read over-bright. The colours are constants in `M_WaterSurface` (`WaterCode` in `TerrainSetupCommandlet.cpp`), and the deep colour starts 1.5 tiles from a bank, so a stream of one or two tiles is shallow turquoise all over. Streams stay 2 tiles wide.

**Change needed, not made** (an existing asset, which another branch may own):

- `FRegionTerrainSettings::WaterTint`, white by default, about `(0.6, 0.72, 0.8)` for autumn (a guess to tune on screen).
- `TileTerrain` and `FarTerrain::AddWater` write the tint, blended by region weight, into the water sheet's vertex colour, which is white and unused today.
- In `WaterCode` add a vertex colour input `Tint` and multiply the two water colours only, so the foam stays white: `float3 Color = (Bank < DeepStart + 0.25 * N ? Shallow : Deep) * Tint;`. Connect it in `BuildWaterGraph`.
- Run `-run=TerrainSetup`, then `-run=SnowSetup`.

### D58. The sky has moods

- **One rule in front of the others:** `SkyMood::Get` combines `MorningFog`, `Dew`, `LeafFall` and `WildlifeRules` with the farm's real sunset, rain, snow and frost. Fireflies wait for the dark and stay all night (`WildlifeRules`). The `Fireflies` rule ends at 23:00, and midsummer is light until nine, which would leave less than a minute of play.
- **Fog:** the toon post process draws the ground's haze and ignores the height fog, so `USkyMoodComponent` moves `HazeStart`, `HazeEnd` and `HazeMax` on a runtime copy of the level's `MI_PP_Toon`. No asset changes.
- **In the air:** fireflies, leaves and butterflies are instanced engine shapes around the farmer. They grow and shrink instead of fading. Fireflies use `M_MoodGlow` (unlit, `-run=MoodSetup`), because the toon bands darken any base colour at night.
- **Chimney smoke:** houses with a chimney (`VillageModels::FindSmoke`) smoke while somebody is in (`VillagePosts::GetHousesInUse`, asked with where the villagers of `AVillage` really are, D76), more in the cold.
- **Thunder** follows its flash by the distance of the strike (`ThunderDelay`).
- **Left for later:** aurora and rainbow need the sky dome's material, and the farming camera looks 50 to 60 degrees down.
- **Check:** `CFG.Mood.Force 1` shows everything at once, `CFG.Mood.Report` says what is shown.

### D59. Cows and sheep share the yard with the hens

- **One yard, two houses:** `FAnimalYard` also holds the barn (`bBarnBuilt`, `BarnTile`) and its `Herd`. Ids, feed and petting are shared: the least happy animal eats first, whatever it is. Neither house needs the other. Hens stay in their own array, because places and hatching count them.
- **Milk:** `MilkYield` after every fed night. A heart is ten points of happiness, and petting a cow counts as brushing it.
- **Wool:** `WoolRegrowth` asks whether a sheep was fed. The answer is "on more nights than not since it was shorn", so one meal at the end does not make a fleece. Grown wool stays until it is shorn.
- **The lot:** the barn takes 5x4 tiles on the other side of the home tile (D96), placed after the henhouse and with a tile between them. It is reserved from the first day, also on older farms.
- **Workshops:** the butter churn works at once. The cheese shelf takes milk one for one, and `CheeseAging` gives three cheeses. The loom gives a load back as a whole: cloth when all of it is woven, wool before that.
- **Left out:** `ButterChurn::Seconds`, because no other workshop makes the farmer stand and wait. The barn has one size.

### D61. Pests cost health, not the crop

- **When:** in a summer night each growing crop has a 1% chance to catch pests. From there `PestSpread` takes them to neighbours of the same crop, 25% a night each. On the first morning of autumn they are gone.
- **What they cost:** 20 health a night (`CropGrowth::PestDamage`), of which a watered crop gets 10 back. So a field left alone gives a smaller, poorer harvest and never dies (D52). New pests cost nothing in their first night: the farmer has the day to see them.
- **What helps:** the bare hand picks them off (`EFarmAction::ClearPests`), and nothing comes or spreads within a scarecrow's reach. A scarecrow does not drive off pests that are there already. A ripe crop is simply harvested.
- **How:** `UCropSubsystem::PassPestNight` runs after growth and storm, and before fallen crops seed themselves (D74), so no seedling comes up with pests. `FCropState::bPests` is saved with the crop; older saves have none. `ACropVisuals` draws four dark bugs on the crop until there is art.

### D62. The village gathers a basket each season

- **What:** four sets, one a season (`VillageCollections`), of crops, fish and finds that can all be had in that season. The noticeboard asks for the current season's. One choice hands over everything carried that is still missing, the worst quality first.
- **Reward:** 150% of the normal price, like an order, and a heart with each of the village's three people. Each set is completed once. It is friendship on top: it neither needs nor uses up the day's gift.
- **Fish:** only chub, which lives in every biome's water. A part whose asset is missing is left out, so the set can still be completed.
- **Saved:** what was given, by season and id, and which sets are done, in `FVillageLife`. What was given stays, so an unfinished basket goes on next year. `FBundle` is built from it when needed.

### D63. A nap, and the text rules that needed no screen

- **Nap:** the bed's second choice, an hour and a half (`Nap::Minutes`, after which more sleep gives nothing) for 30% of the maximum energy. It is off for a rested farmer and when the day would end first. A tap on the bed still sleeps.
- **Time:** `UDayCycleSubsystem::PassHours` only moves today's clock on. The sky, shops, village and weather read the clock, rain that has begun waters the farm at the weather's next tick, and the placed things work through the minutes that passed. The farmer's effects run on their own timers, so `UFarmerComponent::TakeNap` shortens them. Crops grow only in the night, so a nap never ripens anything.
- **Text:** the HUD names the part of the day (`DayPhase`), the bed tonight's moon (`MoonPhaseName`), a villager when you last talked (`TimeAgoText`), and the noticeboard counts down to the festival (`CountdownText`) and lists what the basket lacks (`ListText`).
- **The rest** of the text rules are in the farmer's journal (D67).

### D64. Nine ripe crops grow into a giant one

- **When:** on every tenth morning (`GiantCrop::CanForm`), a 3x3 square of ripe crops of one kind on level ground grows together. Overripe crops are too late. Only one crop for each season can: carrot, tomato, pumpkin and kale (`UCropType::bCanBeGiant`).
- **What it gives:** one harvest from any side takes all nine and gives twice what they would have given (`GiantCrop::YieldFactor`, chosen by hand: no rule sets it), at their average quality. Tomatoes grow again as nine plants.
- **How:** still nine crops, each with its place in the square (`FCropState::GiantPart`), so saving, frost, storms and rotting needed nothing new. `UCropSubsystem::FindGiant` checks the whole square every time, so a square that lost a part is plain crops again. `FormGiants` goes row by row, so a load gives the same squares, and runs after the night's frost and before the autosave.
- **Drawn** by `ACropVisuals` as one large model in the middle (D94). Without the model the ripe crop's shape stands in, at most 150 cm high. The farmer walks through it, like through every crop.

### D65. Northern lights and rainbows have a dome of their own

- `Aurora` and `Rainbow` decide when: clear winter nights from 20:00, and clear mornings from 6 to 11 after a wet day. `SkyMood` adds the real sky (no aurora before dark, no rainbow in rain) and `ASkyController` fades both over 20 seconds, because the rules jump at the hour.
- **Drawn** on a second dome just inside the first with `M_SkyLights`, an additive material made by `-run=MoodSetup`, so `M_SkyDome` and `MPC_Sky` stay untouched. The aurora hangs in the north (-Y); the bow stands 42 degrees around the point opposite the sun, so it sinks as the sun climbs.
- The farming camera looks down: both are mostly seen in the shoulder view. `CFG.Mood.Force 1` turns both on, but the bow stays below the horizon once the sun is above 42 degrees. For a picture: about 7:00, facing away from the sun, 20 seconds after forcing. `CFG.Mood.Report` says how strong they are.

### D66. The seasons colour the grass and the leaves

- `SeasonColors` gives a colour and an amount for grass and for leaves; spring is how the land was painted and changes nothing. Over a season's last four days they move to the next one's (`SeasonBlend`). The colours come from the T-074 drawings and wait for the user's verdict.
- **In the materials** (`-run=SeasonSetup`, node "CFG Season Colour" under the snow): the green parts take the season's colour at the brightness they already have. A plain multiplication does not work, because the painted greens have almost no blue. `M_Terrain` uses the grass colour. On `M_ToonProp` only what sways in the wind turns, and material instances choose with `SeasonTint`: grass like the ground, evergreens not at all.
- `-run=TerrainSetup` rebuilds `M_Terrain`: run SnowSetup and then SeasonSetup after it.
- Bare winter trees and spring blossom need models of their own.

### D67. The farmer's journal

- **J** (or Back on a gamepad) pauses the game and opens a field notebook with five pages: backpack, calendar, village, farm book and map. Q and E or the tabs turn them, the wheel scrolls a full backpack, the D-pad or left stick picks an item in it, J or Escape closes it. It does not open over a wheel. In the editor Escape ends the play session instead.
- **What a page says** is made by `JournalPages` when it is opened, as plain text and numbers read from the game: nothing changes in a pause, so nothing is updated. This is where the last text rules are used. The village page has all six villagers by name and work (D69, D72), each with something from that work (`JournalIcons::GetWork`). Drawn portraits were tried in six styles and turned down; pictures of the real models may take their place.
- **Drawn** by `UJournalWidget` in the pixels of the notebook drawing, 1536 x 1024 (`JournalLayout`), and scaled to the screen. There is no widget blueprint. The widget takes no input: the controller passes it on, and the widget looks where the cursor is.
- **Input in a pause:** the journal's actions are made in code with `bTriggerWhenPaused` and do not consume their keys, so E still turns the camera when the journal is closed. Opening clears held keys, because the pause swallows their release.
- **Drawings** are textures named after what they show (`JournalIcons`). The sources are in `Art/Journal`, imported by `.claude/scripts/make_journal_assets.py`. A missing one shows its first letter. Seeds and preserves are one bag and one jar with the crop on top; the moon is a full moon with a shadow drawn over it.
- **The map** is painted from the tiles when its page opens (`JournalMap`): washes, ink where the ground changes, small trees, peaks and ripples. It shows the part with the farm, the nearest village and the farmer, moved to stay on the map: farms often lie near its edge.
- The look is the T-077 design. T-003 and T-075, with wooden frames, were turned down as childish.

### D68. Villagers walk

- **The schedule is unchanged** (`VillageSchedule`, `VillagerPosts`). When a villager's post changes, `AVillage` sends them there instead of moving them. Nothing is saved.
- **The way** is an A* search over the tiles around its two ends (`VillageWalk::FindRoute`): eight directions, no cut corners, roads first, farmland last. When something is put in the way, they look for another. The search goes 48 tiles around the two ends: some shops lie across a stream, 60 to 90 tiles on foot. With no way at all they are moved, as before. `CFG.Village.Routes` tells how far everyone walks and who has no way.
- **On time:** villagers leave for work early, by an estimate of the walk and at most half an hour, so somebody stands at the shop when it opens. Everything else they leave for when the hour comes.
- **When the clock is set** instead of running on (a save, a night, `SetTime`), they are at their places at once.
- **Meeting the farmer:** a walker stops for a farmer within two tiles and turns to them, for up to 8 seconds. After that they walk on until the farmer has been away. This makes them possible to talk to on the way. Someone standing also turns to a farmer nearby.
- **Doors:** they walk into the building box and are hidden there. Two who share a house leave a moment apart and at different speeds.
- **Cost:** idle and walk switch without a blend. Villagers have no collision, so they pass through each other and the farmer. The stall is open while its seller walks to lunch and back.
- **Check:** `CFG.Village.SetTime 2 8.4` near the home village, then watch them go to work. `CFG.Village.Report` shows `where->goal` for who is walking.

### D69. Generated people and what they say

- **People:** `VillagePeople::Make` gives each villager a name, an age, two traits, a past, a want, a secret and a tie to each of the others, from the seed alone. Jobs, birthdays and gift tastes are the same in every world. There are always two rivals and two old friends, for the stories to come.
- **Known by hearts:** the panel shows the name and job at once, traits from one heart and the past from two. Wants are told from two hearts and secrets from four.
- **Lines** are a table in `VillagerLines.cpp`: a text and what has to be true for it (`FVillagerLine`). The line that is most about the moment is said first, events before weather before character. Chance decides between equals, the same after a reload. Edit the texts freely, but never an id: saves know lines by it.
- **Not repeating:** `FVillageLife::Heard` remembers when each line was said. A line rests for 14 days, stories about themselves for 56. After three new lines in a day a villager repeats the last one. Older saves load with nothing heard.
- **Moments** are gathered in `VillageStation`: weather, season, festivals, birthdays, gifts, their own order, long absence, tiredness and the best crop of last night. That last one is not saved, so it is not mentioned after a load.
- **Messages** stay longer the longer they are. They wrap above the tool panel, and a villager's line has at most a hundred letters.
- **Not done:** the noticeboard, letters and the journal still name villagers by their job. Looks follow the job, not the person.
- **Check:** `CFG.Village.People`, then `CFG.Village.Talk N` a few times on different days.

### D70. What villagers remember and pass on

- **Deeds:** gifts they like or dislike, birthday gifts, filled orders, donations and winning tickets are kept in `FVillageLife::Deeds`, each with its day and the thing. Gifts they do not care about are not. One of a kind per villager a day.
- **Forgetting:** a deed is forgotten after a season (28 days). The first of each kind for each villager stays, and after that season they speak of it as something from long ago. So the list stays short.
- **News goes round by rule** (`VillageMemory::GetDelay`): a day between old friends and cousins, two between neighbours, four between rivals; a day less from a gossip, a day more from someone shy, never the same day. It takes the quickest way, also through a third villager, who is then named. Only the deeds are saved: who knows what follows from the people and the days. Donations and prizes are known to all by the next day. What was done for others is news for 14 days.
- **Lines** ask for a deed and for how it is known: their own, long ago, told or relayed (`FVillagerLine::Deed`, `News`). They come after the day's events and before the weather, one a day per villager. Item names can be one or many ("Pear", "Berries"), so lines write "the {Thing}" or "your {Thing}" and never "it" for them.
- **Gossip about each other:** those with that trait tell what the others did before and what they want, from one heart. Nobody passes on a secret.
- **Only talk:** news changes no friendship. A gift to one costs nothing with their rival.
- **Older saves** load with no deeds.
- **Check:** `CFG.Village.News` logs who knows what and from whom; `CFG.Village.SetTime` moves the day on.

### D71. Stories in the village

- **A story is a template** in `VillageStoryBook.cpp`: which two villagers can play it (their tie and hearts), its steps, and an ending for each answer of its last choice. What they say is in `VillagerLines.cpp`, by the story's id and the step's number. So a new story is data only.
- **Steps:** hear someone out, bring something, give a gift they like, answer a question, or wait some days. Bringing and answering are options on the villager's wheel (`EStationVerb::Story`), before the gifts.
- **When:** a talk begins a story that fits when none is running and the last one ended five days ago or more. Which one follows from the seed and the number of stories told. Every world can play all of them, because it always has two rivals and two old friends.
- **The three so far:** the ladder (two rivals; the farmer takes a side or makes peace), the surprise (a party for an old friend; keep the secret or not) and an old dream (what a villager wants, once for each of them).
- **Endings** give friendship, and may change what the two are to each other for good: `VillageStories::GetPeople` applies them on top of `VillagePeople::Make`. Ask it for the people, not `Make`, wherever ties matter. News then also travels by the new tie.
- **Finding the way:** the noticeboard shows the story and what to do next, and so does the panel of the villager it waits for. A step's line comes before everything else, also when the day's three lines are used up. The other villagers comment, and speak of it afterwards.
- **Saved** in `FVillageLife::Stories`: who plays, the step, its day and the answer. Never change a story's id or the order of its steps. A running story that has left the book is dropped.
- **Check:** `CFG.Village.Story` logs them, `CFG.Village.Story Next [answer]` begins one or does its step for free.

### D72. Six villagers

- **Who:** the storekeeper, the seed seller and the blacksmith are joined by a feed seller, a weaver and a gardener. Six is what friendships and their save already had room for. The numbers are in `VillageSchedule`.
- **Where they work:** the feed seller at the feed store, which stood empty until now (it sells nothing yet). The weaver and the gardener have no shop: they work outside their own house and go in when it rains. No building was added, so existing worlds keep their villages.
- **A door on a slope or by the water:** its shopkeeper stands on the nearest free tile around the shop. Before, they stayed home all day. In the home village of seed 5 the storekeeper walks 67 tiles from the square, more than an hour on the clock, so they hardly get a lunch break.
- **Homes:** two or three houses hold all six, so up to three share one.
- **People:** with six, no two have the same past, and ties are mostly neighbours. Two rivals and two old friends are still certain. Existing worlds keep names and ages; pasts, wants, secrets and ties are dealt anew.
- **Stories:** which story comes next is chosen first, then who plays it. Otherwise the dream, which anyone can play, would crowd out the others. A world now has eight in all.
- **Looks:** mannequins in two figures, tinted by job, until there are approved models.
- **One more villager** needs: a number in `VillageSchedule`, a name and tastes in `VillageLife`, a colour in `Village.cpp`, lines in `VillagerLines.cpp`, and more room in `VillageFriends`.

### D73. Weeds take from the crops beside them

- **Before:** `HasWeeds` said which neglected fields had weeds, but nothing showed or used it.
- **Decision:** a crop loses 3 water and 1 fertility a night for each of the eight tiles around it that has weeds, at most 12 and 2 (`WeedRules`). The farmer pulls weeds off farmland by hand or with the hoe, for the energy of a harvest, and one weedy tile in three gives a compost (`WeedRules::GivesCompost`).
- **Why:** an abandoned corner should matter to the field next to it, but gently (D52): weeds never cost a crop health themselves, and a tended field never has any.
- **How:**
  - Weeds are still worked out from the neglect counts, so nothing new is saved. Pulling them removes the count, and it starts again.
  - The weeds that stood there during the day are the ones that count: the night looks at them before it grows or ends any. Their share goes into the same edit as drying and feeding.
  - On a field that has already turned to dirt they cannot be pulled, only tilled under. Without its count the dirt would stay bare for good.
  - The compost depends on the world seed, the day and the tile only, so loading a save does not roll again. It is as much as the compost bin makes of three crops.
  - Farmland turns to dirt after 5 neglected nights. It was 3, which left one day to pull the weeds.
  - No weeds show under a crop or anything placed. Planting over weeds is allowed and clears them.
  - `AWeedVisuals` draws them in uneven clumps, the same on a tile every time: dandelion and plantain on farmland, dry grass, thistle and dock on dirt. Each has a model in flower and a leafy one, so that a field does not look planted. The models are made by `AssetTools/tools/blender_weeds.py` and imported by `ue_import_weeds.py` into `/Game/ChillFarmGame/Weeds`.
  - `CFG.Farming.GrowWeeds` makes a weedy field around the farmer to look at, larger with a number after it.
- **Cost:** with the default counts farmland is weedy for three days before it turns to dirt, and then for five more until it is grass. Water, rain included, ends weeds on farmland, because a watered field is not neglected.

### D74. Fallen crops seed themselves

- **Before:** a crop nobody harvested fell after 21 nights and left an empty field.
- **Decision:** it comes up again on its own tile with a chance of 30 percent, and on each of the four tiles beside it with 10 percent (`SelfSeeding`).
- **Why:** with the weeds (D73) an abandoned field goes wild in patches instead of all at once. A crop leaves less than one seedling on average, so the field still thins out, and leaving crops to rot never pays.
- **How:**
  - `GrowOvernight` lists what fell and `SowFallen` plants it, before the neglected land is counted, so a tile with a seedling is not neglected. Seedlings are ordinary crops: the save, the frost and the rotation treat them like planted ones.
  - Seeds need empty farmland. Weeds and placed things keep them out.
  - The rolls depend on the world seed and the day only, like storms and birds. A world without weather has no seed, and nothing comes up.
  - Crops that grow back after a harvest do not seed: they already come back by themselves.
  - `CFG.Farming.RotCrops` and then `CFG.Farming.NextDay` show it.
  - A seedling can come up in an empty bed beside the fallen crop. So the tile wheel has "Dig up" (`EFarmAction::DigUp`) for every crop that still grows: with the hoe, for the energy and wear of tilling. The seed is lost and the field stays.
  - Digging up is never a tap or the hoe's own action, like spreading compost: a stray click must not destroy a crop. Ripe and rotten crops are harvested instead.

### D75. The menu shows the land around the last save

- **The save carries the picture.** `FSavedLand` holds the tiles, resources, stations, villages and bridges of the player's chunk and four chunks around it, compressed. Loading the farm never reads it, the map still comes from the seed. The menu puts it into a grid of the full map size with the rest not generated, so every saved coordinate stays valid and no world is generated.
- **The game's own map is streamed in behind the menu** for its sky, light, fog, toon look and tile grid (`AMenuFarm`). Its generator is only started by the game mode, so it stays idle. The menu map's sun and sky go when it appears.
- **The menu can never save.** Its world holds a piece of the farm, so `AMenuGameMode::InitGame` makes `UFarmSaveSubsystem` read-only before anything is shown, and the clock stands still.
- **A save from before sunrise is shown a little after it** on the same morning. The game saves itself at 6:00, in the dark, and nothing could be made out. Point lights do not show under the toon look, so a lantern was no way out.
- **The farmer** stands within six tiles of the player: at a ripe crop, else a growing one (not in the rain), else by the water, else resting (`MenuFarmRules`). The camera looks from the clear side that shows most of the farm. By the water they fish: `A_Farmer_Fish` is the idle clip with the right arm solved to hold a rod (`.claude/scripts/ue_create_farmer_fish_clip.py`), and the line follows the rod's tip. The float goes to the nearest water the camera sees over the near bank, up to 12 tiles out, and the farmer turns a little to it, with the rod still in the picture, and by water too narrow for that they rest instead (`FindSeenCast`). Plants that would cover the float are left out like those before the signpost.
- **Nothing growing hides the signpost.** Ground cover taller than the line of sight to the planks, the lens or the farmer's legs is left out (`MenuFarmRules::GetCoverLimit`, given to the fill as a ceiling), so grass stays and reeds go.
- **Villagers keep clear of the farmer.** One who would stand beside them or before the camera is not shown (`AVillage::SetKeptFree`). Weeds count against a view too, and are saved land like the crops.
- **The land goes on to the horizon.** The menu draws 80 m of detailed ground. `MenuHorizon` lays a coarse sheet beyond it that repeats whatever is at the saved land's border, so a farm at the map's edge has land or sea behind it. A view with real land in it is still preferred.
- **Cooking:** the farmer's clips and the rod are loaded by path, so their folders are in `DirectoriesToAlwaysCook`. So are `World/Materials` and `Rendering` since the first packaged run of the menu (2026-12-23): the ground, the water, the wind lines and the snow trail were missing from every packaged game.
- **Check:** `ChillFarmGame.UI.MenuFarm`; `CFG.Menu.Continue` opens the saved farm without a mouse.
- **Giant crops** are taller than the farmer, so no view has one in the picture before them, unless there is no other view, not even up to 14 tiles from the player.
- **Bridges** near the player are saved whole, with whether they are repaired, and built by `ABridge` as in the game (`UBridgeSubsystem::Show`). Their signs are not among the saved stations. The farmer neither stands on their banks nor fishes under them.
- **Without a picture** (no save, an older save, no clear view) the menu shows the placed scenes as before.
- **New Game and Continue open `GenerationTest`.** They used to open `CFG_TestMap`, which has no generator.

### D76. Days that differ, and villagers who meet

- **Why:** villagers walked the same way every day and ignored each other. What makes a village look alive is seen from afar, before any talk.
- **Plans** (`VillageDays::Make`): shops keep their hours, but lunch, the evening and the closed day are free. Then a villager goes to the square, a friend, the water, on a stroll or home. Traits, past, want and secret decide what is likely: someone shy avoids the square, and whoever cannot swim never goes to the water. The weaver and the gardener may also start late or stop early.
- **The whole village is planned at once**, over the same free hours, so that two friends are free together and no two get the same tile. It follows from the seed and the day, so nothing is saved.
- **Rain, birthdays and festivals** come before the plan. A place that is missing or built over is swapped for the square (`VillagePosts::GetPlannedPost`).
- **Friends meet outside** the door, not indoors, where nobody would see them.
- **Chats** (`VillageChat`, lines in `VillageChatLines.cpp`): two who stand together or cross paths stop, face each other and swap words. Friends and cousins have two exchanges, others one. Whoever is on the way to open a shop does not stop. Villagers of the home village call out to the farmer once a day.
- **They are not talks:** they never go into `FVillageLife::Heard`, which would use up the day's lines. The last 40 are remembered until the game closes, and a third of the lines has its turn each day. Lines about an event or a deed do not wait for theirs.
- **Only near the farmer** (18 m), at most two at once and never side by side, with the speaker's name over their head (`UFarmerHudWidget`).
- **Not done:** work animations (hammering, watering). They need new art.
- **Check:** `CFG.Village.Week` logs the plans of seven days, `CFG.Village.Chats` counts chats and calls. `Log LogCFGVillage Verbose` logs every word.

### D88. The farmer is put together from parts, and closes its hands on what it holds

- **Before:** the player was the one-piece `SK_Farmer`, saved in `BP_CFG_Character`. The modular Tripo farmers were imported but not used, no tool was ever shown in the hand, and fingers stayed open.
- **After:**
  - A look is `FFarmerLook`: a part id each for head, torso, legs, feet and hat, plus extras. It is never one character number, so a later editor and old saves keep working. `FarmerLooks` (pure) holds the farmers: Young, Girl and Bearded are selectable, the other three are for villagers. `Resolve` turns every missing, unknown or unselectable part into the Young farmer's.
  - `AChillFarmGameCharacter::ApplyLook` is the one way to change the player's look. `UFarmerBodyComponent` puts the torso on the character's mesh (it runs the animation and has the hand, back and hat sockets); head, legs and feet follow its pose and use its bounds: parts have no physics asset, and bind-pose bounds culled a lifted boot. C++ applies the look at `BeginPlay`, over the mesh the Blueprint saved, so the Blueprint is not resaved. `CFG.Farmer.Look` switches farmers, mixes parts or goes back to `SK_Farmer`.
  - `UHeldToolComponent` shows the selected tool, or the one a farm action is being done with, on `hand_r_tool` or `hand_l_tool`.
  - Every tool's handle is 1.5 cm in radius where the hand takes it (`blender_tool_grips.py`): the 6 cm shafts they were built with are thicker than these fingers can get round.
  - Each model has one one-frame clip with both hands closed on that handle, `A_Farmer_Grip_<model>`, chosen by the body mesh's name (`tripo_grip_fit.py`). One shared pose does not fit: the curl a finger needs differs from a twentieth to the whole range between models. The farmers' fingers are wrapped joint by joint and may sink 4.5 mm into the wood: air between finger and handle reads as an open hand. A clip that is applied exactly can still look open, so judge it by eye. Where the handle lies is in each mesh's hand sockets. The anim instance's proxy blends the clip over the graph's result, so action clips cannot undo it and no AnimBP has a node for it.
  - The seed bag holds its arm 12 degrees out from the body (`FHeldItemLook::ArmOut`), and the leading arm moves 6 degrees out while a long tool is swung (`SwingOut`), clear of the clothes. The basket's arm takes a steady hold instead of the animation (`Carry`): elbow beside the body, forearm out and forward, and the fist rolled so the bail is level, front to back (`FFarmerAnimInstanceProxy::CarryArm`). Its bowl is narrowed to about 33 cm and it is held at 85% (`Scale`), so that it clears legs and sash (`FarmerClearance` measures it, the specs check 4 cm at rest). It is swung 14 degrees about its bail and hangs from the fist: after the pose, most of its tip about the bail and half of the rest is taken out (`HeldItems::HangRotation`); it leans 20 degrees away from the body standing and 46 at a run, where the knees come up under it. The watering can takes no shift or turn: its handle is modelled where the grip closes. While a long tool is swung (`bTwoHanded`), the proxy bends the free arm with two-bone IK so that hand takes the shaft (`HeldItems::OffHandGrip`, 10 to 22 cm ahead of the leading hand), from the side that bends its wrist least (`RollToward`) with the forearm taking most of the twist, and closes it fully; where the arm would be stretched straight or the wrist wrung (`ReachWeight`), the hand stays with the clip and closes part of the way. No clip was made for any of this.
  - Legs end in a modelled waist (`tripo_waist.py`) that fits under the model's own torso. Parts of different models do not fit yet: under a shorter torso there is a see-through gap (Girl torso, Young legs), and wider legs stand out as a flat shelf (Bearded legs). The data allows mixing and the game does not offer it.
  - The farmers carry the pack on two leather straps of their own (`tripo_straps.py`): `SK_<model>_Straps` beside each torso, fitted over its clothes and collar, padded over the shoulder, then under the arm and back to the pack in one curve (the torso has no surface there, only the hole the arm was taken from, and a band laid on its edges zigzagged), skinned to the body, its ends riding on the pack's bone, `spine_02`. Their pack is `SK_Backpack_Strapless`, the old pack with its folded loops pressed into the back panel. `BackpackSocket` on their torsos is set in depth, height and tilt to each back. `SK_Farmer` and `SK_Backpack` are as they were.
  - Tripo painted orange patches inside the elbows; `tripo_sleeves.py` repaints them in the texture.
  - Not verified, or known to be wrong: the pack is rigid on the middle spine, so in deep bends it can still stand a little off the back, shirt faces at the side stretch flat or into a thin sliver; while running the pack's flap swings open and shows slits, as `SK_Farmer`'s does; the watering can's spout points sideways in the watering clip; the Beekeeper's and Carpenter's free hand does not reach a long tool's shaft (villagers hold no tools in the game).
  - The folders of the selectable farmers, the tools and the clips are always cooked: a soft path in C++ cooks nothing by itself.
- **Why:** the selection screen and the save only need to hand over a struct. Closing the fingers in C++ keeps one binary asset (the AnimBP) out of the change.

### D90. The menu signpost is built by script, with its own material, lettering and sounds

- **Before:** the signpost was engine basic shapes with `UTextRender` names and no sound.
- **After:** `AssetTools/menu_sign` builds everything: `make_menu_sign.py` (Blender: post, beam, four planks, rope loop, rope, knot, the four names as raised letters, and one painted atlas), `make_menu_sounds.py` (synthesised creak, knock and dull thud) and `ue_import_menu_sign.py` (into `Content/ChillFarmGame/UI/MenuSign`). Ropes are spline meshes from the beam loop, or from a hole in the plank above, to the knot on the plank below, so they stay tied in every pose. They are always straight: each one carries a plank.
- **Material:** `M_MenuSign`, not `M_ToonProp`: the sign needs a tint, a grey and a glow per plank, unlit lettering and none of the wind, snow or see-through. The painted highlight is in the vertex colour. A toon post-process repaints every surface that has a base colour and drops its glow. The lettering therefore has none (`Look.B` = 1) and only shines, so it reads at night with or without the toon pass; wood and rope go dark with the world.
- **Lettering:** meshes made from M PLUS Rounded 1c ExtraBold (SIL OFL, licence beside the font; the font itself is not shipped). They are English only; a plank without a letter mesh shows its `FText` in a text component.
- **References are hard**, unlike D41's rule for art: the menu needs the sign in its first frame, and a cook takes what the class refers to without a config entry.
- **Check:** `ChillFarmGame.UI.MenuPlank`; outside shipping, `CFG.MenuSign.Hover 0..3` and `CFG.MenuSign.Hold 1` stand in for the mouse.

### D91. Bridges to repair

- **Where:** `BridgePlan` looks for straight water of at most six tiles between two flat banks on one level, two tiles wide, where walking around takes more than 60 steps. At most 24 on a map and at least 40 tiles apart. It is worked out from the finished map and the seed when the world is made (`UBridgeSubsystem::BuildPlan`), so the generated map and its hash do not change.
- **Broken at first.** A sign on either bank tells the price in wood and stone (`BridgeRepair`). Repairing opens the deck: the water blockers under it go and the navmesh is built again there.
- **Saved** as the first tile of every repaired bridge. Roads do not use bridges yet.

### D92. The mine

- **A room in the same world,** 6000 units below its entrance near the farm, spawned when the farmer climbs down and gone when they climb up. No level is loaded, so nothing else has to know about the mine except what works on the land: the tile under the cursor and the worn paths ask `UMineSubsystem::IsInside` first.
- **What is in it** follows from the seed and the day (`MineFloor`): 14 rocks, one in six with a gem, and one dig of clay. `FMineRun` counts hits and clay. The rocks of the last visit are saved. A hit costs the energy of mining on the map.
- **The night brings the farmer up,** before the morning's autosave. A save made below stores the place on the surface.
- **No navmesh** below, so clicking far away does not walk there; keys and holding the button do.

### D93. The market

- **One stall** in the first village, on free ground near its middle, for both things (`MarketStation`, `UMarketSubsystem`, rules in `MarketDay`).
- **Rent** by the day or the week (`StallRent`). While it is rented the shipping bin brings 15% more; there is no second place to sell.
- **Auction** on every seventh day: one lot, one other bidder, whose limit is 100 to 150% of what the lot sells for, starting at 75%. So nothing is won to sell it again, and money is only taken on a win. `AuctionBid` sets the steps.
- **Saved:** the last rented day, today's bids and where the stall stands. It and the mine's entrance are looked for once and then kept, like the henhouse's lot.

### D94. The crops have models

- **Which:** `CropBook` names a model for every stage (`SM_Seeds`, `SM_<Crop>_Sprout`, `SM_<Crop>_Young`, `SM_<Crop>`) and a giant one for the four crops that can be (`UCropType::GiantModel`). They are drawn at their real size with their own material. How they are made and imported: `Docs/AssetPipeline.md`, Crops.
- **Without the import** the engine shapes stand in as before. `ACropVisuals` looks for each model once, so models imported while a game runs show up in the next one. The cook includes the folder by name, because only code mentions it.
- **Giants** stand 1.9 to 2.5 m high, more than the 150 cm the stand-in is kept to, so they can hide the field behind them from the farming camera. They are shrunk only as far as needed to stay within their nine fields.
- **Wind:** `M_ToonProp` already bends plants by the wind, so all a crop needs is its `WindResponse`: 1 for wheat, 0.7 for corn, little for staked and heavy plants. Seeds and giants do not move. The values are chosen by hand and have not been seen in the game. Crops stop moving at `ResourceSwayDistance`, because the farming camera zooms out past the grass's distance.

### D95. Lamp posts and calendar dates

- **Lamp post:** a placed thing from the workbench (10 wood, 5 stone). `LampRules` takes the brighter of its own clock (on by 19:00, out at 7:00) and how dark the sky is, because winter is dark before six. Nothing is saved.
- **Lighting it:** `APlaceableVisuals` ticks four times a second and sets the lamps' lights. A lit lantern wears `M_MoodGlow`, because the toon bands darken any other colour at night. `CFG.Lights.Scale` tries other strengths. `M_PP_Toon` draws the warm light a surface gets beyond what sun, moon and sky can give as two flat pools, so lamps, campfires and the mine's lamps show at night (`SkyShader::ToonCode`; run SkySetup after changing it). It uses the default sun path, not the one in the sky's look asset.
- **Dates:** the HUD, the morning summary, the bed, closed shops and orders say "Spring 5, Year 1" (`DateText`) instead of a day number.

### D96. The farm's things have models

- **Which:** `FarmModels` finds `SM_<Name>` by name in `World/Farm` (the small things, `Docs/AssetPipeline.md`), `World/Structures`, `World/Props` and `World/Trees`. `PlaceableShapes` builds placed things from them, `AFarmStation::BuildLook` the stations and `ABridge` the bridges.
- **Without a model** the engine shapes stand in as before, one thing at a time.
- **Sizes:** buildings stand at the full size of their models, next to a farmer of 1.9 m. `FarmStations::GetLotSize` gives each kind its tiles (bed 1x2, stall and henhouse 3x2, mine entrance 3x3, barn 5x4) and `StationLot` places them; the actor stands on the middle of the front row. Reach counts from the nearest side of the lot. The village's stall and noticeboard keep the footprint their village gave them (D96 only changes their model's scale); the board is at 85%, because its roof would reach into where villagers walk.
- **Places:** `UStationPlaces` keeps the lots of the small stations and the save holds them, so clearing a tree never moves a station; the henhouse, barn and mine keep their own. Every lot that was chosen before is reserved before a new one is looked for. On a changed map (D44) they are kept as well, and the game mode looks for another place only where the ground no longer allows it.
- **Room between them:** `FStationLots` knows the lots of all stations, the saved ones too. Two big ones keep a free tile between them, because roofs reach over the edge of a lot, and nothing stands on the tile in front of a station. This holds when a place is chosen; a saved place is kept as it is. When nothing near has that much room, a tighter spot is taken. The mine is looked for up to 24 tiles away, from a point inside the map.
- **Trees near villages:** `VillageGround::GetClearing` keeps trees three tiles away from every village building, so no crown hides the stall or the noticeboard. `SpawnStations` does the same around the farm's big stations. Felled trees do not grow back there (`UResourceSubsystem::IsTreeless`). Bushes, rocks and what the farmer planted stay.
- **Older farms:** the first load gives the stations their full size where they stood, and trees behind them make way. One without room there moves and gives its old tile back: in the usual row the stall moves one tile away from the bed, and the bank makes way for it. After that nothing moves again. A saved farmer who stood on what is now a station's lot continues on the nearest open tile, and so does a farmer who buys the barn while standing on its ground.
- **Colours:** the generated textures were brighter than everything else, so `AssetTools/tools/mute_textures.py` tones them down to the palette of the handmade things (the mine's bluish stone, which moonlight turned pure blue, becomes grey) and `ue_import_muted_textures.py` imports them. `ue_import_props.py` brings the bright ones back, so run both again after it.
- **Parts that change** are models of their own: a fence post and one rail per joined side, the lantern that glows, the flame that shows only while the fire burns, a bridge's sound and broken planks. A fruit tree is the wild apple tree at the size of its age, with engine spheres for its fruit. It is drawn as an instance, because only instances take the season's colours.
- **Cost:** the folders are cooked by name, because only code mentions them. The animals and the walls of the mine are still simple shapes. The village's buildings follow in D133.

### D106. The same seed gives the same land in the editor and the packaged game

- **Before:** seed 5 at 2048 x 2048 had 255559 resources in the editor and 255561 in the packaged game. The map hashes differed, so a save from one was migrated (D44) in the other.
- **Cause:** float rounding, from the first pass on. The Terrain pass already gave other height, moisture and detail fields; the Biomes pass was the first to turn that into other tiles. Unreal compiles a project's module with exact float maths (`/fp:precise`) for the editor and with fast maths (`/fp:fast`) for the game. `FMath::PerlinNoise2D` sits in the engine's prebuilt Core, and a hash of a million of its values differs between the two as well.
- **After:**
  - `ChillFarmGame.Build.cs` sets `FPSemantics` to `Precise` for every target.
  - Generation uses `TileNoise::Perlin2D`, compiled in this module, and never the engine's noise. It gives the engine's editor values bit for bit (`ChillFarmGame.World.TileNoise`). It reads its gradients off the engine's noise once and rounds them to whole numbers, so the small differences between builds drop out.
  - Maps made in the editor stayed as they were. Maps made by the packaged game changed slightly (`WorldVersion` 4), and their saves are carried over by D44.
- **Rules for new passes:** use `TileNoise` and never `FMath::PerlinNoise2D`. Drawing (`TileTerrain`, `WorldFill`) may use the engine's, as it decides nothing a save depends on.
- **Not covered:** `FMath::Sin` and the like come from the C runtime, which may round differently on another processor. The migration is there for that.
- **Check:** run both builds with `-CFGPassHashes` and compare the `Pass hash` lines. They hold a hash of the tiles, fields and resources after every pass, so the first line that differs names the pass.

### D110. The town is laid out street first

- **For:** a settlement near the farm of 40 to 60 buildings. `VillageLayout` scatters up to seven within 12 tiles of a well and does not scale: it has no streets, and nothing says a door can be reached. The other places stay villages.
- **Rule** (`TownLayout::Build`, pure, not wired yet): a square on flat ground near the given centre; a main street from the square towards the farm and on past it; side streets at uneven spacing and lanes off those, joined here and there into back ways; a green off one of them; then buildings along the frontages, each facing its street with its door on it or up to two tiles back; gardens and fences behind. Houses are placed at the smallest size and, once the streets are cut, built bigger where the ground round them has room, the door staying put. Streets follow a bent curve over the walkable ground and stop before they run beside another. Each is then cut back to the last thing that faces it; a back way stays only when something faces it or both streets it joins are in use.
- **Doors are reachable by construction:** a building is only placed where the steps from the street to its door can be walked, and nothing is placed on streets or paths afterwards. The specs walk to every door.
- **Size** is a setting (`FTownSettings`: 48 buildings, 64 tiles, houses 6 x 6 to 8 x 8, big enough for a room inside). The list of kinds puts the shops the villagers work in first, so tight land gives a smaller town with them in it.
- **Deterministic:** the seed gives one `FRandomStream`, ties are broken by tile, no map order is iterated.
- **Check:** `ChillFarmGame.World.TownLayout`; `ChillFarmGame.Reports.TownPictures` draws the town on eight 2048 maps.

### D111. The town's site is picked for room

- **Before:** the home village stands where road, water and fertility are best at one tile. On eight seeds that place had 0 to 64 lots of 8 x 8 tiles on one level within 64 tiles.
- **Rule** (`TownSite::Pick`): 88 to 152 tiles from the farm, walkable from it, with a flat patch for the square. The place with the most room for lots wins; above 90 lots they count as equal and the nearest to the farm wins.
- **Nearer than 88** would let a town of this size reach the farm.

### D112. Each town plot keeps its own height; the ground is not levelled

- **Measured** (`ChillFarmGame.Reports.TownLand`, `Docs/TownLayout.md`): within 64 tiles of the best centre, 53 to 110 lots of 8 x 8 on one level, 103 to 133 with a level per lot, 165 to 176 after levelling by up to two. A level per lot also gives 48 or more lots at many more centres.
- **Not levelling:** it would be a pass before ramps and roads, while the farm, which the town is measured from, is picked after them; and it changes the land under every old save.
- **Cost:** a town stands on two or three levels, so code that asks for the centre's height (`VillagePosts`, `VillageLayout::IsBuildable`) has to ask for the tile's own when the town is wired in. Levels are one apart and joined by the slopes and ramps the map already has.

### D120. Wild animals are worked out, not saved

The wildlife track of [TownsAndWildlifePlan.md](TownsAndWildlifePlan.md); the code is in `Source/ChillFarmGame/Wildlife/`.

- The map is cut into cells of 32 tiles. A species has a territory in a cell or not, for good (world seed, cell, species). In a territory the day decides where the group lives (a tile that suits the species), how many it counts and whether it is there at all (absent 15% of days). Through the day it moves on every 1.5 to 3.5 clock hours to a place it can walk or swim to.
- Nothing is saved: the same seed, map, day and hour give the same groups (`FaunaPlaces`). What a group does once the farmer is near is simulated live and is not reproduced.

### D121. A species is an entry in a table

`FaunaSpecies` holds biomes, height, seasons, hours, chance, group size, distances, speeds and the models. Behaviour hangs on `EFaunaKind` (walker, hopper, swimmer, flyer, diver), so another animal of a known kind is one entry. Deer, rabbits, foxes, ducks, songbirds and frogs are the first six. Songbirds and frogs keep the hours of `WildlifeRules`, the ones already heard. Butterflies and fireflies stay where they are (`Sky/`).

### D122. Behaviour is a pure simulation over the tiles

- `FFaunaGroupSim` knows the tile grid, what people have put on it, and the farmer's position and pace. No actor, mesh, navmesh or AI controller.
- Its own passability (`FaunaGround`): ramps yes, cliffs no, no corner cutting, never farmland, trees, rocks, buildings or fences. Water only for swimmers, on one level.
- A walker is noticed (head up), then fled from; a running farmer is fled from further off, one standing still can come closer. Deer, rabbits and foxes are faster than the farmer sprints (960 cm/s), so they cannot be run down. The alarm passes through a group: each member reacts after its own delay.
- Ways out come from a bounded search over the tiles around the animal; a cornered one freezes.
- Homes and grazing spots keep 3 to 14 tiles (by species) from farmland, buildings and fences. In a storm ground animals gather round a tree or rock and ducks by the bank, each on a tile of its own (`FFaunaGroupSim::TakeCover`). A fright ends that, and once they are away they look for cover again, clear of the farmer.

### D123. Only what is near exists, and never appears in view

`UFaunaSubsystem` keeps at most 10 groups and 40 animals, the nearest first, within 65 m. A group is put down only where the camera does not look, and taken away only far off (or, once it is leaving, unseen and 20 m off). With the budget full, an unseen group at least 15 m farther than a new one makes way for it, so the animals left behind do not hold the land ahead empty. One group is added per pass, its members' bodies one a frame, and a frightened herd sets off one member per step, so no frame pays for a whole herd. The exception to the camera rule is a world seen for the first time: a load or a clock set by hand. A night passing is not one: those already there stay until they leave. A frightened group that is gone stays away 150 s.

### D124. The animals are jointed static meshes, each with a coat of its own

The models were made in Hunyuan from the approved T-121 B drawings. They are placeholders for a release: its licence leaves out the EU, the UK and South Korea.

- **Parts, no skeleton.** `SM_<Name>_Body` has a socket for each moving part (`Head`, `Leg0` to `Leg3`, `Wing0`, `Wing1`), and `AFaunaGroupActor` turns those parts: head down to feed, up on alert, legs swinging in diagonal pairs, wings only in the air. No collision, so nothing blocks the farmer or takes a tap.
- **Who looks like what** is in `FaunaSpecies` (`FFaunaModel`): a herd is one stag, does and fawns, ducks alternate drake and hen, and the songbird swaps to a second model in the air.
- **Coats.** All share `M_ToonAnimal`. `FFaunaLook` gives each animal a hue, saturation, brightness and back, and how far its dark and pale markings reach (socks, ear tips, tail tip, spots), within the model's ranges. They are sent as custom primitive data, so there is one material instance per model and no dynamic ones. The look comes from the group's seed and the member's number, so an animal that comes back is the same one.
- **Loading.** Code names the meshes (`/Game/ChillFarmGame/Wildlife`, always cooked). `UFaunaSubsystem` loads them in the background and puts no animals down before they are in memory.
- **Size.** Models are life size. The small ones are drawn a little larger (`DrawScale`: rabbit 1.2, frog 1.5), since at true size they are a few pixels from the game's camera.
- **Tools** (`AssetTools/tools/`): `blender_repaint_animal.py`, `blender_cut_animals.py`, `blender_mark_animals.py`, then `ue_import_wild_animals.py`.

### D125. It starts itself

A tickable world subsystem in game and play-in-editor worlds, idle until there is a map, a world seed and the farmer. No game mode, save or generation file changed.

### D126. Regions are told apart by biome and height only

Which region a tile is in is not kept after generation. Animals therefore go by the tile's biome and level: the badlands (desert) have rabbits and foxes, the mountain heights deer and foxes, and the autumn hills look like meadow to them, since both are plains and forest.

### D127. What it costs

Measured 2026-12-25 with the models of D124, on a quiet PC, in an editor `-game` run at 1600x900 off screen (not a packaged build). `CFG.Wildlife.Perf 4 10`, seven rounds of it: 36 animals held, 2 to 11 in view.

- The whole frame: 9.12 ms without them, 9.13 ms with them on average. The round with 11 in view was the dearest, 9.28 ms.
- Game thread: about 0.1 ms more than in the round just before. The subsystem's own tick is 0.06 ms on average, 0.6 ms at worst.
- A world shown afresh (a load, a clock set by hand, `CFG.Wildlife.GoTo`) builds every animal in one tick, 11 to 19 ms in these runs. The placeholders took 17 to 22 ms.

### D130. Small scenes in the village

- **What:** events that come to the farmer, from a note on the back to a race to the well. `Docs/VillageHappenings.md` lists them and says how to add one. They are not stories (D71): no goal, no reward to work for, nothing on the noticeboard.
- **Three parts:** `VillageHappenings` has the rules and the data and knows no world, `FHappeningRun` runs one scene from what is true at the moment, and `UVillageStage`, a component of the home village, looks, sends villagers about and does what the scene says. So the rules are tested without a village.
- **Rare:** at most one a day, never on two days in a row, for certain after five quiet days, and each rests for two weeks or more. New ones are likelier. None begins while a menu or a wheel is open, while fishing, or just after the farmer came to the village; an open menu also halts one that is running.
- **Who plays:** the villagers near the farmer, by points for traits, ties and friendship. Nobody is ruled out for being the wrong type unless the scene makes no sense with them, because a village is small. The rules take any number of people.
- **Near** means near on foot: whoever would have to go round by a bridge is not asked, and nobody in a scene is sent on such a way, except home.
- **An actor** is directed by the stage and follows no plan, stops for nobody and joins no chat. Afterwards they walk back to their day from where they are.

### D131. What a save keeps of a scene

- **A running scene is not saved.** It lasts seconds, and villagers' walks and chats are not saved either: after a load everybody is where their day has them, so half a scene would have nobody in place. It also ends when the clock jumps. It then counts as a try that came to nothing.
- **Marks are saved, for their day:** the note, the hiccups and a purse the farmer picked up last longer than a scene, and the player would notice them missing after a load. The night clears them. The small scenes around a mark can come several times a day.
- **What is over is saved** in `FVillageLife::Happenings`: the scene, its ending, who was in it and which lines were said. It serves the rests, keeps lines and themes from coming back too soon, and is what villagers speak of from the next day on (`FHappeningTopic`), once a day at most. Records go after 84 days.
- **Older saves** have none of it and load as a village where nothing has happened yet.

### D132. The note on the farmer's back

- **Only the player sees it.** Nothing in the game says that it is there: no message, journal entry, sound or line, also not days later. The farmer does not react either, except for a stumble when somebody does what it asks.
- **`UBackNoteComponent`** hangs it on the backpack, or on the back without one, by the size of the mesh. No character asset knows of it. It is larger than paper is and leans back, so that the farming camera can read it.
- **A kick** pushes the farmer a step, never into water, over an edge or against something, and costs nothing.

### D133. The village's buildings have models

- **Which:** `VillageModels::GetLook` names the `FarmModels` model of each kind: store, smithy, well, noticeboard, and the barn for the feed store. Two houses in three are farmhouses, the others lodges; the house's first tile decides, so nothing about it is saved. Engine boxes (`VillageBoxes`) stand in for a missing model.
- **Sizes follow the doors.** At their native size the houses' doors are 1.1 m high, next to a farmer of 1.9 m. Plots are square and the model fills its plot: houses 6x6, 7x7 and 8x8 (doors 1.5 to 2 m), store 5x5, smithy and feed store 4x4, stall 2x2. The well and the noticeboard keep one tile and reach over it; the well is stretched upwards, because villagers stand on the tiles around it.
- **Houses differ:** the houses of a village take the three sizes in turn, from one the seed picks, so on open land no two are alike. Where it is tight a house shrinks as far as it must, at the worst to 5x5.
- **Room:** buildings stand up to 14 tiles from the well (12 before). A shop that has no room is tried a tile smaller before it is left out. A village with something missing or smaller is laid out up to 12 times, in turn widest first and every kind first; the layout with the most kinds wins, then the one with the most buildings. The noticeboard takes any tile 2 to 4 tiles from the well when its four usual ones are taken.
- **Level ground:** village places used to be scored by road, water and soil alone, so some stood on a ledge with room for a well and a stall. `FVillageSettings::MinLevelTiles` (360 of the 841 tiles a village may use) puts such places behind all others. Only in worlds with regions: the village roads are part of the map, so older worlds would no longer match their saves.
- **Doors and smoke:** the store's door is right of its middle, and `VillagePosts::GetDoorTile` knows it, so its keeper stands there. Smoke leaves the farmhouse's own chimney; a lodge has none.
- **Cost:** existing worlds keep their land, but their village buildings move. What the player had there goes the way of anything under a building: fields are dropped, placed things come back to the backpack, and the farmer is put elsewhere. The menu shows the old, smaller plots until the next save.

### D134. A house to walk into, as a trial

- **What:** `CFG.Show.House 6` (up to 12) stands a plain house of boxes on free ground. The farmer walks in through the door; there is no loading and no separate room. `WalkInHouse` holds the rules, `AWalkInHouse` the actor. Nothing of it is saved. The villages still use the solid models of D133.
- **Seen from above,** the roof and the walls on the camera's side make way while the farmer is inside; the low part of each wall stays. They thin out over 0.35 s with `M_HouseFade` (`-run=HouseSetup`), and their shadows with them. Only the look changes: walls still block.
- **Over the shoulder** the room stays closed, and the camera comes closer and keeps within the walls (`CameraRigRules::IndoorArmLength`).
- **Lamp:** one on the table, on by the same clock as the lamp posts (`APlaceableVisuals::GetLampBrightness`). It casts shadows, so its light stays in and falls out of the windows; at night the walls that made way still keep it in. It falls off gently, not as real light does: the toon material shows lamplight in two steps, and real falloff left a bright ring in a dark room.
- **Butterflies and fireflies** start only where nothing stands within their reach, so they no longer fly through walls. This goes for every building.
- **Ground:** its tiles count as occupied while it stands, so no grass or flowers grow through the floor.

### D135. The village code takes a town

- **How:** `UVillageSubsystem::BuildPlan` can be given the `FTownPlan` of D110. `VillagePlan::FromTown` makes it the first village, so everything that knows villages (map, shops, villagers, events) works with it. The Villages pass makes the plan (D136).
- **Kinds:** `EVillageBuildingKind` has the town's kinds at its end, with the same values as `ETownBuildingKind`. Villages still place only their seven.
- **Ground:** streets, square, green, paths, gardens and fences lose their resources, and nothing grows back on them. Later villages keep off all of it. Fence and garden tiles are `Occupied`: people walk round them, and the player cannot till someone's garden.
- **Levels:** a villager works at a door on the building's own level, not the square's. The square and the seats stay on the square's level.
- **Fences** are drawn by `AVillage` as instances of the farm's fence models and cull at 60 m. They are not placeables, so nobody can pick them up and no save holds them.
- **Gardens** show rows of the season's crops, coming up through the season (`VillageGardens::Plant`). They are only a look: a pure rule over the day and the seed, drawn with the crops' own models.
- **The green** has one old oak in the middle. Its tile is `Occupied` too, and it is no resource, so nobody can fell it.
- **Without a model:** the inn, bakery, town hall, chapel, carpenter, weaver and clinic are boxes until their models are made. Market stalls, barns and henhouses use the farm's models.
- **Doors:** the layout gets a plot's place from `VillagePosts::GetDoorTile`, so the store's door, which is off its middle (D133), meets its path.

### D136. The town is on the map

- **Where:** in a world with regions, `UVillagePass` builds a town near the farm (`TownSite::Pick`, `TownLayout::Build`) and keeps the plan as `FTileGenerationContext::Town`. A pass of its own would be missing from generators that levels have saved. `bTown` turns it off.
- **Ground:** the pass paints streets and square as road without fertility, front paths and gardens as dirt.
- **Plan once:** `PublishTiles` hands the same plan to `UVillageSubsystem`. Made again from the finished map it would meet its own streets and come out different.
- **Other villages:** `TileVillageSites::FindVillages` gets the town's middle. It then picks no village near the farm, keeps the others `MinSpacing` away and places one fewer.
- **Roads:** the farm's road arrives at the town's `Entry`, the end of its main street. No new road crosses its buildings, gardens, fences or green.
- **No room, or no regions:** the old village near the farm, as before.
- **Saves:** `UVillageSubsystem::IsBuiltOn` counts fences and gardens like buildings, so nothing of an older farm comes back on one. The map version goes up.

### D137. Twenty-four people live in the town

- **Who:** `VillageSchedule::TownsfolkCount` people in a town, `VillagerCount` (six) in a village. `VillagePosts::GetVillagerCount` tells which. The first six are the same people with the same ties in both, so saved friendships and stories still fit.
- **Jobs:** one table, `VillageJobs`: name, workplace, place before it, shop or not, journal picture, colour and tastes. A save knows villagers by number, so new jobs go at the end.
- **Known count:** `UVillageSubsystem::BuildPlan` tells `UVillageLifeSubsystem::SetResidents`. It is not saved: it follows from the map.
- **Errands:** townspeople who mind no shop visit one at 11, 13 or 14 o'clock (`EVillageActivity::Visit`). The first six do not, so their days stay as they were.
- **The inn** stays open in the evening, with the innkeeper and the cook at work and up to `MaxInnGuests` guests.
- **Birthdays:** a village celebrates all together. In a town only friends and cousins come, or most evenings would be a party.
- **A tile each:** those who work or wait before one building take its tiles in order (`GetDoorPost`), and only tiles no other building or seat uses. A town has a third ring of seats around the well.
- **Stories and events** pick from everybody who lives there (`VillageStories::GetPeople` gets the count).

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

1. **Cliffs and slopes.** Replaced by the smooth terrain (D38), which rounds banks, slopes and type borders; the pieces below remain for `CFG.Terrain.Smooth 0`. First versions done (D12, D14): stretched walls per edge, corner-based slopes mixed in by noise. Missing: outer and inner corner meshes (D14 says what they must look like). Still to evaluate for the final look: Evaluate the dual grid: the visual grid is offset by half a tile and each visual tile reads its four corners (marching squares), which needs about six shapes instead of the current 8-neighbour piece set and handles both surface transitions and cliffs. The neighbour mask must also treat a same-type neighbour at another level as different.
2. **Ramps and reachability.** Done (D13, D14): slopes join much of the land, and the Ramps pass joins every remaining terrace to the rest of its island. Once roads exist, start the flood fill from the road instead of the largest area.
3. **Water and valleys.** First version done (D17): base level 2, lakes in basins at any height, rivers downhill one level below their banks. Each body of water is now level with its shore or one level below it (D31). Still to do: valleys and canyons as their own feature (carved below the base, not only around rivers). Bridges to repair are in (D91).
   - **Water look (Trello card "Stylised water"; steps 1 to 3 done, D30).** Flat and calm like the ground, with the character drawn on: outlines and slow motion, no realistic waves or reflections.
     1. **Bank distance per water tile.** Done (D30), kept at the tile's four corners rather than once per tile, so the field is smooth and has no seams, plus the tile's land neighbours for exact foam. While building a water chunk, find the distance to the nearest non-water tile (in tiles, capped at about 4; read past the chunk border from the grid) and hand it to the instance as per-instance custom data (`NumCustomDataFloats`). Water instances get their own components so other tiles carry no extra data. No change to `FTileData`.
     2. **`M_Water` material, opaque.** Two-tone colour with a hard step: shallow turquoise near banks, deep teal in the middle, from the bank distance. Opaque, not translucent, so the toon post-process (which reads the surface normal of opaque surfaces) bands and hazes it like everything else, and it stays cheap. Effects use world position, so they run across tile borders without repeating. `MI_Water` becomes an instance of it.
     3. **Foam outline.** A thin, slightly wobbly white line along every bank and cliff foot, from the bank distance plus world-space noise, slowly breathing over time. This is most of the look; steps 1 to 3 are the first deliverable.
     4. **Cartoon glints.** A few small hard-edged highlight shapes from panning noise, drifting slowly. Check how they read under the post-process; if the bands look wrong on water, mark water with custom stencil and give it its own banding in `M_PP_Toon`.
     5. **River flow.** The Lakes and Rivers pass already finds every tile's run-off direction and throws it away. Keep it for river tiles in a small direction map next to the grid (not in `FTileData`, only the visuals need it), pass it as two more custom-data floats, and pan faint streaks downstream. Lakes keep only the slow drift. Saves are unaffected: the map is regenerated from the seed.
     6. **Waterfalls (with bridges).** Where a river drops a level, a toon waterfall mesh with scrolling streaks and a foam ring at its foot, placed by the visual grid like slope pieces.
     - **Check:** the 1024 × 1024 test map in PIE at the game camera height: the banks read from above, no seams at tile or chunk borders, frame time within 0.5 ms of before.
4. **Roads and farm sites.** First version done (D19): distance fields, scored and spaced farm sites, an A* Roads pass joining the best sites and the map edge, a Farm Sites pass and a check over 12 seeds at 1024 x 1024, and the inspector's Farm sites section, where the farm is picked and where play then starts. Next: a site selection screen in the game itself (the same data, shown to the player before the first day), bridges so roads can cross rivers, wider roads (they are one tile wide now; main roads two to three tiles, small paths one), roads that also join villages and points of interest once those exist, and smoother road curves.
5. **Villages and points of interest (first version, D48).** Villagers walk since D68. They have names and things to say since D69, remember and pass on what the farmer does since D70, and have stories since D71. There are six of them since D72. Still to come: real models, the other shops, more stories. The plan was: villages placed by generation like farm sites (scored places near roads and water, spaced apart), with buildings, shops and shopkeepers (NPCs with a home, a shop and opening hours). Roads join the villages and the farm. Buildings and NPCs are sparse objects keyed by tile, like crops, never inside `FTileData`.
6. **Gameplay edits.** Tilling, watering, planting, growth and harvest are in (`TileFarming`, `UCropSubsystem`, `UDayCycleSubsystem`, right mouse, D18). The farmer's inventory, tools, energy and the radial tool wheel are in (D21). The tile wheel with tile and crop info is in (D22). Money, the shipping bin, the seed stall and the bed are in (D23). Next: crop assets with real art and icons, more crops in the stall, then building. All through `UTileWorldSubsystem::MutateTile` with `ETileMutationSource::Gameplay`. Keep crops, buildings and items out of `FTileData`: they are sparse objects keyed by tile coordinate in their own systems, which listen to tile changes.
7. **Saving.** First version done (D20): the generated map's hash plus the tiles that differ from it, crops, day and player, autosaved every morning and loaded when play starts. The farmer's inventory, energy and tool are saved too (D21). Next: the chosen farm site in the save once it exists at runtime, several slots in a menu, and a migration for saves when generation changes (re-apply tiles whose generated value did not change).
8. **Scale.** The target is a big world with high mountains: larger maps, higher per-biome `MaxLevel` for mountains, tuned with the terrain report at the real map size once generation is complete.
   - **Measured at 1024 x 1024** (seed 5, standalone game, Ryzen 5 3600, 2026-11-27; the log now prints `Pass times` and the visual grid's `Drew ...` line):
     - Generation passes: 2.7 s in all (Terraces 0.51, Elevation 0.33, Roads 0.33, Biomes 0.26, Water 0.25, the rest under 0.25 each).
     - Visuals: 19.1 s to build 256 chunks, 7,579 HISM components, 1.32 million instances; every level open and every Play waits 22.5 s.
     - Navmesh: 59 s to build after the level opens in the editor.
     - Running: 15.4 ms per frame (about 65 fps), bound by the render thread (15.4 ms; game thread 2.4 ms, GPU 10.4 ms), about 4,300 draw calls and 550,000 primitives a frame.
     - Memory: 11.3 GB for the game process. Most likely the per-instance collision bodies of 1.3 million instances (every tile, cliff and slope piece blocks), plus the HISM trees.
   - **Chunk streaming (done):** `ATileVisualGrid` draws only the chunks within `StreamRadius` (8,000 units) of a focus: the player's pawn in a game (the PlayerStart before it spawns), the level viewport's camera in the editor (pushed every frame by `UTileStreamingEditorSubsystem`, since the runtime module cannot ask the editor). Everything in range is built when the map is generated; after that missing chunks are built nearest first within `BuildBudgetMs` (4 ms) per frame, and chunks beyond `StreamRadius * UnloadMargin` (1.3) are dropped. The chunk under the focus and its neighbours are always built at once, so a teleport or a loaded save never leaves the player without ground. Streaming runs on the core ticker, because actors in an editor world do not tick. `bStreamChunks` off draws the whole map as before. Chunks are 32 tiles (were 64), about 20 ms each to build. Since collision and navmesh geometry exist only where chunks are drawn, this also covers most of (2) and (3).
   - **After streaming** (same seed): map load 3.2 s instead of 22.6 s, PIE start 2.9 s instead of 23.2 s, no whole-map navmesh build, 10.5 ms per frame instead of 15.4, about 470 draw calls instead of 4,300, 3.6 GB for the game process instead of 11.3 GB (5 GB for the editor instead of 13).
   - **Smooth streaming at 2048 x 2048 (done, 2026-12-17, not yet judged in play):** generation runs on a worker behind the loading screen, and the map is published and drawn in steps there. While streaming, each chunk's mesh is computed on a worker from a copy of its tiles (`TileChunkMesh`); the game thread only makes the component, its collision and the water blockers. The worst hitch was not the chunks but the decoration: `FDecorationPointsElement` blurred the terrain again for every blade, about 50 ms a cell. It now works out the heights strip by strip (`TileTerrain::FSurfacePatch`) and stops when PCG's time for the frame is up.
     - Publishing the map: about 580 ms in one frame before. Now about 200 ms over 7 to 10 frames, or with regions on about 800 ms over 17 to 18 frames (it draws 31 chunks there instead of 8); the longest drawing step is 50 to 56 ms either way.
     - A 720 m glide at 12 m/s for 60 s, off screen. Regions off, old code (5 runs after the warm-up) and now (2 runs): p99 44 to 49 ms and 21 to 24 ms, longest frame 77 to 125 ms and 40 to 46 ms, frames over 33 ms 140 to 175 and 2 to 5, over 50 ms 24 to 41 and 0. Regions on, old code (1 run) and now (2 runs): p99 77 ms and 18 to 19 ms, longest 118 ms and 30 to 34 ms, over 33 ms 151 and 0 to 1, over 50 ms 98 and 0. The median did not change (12 to 14 ms). On 2026-12-19, after the regions work below, regions on (2 runs): p99 12 to 17 ms, longest 26 ms, nothing over 33 ms.
     - Not smooth yet: frames of 70 to 120 ms behind the loading screen, up to about 145 ms just after the map appears with regions on (art still loading), and two frames of about 100 ms roughly a minute after loading with regions on. The old code has the last two as well; their cause is not known.
     - Regions on: the Regions and Terrain passes run their rows on several cores (`ParallelFor`; each tile reads only the seed and its own region, so the map is the same). Regions went from 0.43 s to about 0.1 s and Terrain from 1.7 s to about 0.4 s. The first chunks cook their collision on a worker, and the loading screen waits for it.
     - Faster passes (2026-12-19): passes that decide each tile by itself run on several cores through `ParallelTiles` (results come out in tile order; with `OnChange` set they run on one core). `ClampLevelsWithWater` starts only from tiles that break a rule, `MergeSmallAreas` keeps one flat list, and `ComputeDistanceField` sweeps rows instead of flooding. The specs compare these with slow, simple versions on random maps, and the maps are the same tile for tile. Generation at this size with regions on went from about 16 s to 10 to 11 s. Water and Terraces are now about half of it. What limits the frame rate now is the GPU (RTX 2060 SUPER at 1280 x 720).
     - `CFG.Stream.Watch` and `CFG.Stream.Run` measure this again.
   - **Still to do:** navigation invokers if NPCs need paths beyond the drawn area; tune the render settings for the GPU. Measured 2026-12-19, regions on, one 60 s run each (medians, baseline 11.9 ms): TSR history at 100% 9.8, Lumen GI off 8.7, VSM off 10.4, ray tracing off 10.2, screen 90% 9.7, a mix (screen 90%, TSR history 100%, no Lumen reflections, VSM bias 0) 9.0, everything low 4.4. Lumen reflections off changes nothing. Chosen the same day (user): ray tracing off at runtime (`r.RayTracing.Enable=0`), TSR history at 100% and the sun's shadow bias at 0 (`Config/DefaultScalability.ini`, Epic level). Two runs each, alternating: median 11.3 and 12.0 ms against 12.3 and 13.7 ms, memory 3.9-4.1 GB against 4.7 GB; p99 is the same (about 18 ms), so this buys frame rate, not fewer hitches.
9. **Rendering decision.** Done (D38): the ground and water are one smooth procedural mesh per chunk; props stay instanced. Next: a lower `LevelHeight` or more wobble if the land still reads blocky, and bigger mountains.
10. **Sky and weather (no third-party plugins).** Step 1 done (D24): calendar, seasons, sun and moon, `MPC_Sky`, colour curves, the toon material following the day. Step 2 done (D25): the stylised sky dome replaces the sky atmosphere. Step 3 done (D26): clouds on the dome and cloud shadows in the toon material. Optional later: a few low-poly toon cloud meshes near the horizon. Step 4 done (D27): weather from seed and day, a forecast, rain watering farmland when it starts, the sky's clouds and wind following it. Step 5 done (D28): overcast light, rain, splashes, wet ground and lightning. Step 6 done (D29): the weather in the HUD, the morning summary and the bed's forecast. Step 7 done (D36): wind with gusts, local puffs from the farmer and sway in `M_ToonProp`; the cloud drift no longer jumps when the wind changes. Step 8 done (D37): puddles on roads, dirt and farmland that fill in the rain and dry the day after. Later: snow with the Seasons card, storm damage, wind on particles and smoke, crops swaying once they have real meshes.
11. **Filling the world (steps 1 to 4 done, D32, D33, D35).** Trees, rocks, bushes and forage are gameplay resources placed by a Resources generation pass and kept in a tile-keyed `UResourceSubsystem` (saved as differences, like crops); grass, flowers, reeds and pebbles are decoration. Runtime PCG draws both around the player from tile attributes. Next: interaction (chop, mine, pick), real assets, tuning. Plan: [WorldFilling.md](WorldFilling.md). Assets come from the Hunyuan3D pipeline ([AssetPipeline.md](AssetPipeline.md)); its licence excludes the EU, UK and South Korea, so its models are placeholders until that is cleared.

---

## 9. Open questions

- Target map size? It decides when background generation and streaming become necessary.
- Cliffs from modular art (the Fab environment pack, if it has rock pieces) or generated geometry?
- Should the player's farm site be flattened to one level when chosen, or must the generator guarantee flat areas? For now the generator changes no land for sites; the farm site check shows every seed has plenty of flat sites (D19).
- Does water ever change at runtime (irrigation, digging ponds)? That affects whether water stays a tile type or becomes its own layer.

### D84. A stream that steps down runs over the ground

This is a change of its own: it touches every world, with or without regions.

**Problem:** on a slope a river showed as separate flat rectangles. The water quads between two levels were left out, and the ground of the next tile up rose over much of each flat sheet.

**Decision:** `TileTerrain::WaterSurfaceAt`, shared by the near and the far mesh. The surface is the ground's own terracing (`Softness`, `BankRoundness`, the edge wobble) worked out over the water tiles' heights alone, less `WaterSurfaceDrop`; so it runs a bed's depth above the bed down every step, a stream keeps its width, and water all on one level lies exactly flat. `M_Water` gets the real depth. On a run of steps (water tiles with water both higher and lower beside them) the ground's treads pinched a narrow channel at every step, so there the sheet also lies over the ground well inside the water's blurred outline, never above the water further up. Far vertices with no water near stay under lower ground, so a coarse cell does not spread water over a slope. Two levels are joined only in cells on or against a water tile. River paths step only along the four sides, so no diagonal join is made. Tiles, the map and saves are untouched; water blockers are not changed.

**Rejected:** raising the sheet just over the ground under a cap near higher water. It showed as one inverted triangle per step.

**Limits:** down a one-tile channel between high banks the banks lift the bed above the water at the foot of a single tall drop (the specs for that case use two tiles).

**State:** built; `ChillFarmGame.WorldGeneration.Terrain` passes; seen on seed 1.

### D85. Each region draws its own rocks in place of the limestone

**Problem:** the limestone meshes are boxy and pale in every region. Four rounded rocks were already in the project, unused.

**Decision:** looks only, in the world fill. `FRegionSettings` lists the meshes it replaces (`ReplacedRocks`, the limestone) and the rocks it draws (`Rocks`: mesh, optional material, weight away from water and within 3 tiles of it, above the snow line only). Meadow: mostly moss, some granite. Mountains: granite; the snow-capped erratic only at or above the snow line. By water: mostly the river boulder. Badlands: river and granite in red, no moss or snow. Autumn: moss and granite in muted tones. `RegionLooks::Rock` draws from the resource's seed, so a loaded farm looks the same. Scale matches the footprint of the limestone variant it replaces, 0.85 to 1.15 of it, and the rock is sunk to the lowest ground under it. Tiles, the resource map, mining, drops and saves are unchanged. The limestone meshes and `DA_Resource_Rock` stay. `World/Rocks` is in `DirectoriesToAlwaysCook`, since only code names the rounded meshes.

### D86. Every game world has regions

**Problem:** regions were an option, off by default, so a normal game never showed them. They are now the game: worlds are meant to be vast and varied.

**Decision:** generation uses regions everywhere, packaged builds included, with nothing to set. `CFG.World.Regions 0` remains outside shipping as a development tool for specs and comparisons. `WorldVersion` is 6: an existing seed gives another map, so an older farm is migrated as in D44 and its save kept in `<Slot>_Gen<version>_<hash>`.

**An older farm keeps its home.** Regions also move the farm: the Farm Sites pass picks a site in a region that prefers farms. A farm saved before `RegionalFarmVersion` (6) has its house by the level's picked site or PlayerStart, with its fields round it, so moving home would leave them about 1,200 tiles apart. Continuing such a save therefore generates the map with the home where it was (`FFarmHome`): the generator asks the save before the passes run, because roads, villages and resources are laid out round the home. The home and the fields the farm had then are stored in the save and carried into every later one, so later loads give the same map. Roads go round those fields (they cost 100 times as much, are never widened into and no road starts on one), and no village building stands on them. A new game, a farm made on a regional site and a save that would be refused are not affected. The menu still shows the land as the old save captured it until the first save on the new map.
