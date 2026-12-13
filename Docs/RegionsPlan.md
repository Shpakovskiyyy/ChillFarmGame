# Plan: large regions (meadow valley and pine mountains)

Status: proposal, 2026-12-12. Nothing is built.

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
