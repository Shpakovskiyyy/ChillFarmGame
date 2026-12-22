# Plan: crafting and things you place on the farm

Status 2026-12-19: stages 1 to 15 are written, with the default answer to every open question; stage 16 (art) waits for
the user. They build (editor target) and their specs pass; nobody has
played them yet. What differs from the plan is under "As built". Read against `development` (1939153), the farmer rules on
`claude/farmer-rules-0f30b1` (dda75ac) and `Docs/EconomyPlan.md` on `claude/economy-design-afe286`.
Trello: https://trello.com/c/2UEjZL5N

## Goal

Gather wood and stone, craft things at the workbench, place them on tiles, and have them work for you overnight:
sprinklers, rain barrels, beehives, preserve jars, scarecrows, campfires, fences. Plus paths worn into the grass.
The ten rules on the card exist and have specs; the game calls none of them yet.

**Start after the farmer rules are merged** (they bring the workbench, the limited watering can and stack limits).
The economy wiring changes the same files: the shipping bin, `FarmStation.cpp`, the farmer component and the save. Never
run one of its stages at the same time as stages 5 to 13 here. Stages 1 to 4 are new pure rules and can be written any time.

## What is missing today

| Missing | Consequence |
|---|---|
| **Items are only crops.** `FFarmInventory::Add` ignores an item without a crop, the bin ships only produce, and loading drops stacks whose crop is gone. | There is no wood, honey or fence to hold. Stage 5 comes before everything visible. The animals need the same thing for eggs and milk. |
| **Nothing gives wood or stone.** Only a debug command removes trees. | Stage 6 adds the smallest version of chopping. If the card "Wire sky and resource rules" does it first, stage 6 is dropped. |
| **No placed things.** Only the fixed stations, which the game mode places again on every load. | Stages 8 and 9. |
| **No birds, no flowers in the rules' sense.** Flowers are only drawn decoration. | Questions 2 and 3. |
| **No building to upgrade**, so `BuildingCost` has no user. | Stage 15 only adds the payment. |

## Who owns what

| State | Owner | Saved in |
|---|---|---|
| Wood, honey, crafted things carried | `FFarmInventory` in `UFarmerComponent` | `FSavedFarmer::Items`, with a new field |
| What an item is, every recipe, what trees and rocks give | `UCraftBook`: in code, or one data asset that replaces it | no |
| Placed things and what is in them | new `UPlaceableSubsystem`, by tile | `UFarmSaveGame::Placeables`, new |
| The `Occupied` flag under a placed thing | `UPlaceableSubsystem` sets and clears it | the changed tiles, as now |
| Path wear | new `UPathWearSubsystem`, by tile | `UFarmSaveGame::PathWear`, new |

These are worked out when needed, never stored: fence shapes, tiles covered by a sprinkler or scarecrow, which crops the birds
visit, flowers near a hive, whether a fire is lit.

### C1. Items get a second kind of asset next to crops

