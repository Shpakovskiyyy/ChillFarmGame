# Plan: animals and fishing

Status 2026-12-22: all ten stages are built with placeholder shapes and fitted to the economy, crafting and villages (D50 in
`Architecture.md`); their specs pass; not played yet. The plan below is as it was written before that. Designed against `claude/farmer-rules-0f30b1` (dda75ac), which is
`development` (1939153) plus the Gameplay Ability System, the workbench and the tool rules.
Trello: https://trello.com/c/YP19b4Fo

## Goal

A henhouse with hens you feed, pet and collect eggs from, an incubator, a farm dog, and fishing with the rod. It wires
`AnimalCare`, `AnimalProduce`, `FeedStore`, `Incubator`, `PetAffection`, `Fishing` and `FishSize`.

**When to start.** Stages 2 and 3 are new pure rules and can be written any time. Stage 1 and stages 4 to 10 wait for the farmer
rules to be merged: `development` alone has no abilities and no workbench. They change the same files (shipping bin, stations,
farmer, save) as economy stages 5 to 7 and crafting stages 5 to 13, so never build one of them at the same time as those.

**Build fishing first** (stages 1, 3, 7). The rod model is already in the project and fishing needs no animal rig, so it is
playable soonest.

## Who owns what

| State | Owner | Saved in |
|---|---|---|
| Animals, feed, waiting eggs, incubator, dog | `FAnimalYard` in a new `UAnimalSubsystem` | `UFarmSaveGame::Yard`, new field |
| Where the henhouse stands | `FAnimalYard` | the same field |
| Eggs and fish carried or shipped | the inventory and the bin, as goods | the existing item stacks |
| Catches and the biggest of each fish | `UFarmerComponent` | `FSavedFarmer::FishLog`, new field |
| The cast in progress | the fishing ability | no |

Worked out when needed, never stored: whether a hen is grown, days until an egg hatches, the dog's affection today, the bite chance.

### A1. One new item type, shared with crafting

Every stack today is a seed or a produce of a `UCropType`, so an egg or a fish has nowhere to go. A fish cannot be a crop
asset either: a crop needs growth stages, and it would turn up in the seed code.

**This is the same work as stage 5 of `Docs/CraftingPlan.md`** (on `claude/crafting-design-95fba2`, section C1) and uses its names.
Whichever plan is built first does it, once.

- `UItemType` is a small data asset: `Id`, name, icon, `SellPrice`, `Weight`. `UFishType` is a child of it.
- `EItemKind::Goods` is added at the end. A stack holds a crop **or** an item type, never both.
- "Ship all" leaves wood and stone alone but must take eggs and fish, so the item type says whether it does (`bShipWithAll`).
  If the crafting stage lands without that flag, it is added here.

These places ignore or drop anything that is not a crop, so stage 1 changes all of them:

| Place | Today |
|---|---|
| `FFarmInventory`, `FItemStack::IsItem` | Keyed by kind and crop |
| `FSavedItemStack`, `FarmSave::LoadItems` | Only loads a `UCropType`; anything else is dropped |
| `UShippingSubsystem::Ship`, `GetSellPrice` | Refuses all but produce; the price comes from the crop |
| `FarmStations`: bin choices, "Ship all" | Skip stacks that are not produce |
| `UFarmerComponent::GetCarriedLoad` | Weighs by kind; goods use their own `Weight` |
| The economy's `RecentlySold` and payout lines | Keyed by crop |

### A2. One plain struct holds the yard

`FAnimalYard` (`Farming/AnimalYard.h`) knows no world, like the economy plan's `FFarmAccounts`. Its functions are `Build`,
`AddHen`, `AddFeed`, `Pet`, `TakeEggs`, `PlaceEgg` and `RunNight(Day)`. Each does all of its work or none. Paying is the
station's job, before the call.

A hen has an id, name, `DayBorn`, `Happiness` (starts at 50) and `LastPettedDay`. She is found by id, never by tile, so a
save carried to a changed map keeps her.

### A3. The henhouse is a station

- It is a new `EFarmStationKind`, added after whatever is last then (the economy plan adds a bank), and last in the game
  mode's placement list, so no other station moves.
