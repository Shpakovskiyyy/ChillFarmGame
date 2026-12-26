# The town near the farm: land, models and wiring

Written 2026-12-24. Track A of the towns plan. The layout and site rules are written and tested (D110 to D112 in
`Architecture.md`) and wired into generation and the villages (D135, D136).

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
86 to 93 tiles from the farm. Of each town's 32 houses, 17 to 28 are 6 tiles a side, 4 to 13 are 7 and up to 5 are 8.
Asked for 40, all eight build 40. Asked for 60, seven build 60 and seed 7 builds 57; it is the tight one, with up to
36 streets, many of them thin lanes. Site and layout together take about a second at most. They are top-down drawings, not the game: how the town reads from the
ground has not been seen. Where a main road already crosses the site (seeds 2, 4 and 6), it runs through the town; on
seed 2 along the edge of the square.

## Building models

Sizes from the meshes in `Content/ChillFarmGame/World/Structures`, in tiles (1 tile = 1 m). Today's village footprints
are smaller than the meshes: house 3 x 3, shops 3 x 3, well and noticeboard 1 x 1. **The town's plots are bigger than
the meshes**: the user wants houses that can be visited (2026-12-24): each model is to be scaled up to its plot.

| Town kind | Mesh | Mesh size as modelled (w x d x h) | Town plot | Verdict |
|---|---|---|---|---|
| House | `SM_Farmhouse` | 4.0 x 4.4 x 4.5 | 6 x 6 to 8 x 8 | usable, scaled up |
| House | `SM_LodgeStilt` | 4.7 x 4.6 x 5.0 | 6 x 6 to 8 x 8 | usable, scaled up; which size wears which is for the wiring |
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

**House sizes are mixed, and nothing is enterable yet.** The user wants bigger houses that can be visited, and of one
size for all asked why settle on one (both 2026-12-24, the second passed on by the `claude/village-houses` session).
So every house is placed at 6 x 6 (`FTownSettings::MinHouseSide`), which always fits, and then built 7 or 8
(`MaxHouseSide`) where the ground round it is free and level, a tile still left to every neighbour. Its door does not
move, so no street changes. No building has an inside yet: the village session is trying houses that are walked
straight into. By estimate a farmhouse at 6 x 6 has a door of only 1.5 to 1.65 m against a 1.9 m farmer. A town with
no house under 7 tiles filled 48 on five of the eight maps, and under 8 on two (measured before the mix).

That work also puts the general store's door right of the middle, to meet the model's (`VillagePosts::GetDoorTile`):
when wiring, take a store's door from that function. The user has no preference between that and a middle door.

## Wiring

The generation half is Architecture D136, the village half D135. The other places stay villages with `VillageLayout`.

`ChillFarmGame.Reports.TownInWorld` makes the maps of seeds 1 to 8 as a new game gets them and checks the town on each:
a road from the farm to the main street, no road over a building, garden or fence, and every door in reach. It draws
them as `Saved/Reports/TownWorld_Seed*.png`.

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