`UItemType`: `Id` (empty means the asset's name, like `UResourceTypeData`), name, icon, `SellPrice`, `Weight`. `FItemStack` gets an
`Item` next to `Crop`; exactly one of them is set. `EItemKind` gets two values at the end:

- **`Goods`**: an `UItemType`, such as wood, stone, honey or a sprinkler.
- **`Preserves`**: still made from a crop, so it keeps `Crop`. Its price is the rule's `2 x SellPrice + 50`.

`Count`, `Has`, `Add` and `Remove` get versions that take an item. The crop versions stay, so existing callers and specs do not change.
`UItemType::bShipWithAll` says whether "Ship all" takes it: honey, eggs and fish yes, wood and stone no. Things with price 0 never ship.

Turning crops into `UItemType`s was rejected: it touches every crop asset and the old saves and gives nothing now.

### C2. A placed thing is an item standing on a tile

`UPlaceableType` extends `UItemType` with what it is (`EPlaceableKind`), its tier, mesh and whether it blocks walking. One
asset is the item in the backpack and the thing on the ground, so picking it up gives back exactly what was placed.

`UPlaceableSubsystem` copies `UResourceSubsystem`: a map by tile, its own `Occupied` flags, and events for the visuals. One entry is
`FPlacedThing`: the type plus `Amount` (honey, water or fuel), and for a jar its crop and nights left. The existing structs and
functions do the sums. Stations stay actors: there are four or five of them, and a farm may have hundreds of fence pieces.

### C3. Crafting happens at the workbench

No new station: the workbench of the farmer rules gets one choice per recipe after its repair and upgrades, so a tap still repairs the
hoe. A choice that cannot be made is grey and says what is missing: "Wood 3 / 5".

`Crafting` works on a `TMap<FName, int32>`. A small adapter builds that map from the goods carried, asks `CanCraft`, then takes the
items from the real inventory. Two item types with the same id would be added together, so data validation refuses them.

### C4. Placing is a tool slot

Every placeable carried gets a slot on the tool wheel, like seeds. With it in hand a ghost stands on the tile under the cursor,
green or red, with the covered tiles marked for a sprinkler or scarecrow. A tap places one. Reach is the tools' two tiles, energy is free.

It may stand on any land a resource may stand on (`ResourceRules::CanStandOn`) and on farmland without a crop, when nothing is there
and it is not the farmer's own tile. **Farmland under it turns to dirt**: planting and watering check only for farmland, not for
`Occupied`, so otherwise a seed could be planted under a sprinkler.

## What each thing does

| Thing | Tap | Wheel also | At night |
|---|---|---|---|
| Fence, gate | nothing | | |
| Sprinkler 1, 2, 3 | nothing | | fills farmland on 4, 8 or 24 tiles up to what the crop wants, less tomorrow's rain |
| Rain barrel | fills the can | | adds the day's rain: 40, storm 80, up to 200 |
| Beehive | takes the honey | | adds 0, 1 or 2 honey, up to 10 |
| Preserve jar | takes the finished jar, or puts in the held produce | one choice per crop carried | one night less, 3 in all |
| Scarecrow | nothing | | keeps birds off 49 tiles (4 tiles around, its own included) |
| Campfire | adds one wood | fill up, cook | goes out |

- Every wheel ends with **Pick up**. A tap never picks up. Honey, finished preserves or the fruit still in a jar come along; water and fuel are lost.
- **Gate:** counts as a fence for its neighbours' shapes and never stops the farmer, so nobody can lock themselves in.
- **Barrel and can:** take `min(room in the can, water in the barrel)` with `RainBarrel::Draw`, then add that to the can. `RefillCan`
  fills it for free, so it cannot be used. Can 5 of 20, barrel 40: can 20, barrel 25. Can 5 of 20, barrel 10: can 15, barrel 0.
- **Jar:** a carrot (25) becomes preserves worth 100. `TakeOut` returns gold, but the player gets the item and ships it.
  Paying gold directly would skip the market, the earnings and the tax. The price sum moves to `PreserveJar::GetValue(BasePrice)`, used by both.
- **Campfire:** burns clock minutes. A full fire takes 8 wood and lasts 240 of them, which is 2 real minutes at the normal day length. It gives light, and "Cook" eats
  up to 5 produce for 20 energy each (`MealEnergy`, cooked).

## The night, in order

`UDayCycleSubsystem::StartNextDay` gets two direct calls, marked **new**. They are not `OnNight` listeners: listeners have no guaranteed
order, and the water has to be there before the autosave.

1. **New: birds.** Pick the crop tiles they visit tonight.
2. Crops grow, except those the birds visited.
3. Neglected farmland reverts, then some of the water evaporates, as now.
4. **New: placed things.** Barrels, hives, jars and fires, then path wear heals, then the sprinklers water for tomorrow.
5. `OnNight` (payout, energy), the day number goes up, `OnDayStarted` (autosave, morning summary).

Steps 1 and 4 use the day that is ending: its number, season and weather. That is why they run before the number goes up.
The weather subsystem depends on the day cycle, so it is looked up when the night runs, not in `Initialize`.

A sprinkler placed during the day starts the next morning. Watered land never counts as neglected, so a sprinkler also keeps an
empty field open.

**Worked example (a spec case).** Two spring nights. Hive A has 5 growing crops near it, hive B has 2.

| | Before | After a rainy day | After a clear day |
|---|---|---|---|
| Barrel | 170 | 200 (210, capped) | 200 |
| Hive A | 9 | 9 | 10 (11, capped) |
| Hive B | 3 | 3 | 4 |
| Jar, nights left | 2 | 1 | 0, ready |
| Campfire fuel | 90 | 0 | 0 |

The fire always ends at 0: even at the latest bedtime, 2:00, the four hours to 6:00 are exactly the 240 minutes of a full fire.

## Birds

New `Birds::IsVisited(Seed, Day, Tile, ChancePercent)`, like `StormDamage::IsHit` but with its own salt, or birds and storms would
always pick the same tiles. The chance is `Scarecrow::GetBirdChancePercent`: 10%, and 0 when covered or in winter.

A visit costs the crop that night's growth, nothing more. 50 uncovered crops lose about 5 crop-nights a night, and a 4-night crop
takes about 4.4 nights on average. Ripe crops are left alone. The morning summary says "Birds visited 5 crops", so the player knows why.

## Paths worn into the grass

Entering a grass tile on foot adds 1 wear; a night takes 2 off; from 20 the tile is trodden and walking on it is 25% faster (`PathSpeed`).

| Passes a day | Trodden |
|---|---|
| 12 | on day 2 (10 left after the first night, then 22) |
| 4 | on day 9 |
| 2 | never |

A fully worn tile (100) is still trodden after 40 nights without use and has healed after 41. A tile is dropped from the map at 0. The tile's
type does not change, so it can still be tilled or built on; that clears its wear.

## Fence pieces

`FenceShape` gives the shape but not the turn. New `FenceShape::GetYaw(Mask)`; a mesh at yaw 0 joins these sides: end N, straight N and S,
corner N and E, tee N, E and S.

| Yaw | End | Straight | Corner | Tee |
|---|---|---|---|---|
| 0 | 1 | 5 | 3 | 7 |
| 90 | 2 | 10 | 6 | 14 |
| 180 | 4 | | 12 | 13 |
| 270 | 8 | | 9 | 11 |

Post (0) and cross (15) are always 0. Placing or removing a piece redraws it and its four neighbours.

## First recipes

Starting values, to judge in play. A tree gives 8 wood, a rock 5 stone. Wood and stone weigh 0.5.

| Thing | Needs | Sells for |
|---|---|---|
| Fence x1 | 1 wood | 0 |
| Gate | 4 wood | 0 |
| Campfire | 5 wood, 5 stone | 0 |
| Scarecrow | 12 wood | 0 |
| Preserve jar | 10 wood, 10 stone | 0 |
| Rain barrel | 20 wood | 0 |
| Beehive | 25 wood | 0 |
| Sprinkler 1 | 5 wood, 15 stone | 0 |
| Sprinkler 2 | sprinkler 1, 25 stone | 0 |
| Sprinkler 3 | sprinkler 2, 50 stone | 0 |

Wood and stone sell for 2, honey for 15. A jar then earns 25 a night more than shipping the carrot, a hive at most 30. An item with price 0
cannot be shipped, so "Ship all" never sells your fences. "Ship all" also leaves wood and stone alone; they have their own choice.

## Save additions

| Where | Field | Missing in an old save |
|---|---|---|
| `FSavedItemStack` | `FSoftObjectPath Item` | empty: the stack is a crop's, as now |
| `FSavedFarmer` | `FSoftObjectPath SelectedItem` | empty: the hand |
| `UFarmSaveGame` | `TArray<FSavedPlaceable> Placeables` (`Coordinates`, `Type`, `Amount`, `NightsLeft`, `Crop`) | none |
| `UFarmSaveGame` | `TArray<FSavedPathWear> PathWear` (`Coordinates`, `Wear`) | none |

Only new tagged fields, so **no version bump**. Both lists are sorted by tile, like the others. The autosave runs after the night, so
it keeps only wear above 0: tiles walked once or twice that day are already gone.

`Apply` gets this order: pick up every placed thing (this frees its tile), set the tiles, put the resources back, place the
saved things, then give the farmer what did not fit.

## Traps in the existing code

| Trap | What the wiring does |
|---|---|
| **A cleared tree comes back under a placed thing.** Tree tile: `Occupied`. Cleared, then a barrel placed: `Occupied` again, equal to the generated tile, so the save leaves it out. On load the tree stands there too. | Restoring a placed thing first removes the resource on its tile. |
| **Loading an older save during play leaves a cleared tree's tile `Occupied` with nothing on it**: no code puts a generated resource back. | Stage 6: after the tiles are set, put back generated resources whose tile is `Occupied` again. |
| On a changed map, `CarryTile` drops every tile with a played `Occupied`, and `Apply` treats the ones standing now as stations. | Placed things are carried from their own list: placed again where the new ground allows, otherwise returned as items, like seeds. |
| `SpawnStations` accepts an `Occupied` tile without a resource. A new kind of station could land on a fence. | It also asks the placeable subsystem. |
| A placed type whose asset is gone leaves its tile `Occupied` for good. | Dropping it clears the flag. |
| Move clicks and the tile under the cursor go through everything but the ground, so a click on a tall barrel picks the tile behind it. | Placed things are picked on Visibility, as stations are. |
| **Click paths do not see trees or stations**, they walk into them and stop. Harmless for a tree, annoying with a fence around the farm. | Blocking placed things cut the navmesh. Measure the rebuild with 200 pieces in stage 9. |
| `BuildingCost::CanAfford` only answers; nothing takes both gold and wood. | One function checks both, then takes both. |

## Stages

Each builds, passes its specs and can be committed alone.

| # | Stage | Done when | Who |
|---|---|---|---|
| 1 | `FenceShape::GetYaw` | All 16 masks as in the table; bits above the low four are ignored | Qwen |
| 2 | `PlaceableRules::CanPlace` and the night of one `FPlacedThing` | The worked example; not on water, road, slope, a crop, an occupied tile or under the farmer; empty farmland is fine | Qwen |
| 3 | `Birds::IsVisited` and the list of visited tiles | Same seed, day and tile give the same answer; (3, 7) and (7, 3) use different rolls; none covered or in winter; about 10% over 10,000 tiles | Qwen |
| 4 | Path wear map: step, night, saved form | The table above: 12 passes a day trodden on day 2, 4 on day 9, 2 never; 100 heals after 41 nights; 0 is dropped | Qwen |
| 5 | Items: `UItemType`, `Goods`, `Preserves`, weight, shipping, save | Wood survives save and load; an old save loads; "Ship all" leaves wood; carrot preserves sell for 100 | Claude |
| 6 | Gathering: axe and pickaxe, `ChopHits`, the yield on the resource type | A tree falls, gives 8 wood and stays gone after a load; loading an older save brings it back | Claude, swing by eye |
| 7a | The adapter from inventory to `Crafting`, with `UCraftRecipe` | 4 wood does not make a 5-wood recipe and takes nothing; 5 of 7 leaves 2; two entries of 3 need 6; the output arrives | Qwen |
| 7b | Recipes on the workbench wheel, the recipe assets | Craft a fence in play; grey choices say what is missing; a tap still repairs | Claude, wheel by eye |
| 8 | `UPlaceableSubsystem` with save, changed maps and its step in the night. No way to place in play yet | Every save trap above has a spec; the stations did not move; a load never repeats a night | Claude |
| 9 | Placing and picking up, the ghost, visuals; fence and gate first, in engine shapes | Fence a field, walk through the gate, save, load, pick it up | Claude, ghost and shapes by eye |
| 10 | Sprinklers and rain barrel | Covered tiles are wet in the morning and after a load; the two can examples above | Claude |
| 11 | Beehive and preserve jar | The worked example through the subsystem; honey and preserves ship | Claude |
| 12 | Scarecrow, birds in the night, the line in the morning summary | A visited crop is one night behind; a covered one never is | Claude, radius by eye |
| 13 | Campfire: fuel, light, cooking | 8 wood fill it; out after 240 clock minutes; it does not burn with the clock stopped; 5 produce give 100 energy | Claude, light by eye |
| 14 | Path wear in play: steps, speed, look | Walk the same way 12 times for two days: the path shows and is faster | Claude, look by eye |
| 15 | `PayForBuilding(Tier)`: gold and wood together | Tier 1 with 1,000g and 149 wood takes nothing; with 150 it takes both | Qwen |
| 16 | Real meshes and icons, replacing the engine shapes | You accept them | Codex or Claude drafts, by eye |

1 to 4 need nothing. 6 and 7a need 5; 7b needs 7a; 8 needs 2 and 5; 9 needs 1, 7b and 8; 10 to 13 need 9, and 12 also 3; 14 needs only 4; 15 needs 5.
Smallest playable piece: 5 to 10, with 1 and 2. Fences come first because they have no contents, so stage 9 tests only placing.

Until birds arrive in stage 12 nobody can craft a scarecrow: each recipe asset joins the workbench in its thing's stage.

`AssetList.md` (not committed yet) lists the fence kit, gate, barrel, hive, scarecrow, sprinkler and jar. Missing there: the campfire and
icons. Its jar is a small item for a shelf; here one placed jar fills a tile, so it needs a stand or the shelf itself.
When this is accepted, record it in `Architecture.md` as the next free decision.

Not in this plan: buildings, animals, storage chests, ore and metal, tree regrowth, storm damage, and the other unwired machines (mill, cider press,
compost bin, drying rack). Each machine can later be another `EPlaceableKind`.

## As built

| Plan | Built | Why |
|---|---|---|
| An asset per item and per recipe (C1, 7b) | One `UCraftBook`, filled in code until an asset replaces it | Playable without new binary assets; all numbers in one place |
| Yield on the resource type (stage 6) | In the book, by resource id (Oak, Pine, Rock) | No change to existing binary assets |
| Jar: a tap puts in "the held produce" | A tap fills it only when one kind of produce is carried; otherwise the wheel | Produce is never held |
| Each recipe joins with its thing's stage | All recipes at once | All stages landed together |
| Axe and pickaxe | Free from the start, no upgrades, no wear. 4 hits, 2 energy each | Not in the plan |
| Thing on a changed map, with a new tree on its tile | Comes back as items | "Placed where the new ground allows" |

## Open questions

| # | Question | If you don't mind either way |
|---|---|---|
| 1 | Where does wood come from: a small chopping step in this plan, or wait for the card "Wire sky and resource rules"? | In this plan (stage 6), without regrowth |
| 2 | What do birds cost? There is no rule for it. | One night of growth. Eating the crop would lose a third of all 4-night crops without a scarecrow |
| 3 | What counts as a flower for a beehive? | Any growing crop within 4 tiles, so hives belong next to fields |
| 4 | Does a preserve jar pay gold or give an item? | An item you ship, so the market, earnings and tax all count it |
| 5 | What is a campfire for, and is 2 real minutes for 8 wood right? | Light and cooking. Keep the numbers and judge in stage 13 |
| 6 | What does `BuildingCost` upgrade? | Barns and coops, in the animals plan; here only the payment |
| 7 | Are all recipes known from the start? | Yes. Wood and stone set the pace; farmer levels can lock some later |
| 8 | The workbench wheel would have 13 choices. One wheel, or a second one for crafting? | One wheel, judged by eye in stage 7b |
| 9 | Should sprinklers need metal? There is no ore in the world. | No: stone only, until mining exists |
| 10 | Do worn paths only appear by walking, or can you also lay a path? | Only by walking; a laid path can be a placeable later |
