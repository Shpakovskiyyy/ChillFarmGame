# Wiring the finished rules into the game

Qwen wrote about 200 small rules with specs. A rule only counts as in the game when code the engine runs can reach it.
This list was made on 2026-12-22, after crafting was merged with `development`, by following includes from every `UCLASS`.
About 129 rules were not reached then; batches 3 to 8 have been wired since.

## Order

| Batch | What the player gets | Rules | Needs |
|---|---|---|---|
| 1. Economy | market, bank, tax, stall seasons | done (D47) | |
| 2. Crafting | goods, placed things, birds, worn paths | done (D49), not played yet | a play test |
| 3. Animals and fishing | hens, dog, fishing, eggs | done (D50): `AnimalCare`, `AnimalProduce`, `FeedStore`, `Fishing`, `FishSize`, `Incubator`, `PetAffection` | a play test |
| 3b. Cows and sheep | milk and wool | done (D59): `MilkYield`, `WoolRegrowth`, `ButterChurn`, `CheeseAging`, `Loom` | a play test |
| 4. Weather you feel | slower in snow, frost, season weather | done (D51): `SnowWalking`, `Temperature`, `FrostRisk` | a play test |
| 5. The field | soil gets tired, crops rot, quality matters | done (D52): `SoilFertility`, `CropRotation`, `CropGrowthPoints`, `CropRipeness`, `HarvestQuality`, `FertilizerBoost`, `CompostBin`, `SeedMaker`, `Companions`, `CropShade`, `StormDamage`, `StormShelter`, `Heatwave` | a play test |
| 5b. Pests | pests on summer fields | done (D61): `PestSpread` | a play test |
| 5c. Giant crops | nine ripe crops grow into one | done (D64): `GiantCrop` | a play test |
| 6. The wild | trees grow back, berries, mushrooms, sap | done (D53): `TreeRegrowth`, `BerryRegrowth`, `Forage`, `Mushrooms`, `SapTap`, `CrabPot`, `FruitTree` | a play test; meshes for fruit trees, herbs and mushrooms |
| 7. Village life | friends, gifts, letters, festivals, orders | done (D54): `VillageFriends`, `Friendship`, `Gifts`, `VillageLetters`, `Mailbox`, `Festivals`, `VillageRank`, `DeliveryRequest`, `CharityTier`, `Lottery`, `ShippingStreak` | a play test |
| 7b. Village collections | a basket of things to gather each season | done (D62): `Bundle` | a play test |
| 8. Workshops | flour, bread, cider, smoked fish, dried herbs | done (D55): `Mill`, `BreadOven`, `CiderPress`, `SmokeHouse`, `DryingRack`, `WineCellar` | a play test |
| 9. Buildings and the mine | upgrades, gems, clay | done (D57): `BuildingCost`, `BuildingPayment`, `BackpackUpgrade`, `OreHits`, `GemValue`, `ClayDig` | a play test |
| 10. Sky and mood | fog, dew, fireflies, leaves, butterflies, chimney smoke | done (D58): `MorningFog`, `Dew`, `LeafFall`, `WildlifeRules`, `ChimneySmoke`, `ThunderDelay` | a look by eye |
| 10b. Sky lights and season colours | northern lights, rainbows, grass and leaves that turn | done (D65, D66): `Aurora`, `Rainbow`, `SeasonBlend` | a play test |
| 10c. Lamps and dates | a lamp post, calendar dates on screen | done (D95): `LampRules`, `DateText` | a play test |
| 11. Naps and words | a nap at the bed, clearer texts | done (D63): `Nap`, `DurationText`, `DayPhase`, `MoonPhaseName`, `CountdownText`, `TimeAgoText`, `ListText` | a play test |
| 12. The farmer's journal | five pages: backpack, calendar, village, farm book, map | done (D67): `ItemCountText`, `WeightText`, `MoneyText`, `PercentText`, `TemperatureText`, `OrdinalText`, `ProgressText`, `SignedText`, `ShortNumberText`, `RomanText`, `CompassName`, `DistanceText` | a play test |

## Batch 14: what some rules were missing

Written and tested on 2026-12-23.

