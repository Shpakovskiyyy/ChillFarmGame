# The town near the farm: land, models and wiring

Written 2026-12-24. Track A of the towns plan. The layout and site rules are written and tested (D110 to D112 in
`Architecture.md`); **nothing is wired into the game yet**.

## Land, measured

`ChillFarmGame.Reports.TownLand`: 2048 x 2048, regions on, seeds 1 to 8, centres 48 to 144 tiles from the farm that can
be walked to. A **lot** is 6 x 6 tiles (a building with its yard and share of the lane). The numbers are lots packed
side by side in a disk, at the best centre, with the farm kept free. Measured on the region code of `development` at
6500e2d; `t069-regions-look` reshapes autumn and badlands and has not been measured.

| Seed | Radius 40: one height | own height | levelled | Radius 56: one height | own height | levelled | Today's centre, r56, one height |
|---|---|---|---|---|---|---|---|
| 1 | 98 | 105 | 122 | 168 | 199 | 241 | 23 |
| 2 | 89 | 94 | 119 | 143 | 174 | 237 | 50 |
| 3 | 90 | 100 | 122 | 148 | 184 | 236 | 39 |
| 4 | 99 | 100 | 123 | 159 | 197 | 239 | 0 |
| 5 | 65 | 89 | 120 | 90 | 158 | 236 | 30 |
| 6 | 91 | 100 | 119 | 138 | 183 | 238 | 0 |
| 7 | 82 | 100 | 122 | 140 | 182 | 239 | 27 |
| 8 | 88 | 95 | 119 | 160 | 178 | 238 | 53 |

- **The room is there.** The farm is in the meadow, whose ground near it is mostly two levels one step apart. Keeping
  every good farm site free as well (as villages do today) costs at most 10 lots.
- **The centre matters more than the rule.** Today's home village centre is picked by road, water and fertility, not by
  room, and has 0 to 53 lots on one level. A town needs its own site rule (D111).
- **With one height** the room is only at some places: at radius 40, seed 5 has 34 centres with 60 lots. With a height
  per plot it has 1236, so the town can stand near the farm on every seed.
- **Choice: a height per plot, no levelling** (D112).

## Pictures

`ChillFarmGame.Reports.TownPictures` draws the town on seeds 1 to 8 as `Saved/Reports/Town_Seed*.png`, on maps without
the village roads (the town comes before them), then lays the farm's road to the main street. On all eight: 48 of 48
buildings, every door walkable from the farm with a street or the square in front of it, a green, two or three levels
built on, 78 to 88 tiles from the farm. Asked for 40 or 60 on the same sites, it builds 40 or 60 on all eight. Site
and layout together take under half a second. They are top-down drawings, not the game: how the town reads from the
ground has not been seen. Where a main road already crosses the site (seed 4), the town grows along both sides of it.

## Building models

Sizes from the meshes in `Content/ChillFarmGame/World/Structures`, in tiles (1 tile = 1 m). Footprints in `TownLayout`
follow them; a roof may hang over by under a quarter tile. Today's village footprints are smaller than the meshes:
house 3 x 3, shops 3 x 3, well and noticeboard 1 x 1.

| Town kind | Mesh | Mesh size (w x d x h) | Town footprint | Verdict |
|---|---|---|---|---|
| House (house size) | `SM_Farmhouse` | 4.0 x 4.4 x 4.5 | 4 x 4 | usable |
| House (cottage size) | `SM_ForestryShed` | 2.4 x 2.4 x 2.5 | 3 x 3 | usable as a small cottage |
| House (lodge size) | `SM_LodgeStilt` | 4.7 x 4.6 x 5.0 | 5 x 5 | usable |
| General store | `SM_GeneralStore` | 4.9 x 4.5 x 5.0 | 5 x 4 | usable |
| Smithy | `SM_Smithy` | 2.6 x 2.5 x 3.0 | 3 x 3 | usable |
| Seed stall | `SM_SeedStall` | 2.3 x 1.8 x 2.6 | 2 x 2 | usable |
| Market stall | `SM_SeedStall` | | 2 x 2 | the same mesh; a second colour would help |
| Barn | `SM_Barn` | 4.2 x 3.8 x 5.0 | 4 x 4 | usable |
| Henhouse | `SM_Henhouse` | 2.0 x 2.0 x 2.0 | 2 x 2 | usable |
| Well | `SM_VillageWell` | 2.1 x 1.6 x 2.5 | 2 x 2 | usable |
| Noticeboard | `SM_Noticeboard` | 1.9 x 1.0 x 1.8 | 2 x 1 | usable |
| Feed store | `SM_FeedStore` is the farm's grain hopper (1.3 m), not a building | | 3 x 3 | **stand-in** |
| Inn | none | | 5 x 4 | **stand-in** |
| Town hall | none | | 5 x 5 | **stand-in** |
| Chapel | none | | 4 x 6 | **stand-in** |
| Bakery, carpenter, weaver, clinic | none | | 3 x 3 | **stand-in** |
| Fences, garden walls | the game's own fence shapes; `SM_StoneWall` is 1.5 m long | | 1 x 1 | usable (fence shapes) |

