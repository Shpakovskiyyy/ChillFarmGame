# The town near the farm: land, models and wiring

Written 2026-12-24. Track A of the towns plan. The layout and site rules are written and tested (D110 to D112 in
`Architecture.md`); **nothing is wired into the game yet**.

## Land, measured

`ChillFarmGame.Reports.TownLand`: 2048 x 2048, regions on, seeds 1 to 8, centres 48 to 144 tiles from the farm that can
be walked to. A **lot** is 8 x 8 tiles (a 6 x 6 house with its yard and share of the lane). The numbers are lots packed
side by side in a disk, at the best centre, with the farm kept free. Measured on the region code of `development` at
6500e2d; `t069-regions-look` reshapes autumn and badlands and has not been measured.

| Seed | Radius 48: one height | own height | levelled | Radius 64: one height | own height | levelled | Today's centre, r64, one height |
|---|---|---|---|---|---|---|---|
| 1 | 72 | 75 | 96 | 110 | 133 | 176 | 8 |
| 2 | 56 | 65 | 96 | 95 | 112 | 170 | 28 |
| 3 | 62 | 73 | 96 | 95 | 114 | 173 | 25 |
| 4 | 63 | 73 | 96 | 101 | 131 | 174 | 0 |
| 5 | 42 | 57 | 95 | 53 | 103 | 165 | 13 |
| 6 | 55 | 67 | 96 | 84 | 123 | 171 | 0 |
| 7 | 58 | 71 | 96 | 92 | 117 | 171 | 14 |
| 8 | 66 | 69 | 95 | 101 | 116 | 171 | 64 |

- **The room is there** within 64 tiles: at least twice the lots a town of 48 needs. The farm is in the meadow, whose
  ground near it is mostly two levels one step apart. Keeping every good farm site free as well (as villages do today)
  costs at most 11 lots.
- **The centre matters more than the rule.** Today's home village centre is picked by road, water and fertility, not by
  room, and has 0 to 64 lots on one level. A town needs its own site rule (D111).
- **With one height** the room is only at some places: at radius 64, seed 5 has 42 centres with 48 lots. With a height
  per plot it has 1736, so the town can stand near the farm on every seed.
- **Choice: a height per plot, no levelling** (D112).
- **Room is not frontage.** The lots are packed with no streets in mind. A town fills fewer of them, which is why the
  reports also build one.

## Pictures

`ChillFarmGame.Reports.TownPictures` draws the town on seeds 1 to 8 as `Saved/Reports/Town_Seed*.png`, on maps without
the village roads (the town comes before them), then lays the farm's road to the main street. On all eight: 48 of 48
buildings, every door walkable from the farm with a street or the square in front of it, a green, two levels built on,
86 to 93 tiles from the farm. Asked for 40, all eight build 40. Asked for 60, five build 60 and the others 45, 52 and
55; seed 7 builds fewer for 60 asked (45) than for 48 (48), which is not understood. Site and layout together take under a second. They are top-down drawings, not the game: how the town reads from the
ground has not been seen. Where a main road already crosses the site (seeds 2, 4 and 6), it runs through the town; on
seed 2 along the edge of the square.

## Building models

Sizes from the meshes in `Content/ChillFarmGame/World/Structures`, in tiles (1 tile = 1 m). Today's village footprints
are smaller than the meshes: house 3 x 3, shops 3 x 3, well and noticeboard 1 x 1. **The town's plots are bigger than
the meshes**: the user wants houses that can be visited (2026-12-24): each model is to be scaled up to its plot.