| Rule | Where | Decision |
|---|---|---|
| `BridgeRepair` | `BridgePlan`, `UBridgeSubsystem`, `ABridge`, `BridgeStation` | D91 |
| `MineRun` | `MineFloor`, `UMineSubsystem`, `AMineRoom`, `MineStation` | D92 |
| `StallRent`, `AuctionBid` | `MarketDay`, `UMarketSubsystem`, `MarketStation` | D93 |

## Not to be wired

Something in the game already does their job. Wiring them too would give the farm two wallets or two energy bars.

| Rule | Already done by |
|---|---|
| `ShopCounter` | the stall (`AFarmStation`, D48) |
| `FarmBooks` | `FFarmAccounts` (D47) |
| `Insurance` | nothing to insure: storms and frost take no gold, and paying for frozen crops would reward planting before winter |
| `AnimalBarn` | `FAnimalYard` (D50), which has the hens, and since D59 the cows and sheep |
| `EggGrade` | one price for all eggs (D50): graded eggs would not pay for a hen |
| `Gathering` | `UWildSubsystem` (D53), which keeps the wild per tile |
| `Orchard` | fruit trees as placed things (D53), each on its own tile |
| `Perennials` | `FruitTree` (D53) and the crops that regrow (D52) |
| `SmithyOrders` | the workbench upgrades, unless upgrades should take days |
| `FarmerNeeds`, `Hunger` | energy in the ability system (D45) |
| `StationBank`, `StationRecipes` | the workshops as placed things (D55). Their four fixed stations and their amounts do not fit the rules of each workshop |
| `Haggle` | hearts with the seed seller lower the prices (D54) |
| `Quests`, `ContractPayout` | the noticeboard's orders (D54), which are filled all at once |
| `DeliveryFee` | nothing: the farmer carries orders to the village (D54) |
| `Well` | the watering can refills at any water and overnight |
| `Daylight`, `ShadowLength` | `SkyMath`: the sun that moves in the sky, and its real shadows |
| `Fireflies` | `WildlifeRules`, whose fireflies stay all night: this one ends at 23:00, too soon after a midsummer sunset |
| `StarRules` | the sky dome's stars, which follow `Night` and so the season's sunset |
| `CropSway` | the wind in `M_ToonProp`, which bends the crop models by the real wind and each crop's `WindResponse` (D94) |
| `Bedtime` | `Stamina::GetMorningStamina`: a full rest until midnight, less after it |
| `Trellis` | crops that regrow (D52), which go back to their regrow stage |
| `ToolCharge` | the tools' levels, which set how many tiles they work at once |
| `Swim` | nothing: the water blockers keep the farmer out of the water. It needs a swim animation, and banks that can be climbed out of (the bed is a whole level down) |
| `Climb`, `FallStrain` | nothing: walking costs no energy, so hills should not either |
| `HeartsText` | the villagers' line "Hearts 3 / 10": it counts 250 points a heart, the game 50 (`Friendship`) |
| `PluralText` | the plural forms of `FText`, which can be translated |
| `AmPmText` | `ClockText`: the game shows 24 hours |
| `Chill`, `Wetness` | nothing: the farmer feels neither cold nor rain (D51) |

## Tasks that are not in `Source/` or not settled

| Task | State |
|---|---|
| 001 | a test of the pipeline, nothing to wire |
| 033 | replaced by 106 to 109 |
| 034 | a plan only, needs decisions |
| 109 | done: the crops, the night and the sprinklers use `SoilWater`, and `SoilWaterWiringSpec` covers it |
| 178 | output exists, not approved |
| 179 | approved, not built |
| 184 (contract board) | built, not applied |
| 206 | approved, held |
| 207, 212 | not needed: villagers walk without them (D68) |
| 208 to 211, 213 | held, not planned |

## Decisions for the user

1. **Hunger, cold and wetness.** Settled on 2026-12-22 (D51): snow slows walking and frost can kill crops; no hunger, cold or wetness.
2. **How hard the field is.** Settled on 2026-12-22 (D52): gentle. Care gives better harvests, neglect slows a crop but never kills it, and
   a ripe crop rots only after two weeks.
3. **Smithy.** Upgrades are instant now. Should they take days?