- It reserves 3 x 2 flat tiles on one level from the first day. The search for a spot checks one tile at a time today, so it has
  to learn the bigger footprint. The save loads before the stations are placed, so a saved henhouse tile is used first. Until it is built, a sign stands there: "Build a henhouse, 400g".
- The wheel: collect eggs (the tap), buy 10 feed, buy a hen, put an egg in the incubator. Feed goes straight into the
  henhouse, so it is never an item. Its panel shows hens and places, feed and days left (`FeedStore::GetDaysLeft`), and eggs.
- Placing it yourself comes later, with the crafting plan's placed things. That plan leaves the use of `BuildingCost` to this one:
  its tier 1 (1,000g and 150 wood) can later enlarge the henhouse to 8 places, once wood exists.

### A4. Hens are drawn by simple actors

`AFarmAnimal` only shows a hen; the yard holds the truth. She wanders between free tiles on one level within 5 tiles of the
henhouse and goes inside at 20:00, in rain and in winter. No navigation mesh: it exists only around the drawn area. She is
hidden when her ground is not drawn. A tap pets her, whatever tool is held, and costs no energy.

## The yard's night, in order

`UDayCycleSubsystem::StartNextDay` calls the yard after the land dries and before `OnNight`, bound the way
`UFarmlandRevertSubsystem` is. The crafting plan adds its placed things at the same point; neither needs the other, so
the order between the two is free. It is not a second `OnNight` listener, because listeners have no fixed order. The farmer's
night does not change. `Day` is the day that is ending.

1. **Feed**, one each, the least happy hen first (then the lowest id). When feed runs short, hunger goes round instead of
   always hitting the same hen.
2. **Happiness:** `AnimalCare::AfterNight` with fed and petted today. `bInRain` is always false: hens have a roof.
3. **Lay:** every fed, grown hen lays `AnimalProduce::EggsFor(new happiness, Day + 1)`. Eggs wait in the nest and never spoil.
4. **Hatch:** if the incubator is ready on `Day + 1` and there is a free place, a chick is born on `Day + 1` with happiness 50.
   Without a place, the egg waits.

A chick eats like a hen and is grown when `Day + 1` is at least `DayBorn + 5`. A bought hen is already grown.

**Worked example (a spec case).** The night of day 5: 4 places, 2 feed, 1 egg in the nest, a chicken egg put in the incubator
on day 3, and three grown hens.

| Hen | Happiness | Petted | Fed | After | Eggs on day 6 (even) |
|---|---|---|---|---|---|
| 1 | 72 | yes | no | 72 - 15 + 3 = 60 | 0 (hungry) |
| 2 | 40 | no | yes | 45 | 1 |
| 3 | 28 | no | yes | 33 | 1 |

Feed is 0 and the nest has 3 eggs. The incubator is ready (3 nights), so a fourth animal is born on day 6 and lays from day 11.
Fed on the five nights between, it goes from 50 to 75, so it does lay on day 11, an odd day.

## Fishing

With the rod in hand, use a water tile in reach:

1. **Cast.** Costs 5 energy, paid once. The float lands.
2. **Wait.** Every 2 seconds there is one bite roll with `Fishing::GetBiteChancePercent`.
3. **Bite.** The float dips. Press use within 1.25 seconds to catch it.
4. **Too late:** the fish is gone, but the line stays in and waiting goes on, at no new cost.
5. **Pressing early, walking, changing tools or the night** pulls the line in.

| When | Chance per roll | Average wait |
|---|---|---|
| Plain day | 30% | 6.7 s |
| Rain, in the morning or evening hours | 65% | 3.1 s |
| Plain winter day | 20% | 10 s |

`FFishingCast` is a plain struct with this state machine; its rolls are passed in. `UFishingAbility` is its own class, because
the farm actions finish at once and a cast lasts. `EFarmTool::Rod` and `EFarmAction::Fish` are added last in their enums, and
tapping water with the can still fills it.

**Worked example (a spec case), chance 30%.** At 2 s a roll of 0.50: nothing. At 4 s a roll of 0.20: a bite. A press at 5 s
catches it. With no press, waiting starts again at 5.25 s and the next roll is at 7.25 s.

**Which fish.** Each `UFishType` has a weight per biome. The biome is the **shore tile's**, the one the farmer stands on: a water
tile's own biome is always `Water`, and the region map is thrown away after generation.