| Town kind | Mesh | Mesh size as modelled (w x d x h) | Town plot | Verdict |
|---|---|---|---|---|
| House | `SM_Farmhouse` | 4.0 x 4.4 x 4.5 | 6 x 6 | usable, scaled up |
| House (lodge) | `SM_LodgeStilt` | 4.7 x 4.6 x 5.0 | 7 x 7 | usable, scaled up |
| General store | `SM_GeneralStore` | 4.9 x 4.5 x 5.0 | 5 x 5 | usable |
| Smithy | `SM_Smithy` | 2.6 x 2.5 x 3.0 | 4 x 4 | usable |
| Seed stall | `SM_SeedStall` | 2.3 x 1.8 x 2.6 | 2 x 2 | usable |
| Market stall | `SM_SeedStall` | | 2 x 2 | the same mesh; a second colour would help |
| Barn | `SM_Barn` | 4.2 x 3.8 x 5.0 | 4 x 4 | usable |
| Henhouse | `SM_Henhouse` | 2.0 x 2.0 x 2.0 | 2 x 2 | usable |
| Well | `SM_VillageWell` | 2.1 x 1.6 x 2.5 | 2 x 2 | usable |
| Noticeboard | `SM_Noticeboard` | 1.9 x 1.0 x 1.8 | 2 x 1 | usable |
| Feed store | `SM_Barn` (`SM_FeedStore` is the farm's grain hopper, not a building) | | 4 x 4 | usable, as the village-houses work does |
| Inn | none | | 7 x 6 | **stand-in** |
| Town hall | none | | 7 x 7 | **stand-in** |
| Chapel | none | | 6 x 8 | **stand-in** |
| Bakery, carpenter, weaver, clinic | none | | 5 x 5 | **stand-in** |
| Fences, garden walls | the game's own fence shapes; `SM_StoneWall` is 1.5 m long | | 1 x 1 | usable (fence shapes) |

Not used: `SM_ForestryShed` (its opening is barred, so it cannot be a home), `SM_AlpineHut` (snow on the roof: for a mountain village), `SM_BarnStilt` (6 x 10), `SM_HenhouseStilt`,
`SM_Watchtower` (a 6 x 6 ruin: a landmark, not a town building). The meshes' front is -Y in Blender and +Y in Unreal
by the game's model convention (`Farming/FarmModels.h` on `development`), so a building's yaw is the yaw of its facing
less 90 degrees. Not yet seen in a picture.

Stand-ins are boxes like today's (`VillageBoxes`). New models need a concept the user approves first.

**Not enterable yet.** The user wants bigger houses that can actually be visited. The plots match the sizes on
`claude/village-houses` (not committed when this was written): house 6 x 6, store 5 x 5, smithy and feed store 4 x 4.
No building has an inside yet. That session reports that the user chose to try **walking straight in** and is comparing
houses of 7, 8 and 10 tiles; no size is picked. By estimate a farmhouse at 6 x 6 has a door of only 1.5 to 1.65 m
against a 1.9 m farmer. The town is still at 6 x 6. What bigger houses (`FTownSettings::HouseSide`, a lodge one more)
give on the eight maps, 48 asked:

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | All 48 |
|---|---|---|---|---|---|---|---|---|---|
| 6 x 6 | 48 | 48 | 48 | 48 | 48 | 48 | 48 | 48 | 8 of 8 |
| 7 x 7 | 48 | 46 | 48 | 48 | 48 | 48 | 38 | 47 | 5 of 8 |
| 8 x 8 | 47 | 39 | 36 | 48 | 43 | 48 | 35 | 42 | 2 of 8 |

So a bigger house also needs a wider town or different street rules; neither has been tried. At 10 x 10 nothing has
been measured.

That work also puts the general store's door right of the middle, to meet the model's (`VillagePosts::GetDoorTile`):
when wiring, take a store's door from that function. The user has no preference between that and a middle door.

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
   building, garden, fence and green tiles to roads. In the pictures the farm's road alone lands on none of them (on
   seed 2 the square takes in 13 tiles of the main road that was there); a road to another village has not been tried.
5. **No town** (no site, or an empty plan): the old home village, unchanged.
6. **`WorldGenerationVersion`** goes to 5, in the same commit as the regions change, so a farm is restarted once.

### The village code

| Function | Change |
|---|---|
| `EVillageBuildingKind`, `VillageLayout`'s `KindTable` | New kinds added at the end; `SizeOf` reads the table by index, so every kind needs a row. |
| `VillagePlan::Plan` | Takes the town as the first village instead of calling `VillageLayout::Build` for it. |
| `VillageBoxes::Place` | Assumes square footprints: `HalfSize` must be depth x width before the yaw, or a 7 x 6 inn facing east is turned wrong. `HeightOf` for the new kinds. |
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