Not used: `SM_AlpineHut` (snow on the roof: for a mountain village), `SM_BarnStilt` (6 x 10), `SM_HenhouseStilt`,
`SM_Watchtower` (a 6 x 6 ruin: a landmark, not a town building). The meshes' front is -Y in Blender and +Y in Unreal
by the game's model convention (`Farming/FarmModels.h` on `development`), so a building's yaw is the yaw of its facing
less 90 degrees. Not yet seen in a picture.

Stand-ins are boxes like today's (`VillageBoxes`). New models need a concept the user approves first.

**Open: size by the door.** The farmhouse's and lodge's doors are only about 1.1 m as modelled. The work on
`claude/village-houses` (not committed when this was written) scales the village's models up to their doors, on square
plots: house 6 x 6, general store 5 x 5, smithy 4 x 4, stall 2 x 2, well and noticeboard 1 x 1. The town above uses
the models' own sizes. That work also puts the general store's door right of the middle, to meet the model's
(`VillagePosts::GetDoorTile`): when wiring, take a store's door from that function. If the larger village sizes are
accepted, the town's footprints should follow, and the reports should be run again: the lots were measured for the
smaller sizes.

## Wiring plan

Not done. `field-batch` landed on `development` (c19d124) after this branch started. The village half that today's
villages need too (footprints that fit the meshes, drawing them, the station's width) is being done on
`claude/village-houses`: check what it changed before doing the rows below. `field-batch` also clears trees round
village buildings (`VillageGround::GetClearing`); the town needs the same.

### Generation

1. **A new `Town` pass** between Farm Sites and Village Roads. It calls `TownSite::Pick` and `TownLayout::Build` with
   the farm's plot, `GetReservedTiles()` as kept ground, and keeps the `FTownPlan` in `FTileGenerationContext`.
   It paints the ground: streets and square to `Road`, front paths and gardens to `Dirt`. Resources then keep off the
   streets by the rules they have.
2. **The plan is made once.** `PublishTiles` hands it to `UVillageSubsystem`. Laying it out again from the finished map
   would see its own streets and the `Occupied` flags and give another town.
3. **`TileVillageSites::FindVillages`** takes the town's centre: no home village of its own, the others keep
   `MinSpacing` from the town, and there is one fewer of them.
4. **`UVillageRoadPass`** takes the town's `Entry` as the first target instead of a village centre, and closes the town's
   building, garden, fence and green tiles to roads. In the pictures the farm's road alone lands on none of them; a
   road to another village has not been tried.
5. **No town** (no site, or an empty plan): the old home village, unchanged.
6. **`WorldGenerationVersion`** goes to 5, in the same commit as the regions change, so a farm is restarted once.

### The village code

| Function | Change |
|---|---|
| `EVillageBuildingKind`, `VillageLayout`'s `KindTable` | New kinds added at the end; `SizeOf` reads the table by index, so every kind needs a row. |
| `VillagePlan::Plan` | Takes the town as the first village instead of calling `VillageLayout::Build` for it. |
| `VillageBoxes::Place` | Assumes square footprints: `HalfSize` must be depth x width before the yaw, or a 5 x 4 store facing east is turned wrong. `HeightOf` for the new kinds. |
| `VillageBoxes` / `AVillage::Build` | Draws the meshes: one instanced component per kind, yaw from the facing plus the mesh's own front. |
| `AVillage::SpawnStation` | Scales by `Size.X`; use the footprint's width across the front. |
| `UVillageSubsystem::BuildPlan` | Also marks fence tiles `Occupied`, and clears resources from streets, square, green, gardens and yards. |
| `VillageGround::GetDoorways` | Unchanged: the door tile is where `VillagePosts::GetDoorTile` puts it. |
| `VillagePosts` (track C) | `IsStandable` requires the centre tile's height: with plots on two levels it must take the tile's own. `SquareOrder` and the seat rings assume a 1 x 1 well on the centre. |
| `VillageWalk::FindRoute` | `SearchMargin` 48 may be short for a detour round a terrace in a town this wide; check. |
| `FVillagePlan.Centre` | The square's middle (`FTownPlan.Centre`); the well stands beside it. |

The other places stay villages with `VillageLayout` as it is.

### Fences

`PlaceableShapes`/`FenceShape` give the joining shapes. Town fences should be drawn by the village, not stored as the
player's placeables, or they could be picked up and would be saved.

### Beyond the 80 m of drawn ground

Village actors are not streamed, so buildings stay drawn at any distance; past `StreamRadius` they stand on the far
terrain, which samples every 8 tiles on a 2048 map. A town on two levels may show buildings up to a level (1 m) above or
under that ground. Plan: buildings always drawn (they are the landmark; the meshes have three LODs); fences, gardens
and yard props culled at about 60 m; look at it in game, and if buildings float, sample the far patches under the town
every tile. Villagers far from the farmer are track C's.

### Old saves

A save from before the town gets the new map by D44: the same seed, so the same land, plus streets and buildings.
Fields under a street or building are dropped and crops come back as seeds; placed things there come back as items; a
saved place inside a building is moved by `FindPlayerPlace`. The home village moves to the town, and friendships and
stories carry over by villager number. Menu-farm snapshots store building kinds as numbers, so new kinds go at the end
of the enum.
