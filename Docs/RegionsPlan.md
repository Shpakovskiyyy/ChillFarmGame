# Plan: large regions (meadow valley and pine mountains)

Status 2026-12-16: meadow valley and pine mountains are built, on a 2048 x 2048 map (regions off by default,
not yet accepted in the editor). Badlands and Autumn Hills are planned below.

## Goal

Two places, each a few hundred metres across, that look and play differently and blend into each
other: a gentle meadow valley with the farm and a river, and pine mountains with tall ledges and a lake.
Concepts: `Art/Generated/T-037/`.

## Why the current generator cannot do it

A tile's biome comes from height and moisture noise whose features are tens of metres wide
(`NoiseScale` 0.025 by default). That gives patches, not places. Elevation is also capped at 4 levels
of 1 m by default.

## Design

**Regions come first.** A new step lays out large warped cells (300 to 600 m), gives each a region
and stores per tile how much each region counts there. Borders blend over 50 to 150 m. The terrain
noise reads these weights, so height, water, biomes and elevation all change together, and rivers can
start in the mountains and run into the meadow.

**A region is a data asset:** which biomes it may contain, how high and how rough the land is, its
water level, and its plant densities. Adding a third location later is mostly a new asset.

**The weights exist only during generation.** `FTileData` and the save format do not change.

**Off by default until ready.** With no regions assigned the map is exactly today's map, so current
specs and numbers still hold. Turning regions on changes the map, so old saves will not load on it.

## Steps

| # | Step | You can see | Who |
|---|---|---|---|
| 1 | Test tall cliffs in a small area: camera, see-through, walking up | Whether 10 to 12 m ledges play well | Claude |
| 2 | Region layout and blend rules, with specs | A top-down map image of the regions | Qwen (rules), Claude (wiring) |
| 3 | Height per region: flat meadow, stepped mountains, switchback ramps, farm and start in the meadow | A walkable two-region world, still plain | Claude or Codex |
| 4 | Look: ground colour blending, layered rock cliffs, pines, broadleaf trees, grass | Something close to the concepts in shape and colour | Claude, Tripo, Blender |
| 5 | Waterfalls and landmarks | Places worth walking to | later |
| 6 | 2048 x 2048, navigation built around the farmer only | All six locations fit | later |

Step 1 comes first because its result decides how high step 3 may go.

## Risks

- **Ramps** climb one level at a time and every area must stay reachable. Tall mountains need chains
  of ramps or long slopes.
- **Camera:** tall cliffs can hide the farmer. See-through exists but has not been tried on them.
- **Looks:** the concepts have painted detail that flat shading will not reproduce.
- **Tripo** costs credits. The plant list gets your approval before anything is generated.

## Next: Red Badlands and Autumn Hills

Concepts: `Art/Generated/T-037/sheets/locations.png`.

### Layout on the 2048 map

```
   +------------------+------------------+
   |  meadow (farm)   |                  |
   |                  |  pine mountains  |
   +------------------+  (rivers start)  |
   |  autumn hills    |                  |
   |  (streams)       +------------------+
   +------------------+   red badlands   |
   |        autumn    |   (dry)          |
   +------------------+------------------+
```

Autumn hills sit between meadow and mountains along one side. The badlands lie beyond the mountains'
other end, the longest walk from the farm. Borders stay warped and blended; exact shapes come from the seed.

### What is in the way

- The code knows two regions only: `FRegionSettings Meadow, Mountains`, one `MountainWeight` per tile and
  one divide per row. Adding a region is not yet "a new asset".
- The renderer treats any ground above level 3 as mountain rock (`TileTerrain.cpp`, `FarTerrain.cpp`), and
  the tree line (29) and snow line (48) are global. A badlands mesa would come out grey with snow on it.

### Steps

| # | Step | You can see | Who |
|---|---|---|---|
| A | Any number of regions: per tile the two strongest region ids and a blend value; four-region layout | A top-down map of the four regions; inside meadow and mountains little changes | Astra |
| B | Colour, rock, tree line and snow come from the region, near and far terrain | Mountains as now; two new areas in flat placeholder colours | Astra |
| C | Autumn shape and look: low rocky hills, small streams, orange and yellow foliage colours | Autumn hills with today's trees recoloured | Astra, Claude |
| D | Badlands shape and look: mesas, canyons, dry riverbeds, banded red rock (`Desert` biome) | Walkable canyons and mesas | Astra, Claude |
| E | New plants: maples, birches, cacti, dry shrubs | Regions close to the concepts | Claude, Tripo (list approved first) |

Later, not in this round: waterfalls, stepping stones, balancing rocks.

### Rules every step keeps

- Regions off gives the same map as today.
- The whole map stays one walkable area; the farm and start stay in the meadow; rivers stay connected.
- No change to `FTileData` or the save format; the region map is rebuilt from the seed.
- Summit counts on seeds 1, 2 and 5 are measured again after step A, since the layout moves.

