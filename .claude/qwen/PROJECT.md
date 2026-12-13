# The project

ChillFarmGame is a cozy farming game, "Stardew Valley in 3D", on Unreal Engine 5.8, made by one developer. The world is
procedural from a seed and made of tiles. Cozy matters: mistakes are forgiving, nothing punishes the player harshly,
changes are gentle and readable.

## Where things live (`Source/ChillFarmGame/`)
| Folder | What is there |
|---|---|
| `WorldGeneration/` | tile data and grid, `UTileWorldSubsystem`, generation passes, terrain, water |
| `Farming/` | `TileFarming` rules, day cycle, weather, shipping, calendar, farmland reverting and weeds |
| `Crops/` | `UCropType` data asset, `CropGrowth` and `CropRipeness` rules, seasons per crop type, `UCropSubsystem`, crop visuals |
| `Farmer/` | inventory, tools, stations (bin, seed stall, bed), `UFarmerComponent` |
| `Persistent/` | save game, `UFarmSaveSubsystem`, game mode |
| `Resources/` | trees, rocks, forage |
| `Player/`, `UI/` | character, controller, camera, HUD, radial wheel |
| `Sky/`, `WorldFill/` | sky and wind, PCG decoration |
| `Tests/` | one spec per system, helpers in `TileTestUtils.h` |

`Source/ChillFarmGameEditor/` holds editor-only tools and setup commandlets. A game build must not depend on it.

## How the world works
- `FTileData` is a small plain value per tile: Type, Biome, Height, Slope, Fertility, Moisture, Flags. Do not add
  per-object state to it.
- `UTileWorldSubsystem` owns the live map and is the only way to change it: `MutateTile` / `MutateTiles` with an
  `FTileMutation` and an `FTileChangeContext` (Source, Step, Instigator). Others react to its delegates
  (`OnTileChanged`, `OnTilesChanged`, `OnWorldCleared`, `OnWorldRebuilt`).
- Things that stand on tiles (crops, resources, neglect counts) live in their own subsystem in a
  `TMap<FIntPoint, ...>`, next to the map. They drop their entries when the world is cleared or rebuilt.
- The night is one ordered step in `UDayCycleSubsystem::StartNextDay`: crops grow, neglected farmland reverts, the
  land dries, `OnNight` (shipping payout, energy), the day number rises, `OnDayStarted` (autosave, rain).
- A save holds only what differs from the generated map (changed tiles, crops, day, player, farmer, bin). The map is
  regenerated from the seed. New save fields must leave older saves loadable.
- Weather is a function of the seed and the day, so it is not saved.

## The pattern for a new system
1. Rules as free functions in a namespace: they take data and return a result, and never touch the world.
2. A world subsystem that holds the state and applies the rules, with a public `Bind(...)` that takes its
   dependencies, so a spec can wire it with `NewObject` and no level. `Initialize` calls the same `Bind`.
3. A spec under `ChillFarmGame.<Area>.<Name>`.
4. Tunable numbers as console variables `CFG.<Area>.<Name>` or on a data asset, not buried in code.

## When a task is vague or large
- Find the closest thing the game already does and do it the same way.
- Do the smallest version that meets the examples. List what you left out in `NOTES.md`.
- A design choice that changes what the player experiences is the developer's: put it in the plan's open questions
  with your suggestion. Do not decide it silently.
- `Docs/Architecture.md` explains why things are as they are (numbered decisions D1, D2, ...). It is long: `search` it
  for the class or topic instead of reading it all.