| Fish | Plains | Forest | Mountains | Desert | Size | Sells for |
|---|---|---|---|---|---|---|
| River chub | 80 | 50 | 20 | 100 | 20 to 31 cm (asset 20, 32) | 8g |
| Lake trout | 20 | 50 | 80 | 0 | 30 to 47 cm (asset 30, 48) | 15g |

In the plains a roll of 0.50 is a chub and 0.90 a trout. If no fish lives there, the cast says so and costs nothing.

**Size** is for pride, not money: the message shows it, a trophy is named, and the fish log keeps the biggest. Stacks only
count items, so two trout of different sizes cannot have two prices.

## Prices (first guesses)

| | Price | Why |
|---|---|---|
| Henhouse, 4 places | 400g | |
| Hen | 150g | 12 - 3 = 9g a day, paid back in 17 laying days |
| Feed | 3g, sold by 10 | |
| Egg | 12g | |
| Incubator, holds one egg | 300g | A chick saves 150g, for a 12g egg and 15g of feed: paid back after 3 |

A full henhouse costs 1,000g and earns 36g a day: 28 laying days, about one season. The placeholder crop earns 15g per tile in
4 days, so four hens equal about ten tiles, without the energy.

Twenty casts use a whole day's energy. With 10 chub and 10 trout that is 230g, or 2.3g per energy; a crop gives about 1.1g
per energy, until better tools work several tiles at once. The market drop after 10 of a kind a day also holds fishing back.

## Save additions

| Where | Field | Missing in an old save |
|---|---|---|
| `FSavedItemStack` | `FSoftObjectPath Item` | empty: the stack is a crop, as now |
| `UFarmSaveGame` | `FAnimalYard Yard`: built, tile, feed, eggs, hens, incubator, dog | not built, no animals |
| `FSavedFarmer` | `FFishLog FishLog` (fish, count, biggest) | empty |

Only new tagged fields, so **no version bump**. Loading always replaces the whole yard, also with an empty one, and the hens'
actors are made again. The henhouse's tile is used only on the same map; on a changed map a new spot is found.

## Traps in the existing rules

| Trap | What the wiring does |
|---|---|
| **Two egg rules disagree.** Hens at 90 fed, 65 fed and 10 hungry: `AnimalCare::GetEggs` gives 3, `EggsFor` gives 2 on an even day and 1 on an odd one. `GetEggs` also pays a fed hen at happiness 0. | Use `EggsFor`. `GetEggs` stays only for `AnimalBarn`, which the game does not use. |
| `EggsFor` does not ask whether the hen was fed. | The yard does. |
| **`PetAffection::Neglect` adds up if called every night.** From 50, five days without petting end at 32 instead of 41. | Store the level and day of the last petting, and work out today's level from them. |
| `PetAffection::Pet` can be repeated: ten pets go from 50 to 100. | The yard allows one a day per animal. |
| `FeedStore::Feed` says how many were fed, not who. | The yard picks the order (night step 1). |
| **Trophies are too common.** With an even roll, 22% of trout and 25% of chub are trophies. | Square the size roll: about 12% and 13%. |
| `EggGrade` pays 2 to 9g by weight; eggs have no weight, and at 6g a hen needs 50 days to pay back. | Not used. Eggs have one price. |
| `BuildingCost` asks for wood, and no wood item exists. | The first henhouse costs only gold (A3). |
| `EIncubatorEgg` is a plain enum, so a save cannot store it by name. | It becomes a `UENUM` in stage 9. |
| A station's spot is searched again on every load. Farmland that turns back to dirt could move the henhouse. | Its tile is saved. |
| `SpawnStations` does nothing when the level has a hand-placed station. | Such a level needs its own henhouse placed too. |
| The weather system starts after the day cycle and depends on it. | The yard never asks for the weather at start-up; only the hens' actors read it, in play. |
| With the clock stopped it is always 6:00, so fish bite as in the good hours. | Left as it is: only testing stops the clock. |

## Stages

Each builds, passes its specs and can be committed alone.

| # | Stage | Done when | Who |
|---|---|---|---|
| 1 | `UItemType` and goods in every place listed in A1 (crafting stage 5, unless already done) | A test good can be carried, shipped, sold, saved and loaded; an old save loads unchanged | Claude |
| 2 | `FAnimalYard` with its night, not wired; `GetEggs` removed | The worked night; a full henhouse keeps the egg waiting; the affection case gives 41; a second pet in a day does nothing; the `GetEggs` cases leave `AnimalCareSpec` | Qwen |
| 3 | `FFishingCast`, picking a fish by weight, the squared size roll | The worked cast; the plains rolls; a trout roll of 0.80 gives 41 cm, 0.90 gives 44 cm and a trophy | Qwen |
| 4 | `UAnimalSubsystem`, the night call, the save | The worked night through `StartNextDay`; save and load give the same yard; loading an old save empties it | Claude |
| 5 | The henhouse station, the egg asset, a line in the morning summary | Build, buy, feed, sleep, collect, ship: the gold is right; the other stations did not move | Claude |
| 6 | Hens you can see and pet, from engine shapes | Four hens wander, never on crops or water, and go in at 20:00; a pet counts once a day | Claude |
| 7 | Rod, fishing ability, two fish assets, float and line from engine shapes | Cast, bite, catch, ship; a missed bite costs nothing more; walking away ends it | Claude |
| 8 | The fish log with the biggest catch, and 3 experience per catch | A bigger fish updates the record once; it survives a load | Claude |
| 9 | Incubator and chicks | An egg placed on day 10 hatches on day 13 and lays from day 18 | Claude |
| 10 | The farm dog: follows, is petted, shows affection | Affection after days away matches the rule; it never blocks the farmer | Claude |

4 needs 1 and 2. 5 needs 4; 6 and 9 need 5. 7 needs 1 and 3; 8 needs 7. 10 needs 4 and the movement from 6.
1, 2 and 3 do not depend on each other. Stages 5 and 7 both change the farmer and the controller, so build them one after the other.

**Art, judged by eye.** No stage waits for it; each piece replaces an engine shape.

| Piece | State | Who |
|---|---|---|
| Hen, dog, trout | Concepts and views wait for your verdict (T-048, T-050), then Tripo | Codex draws, Claude models and rigs |
| Henhouse | Stilt design waits for your verdict (T-053) | the same |
| Chub, chick, incubator | No concept yet | Codex draws first |
| Trough, float and line | In the asset list, not made | Blender script |
| Hen rig: walk, peck, petted, lay | **The first animal rig in the project: try it alone before the dog** | Claude |
| Rod in the hand, cast and catch clips | The farmer holds no tool yet, and the free animation packs have no fishing | Claude |

Recorded in `Architecture.md` as D50.

Not in this plan: cows, sheep and a barn, and what comes from them (`MilkYield`, `WoolRegrowth`, `Loom`, `ButterChurn`,
`CheeseAging`), ducks and geese, `CrabPot`, `SmokeHouse`, bait, rod upgrades, and the farmer's `Hunger`. Before sheep are wired,
note that `WoolRegrowth` takes one "fed" answer for the whole fleece: feeding only on the last day would count as six fed days.

## Open questions

| # | Question | If you don't mind either way |
|---|---|---|
| 1 | Which egg rule: at most 1 egg a day (`EggsFor`), or 2 from a hen at 80 (`GetEggs`)? | At most 1. With 2 a hen pays back in about 7 days |
| 2 | Can a neglected animal die or run away? | No: an unhappy hen only stops laying |
| 3 | Should rain ever bother the hens? | No, they go inside, so the rule's -5 is never used |
| 4 | Is petting worth enough? A hen that is only fed still reaches 70 in 4 nights instead of 3, and then 100. | Yes: petting is for fun, never a chore |
| 5 | How much skill should fishing need? | One press within 1.25 s, no minigame; a miss costs nothing |
| 6 | Is a season the right time for a full henhouse to pay back? | Yes; change the prices after playing stage 5 |
| 7 | Should fishing beat farming per energy early on? | Yes, about twice: it suits the first poor days, and tool upgrades overtake it |
| 8 | Does the rod come free, or is it bought? | Free from the first day, like the hoe |
| 9 | What does the dog's affection give? | Only how it behaves: from 80 it follows you everywhere |
| 10 | Should a bigger fish sell for more? | No: that needs items with a quality, a bigger change that crops could share later |
| 11 | Do hens get names? | Yes, from a list; renaming comes later |
| 12 | Should region decide the fish instead of the shore's biome? | Not now: it needs the region map kept after generation |
