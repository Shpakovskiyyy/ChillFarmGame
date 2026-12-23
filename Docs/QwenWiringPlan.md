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
| 3b. Cows and sheep | milk and wool | `MilkYield`, `WoolRegrowth`, and the workshops for them: `ButterChurn`, `CheeseAging`, `Loom` | a barn, and more kinds of animal in `FAnimalYard` |
| 4. Weather you feel | slower in snow, frost, season weather | done (D51): `SnowWalking`, `Temperature`, `FrostRisk` | a play test |
| 5. The field | soil gets tired, crops rot, quality matters | done (D52): `SoilFertility`, `CropRotation`, `CropGrowthPoints`, `CropRipeness`, `HarvestQuality`, `FertilizerBoost`, `CompostBin`, `SeedMaker`, `Companions`, `CropShade`, `StormDamage`, `StormShelter`, `Heatwave` | a play test |
| 5b. Left from the field | pests, giant crops | `PestSpread`, `GiantCrop` | a rule for how pests start and are cured; art and crops that cover several tiles |
| 6. The wild | trees grow back, berries, mushrooms, sap | done (D53): `TreeRegrowth`, `BerryRegrowth`, `Forage`, `Mushrooms`, `SapTap`, `CrabPot`, `FruitTree` | a play test; meshes for fruit trees, herbs and mushrooms |
| 7. Village life | friends, gifts, letters, festivals, orders | done (D54): `VillageFriends`, `Friendship`, `Gifts`, `VillageLetters`, `Mailbox`, `Festivals`, `VillageRank`, `DeliveryRequest`, `CharityTier`, `Lottery`, `ShippingStreak` | a play test |
| 7b. Left from the village | collecting sets of things for a reward | `Bundle` | what is collected and what it gives |
| 8. Workshops | flour, bread, cider, smoked fish, dried herbs | done (D55): `Mill`, `BreadOven`, `CiderPress`, `SmokeHouse`, `DryingRack`, `WineCellar` | a play test |
| 9. Buildings and the mine | upgrades, gems, clay | done (D57): `BuildingCost`, `BuildingPayment`, `BackpackUpgrade`, `OreHits`, `GemValue`, `ClayDig` | a play test |
| 10. Sky and mood | fog, fireflies, leaves, aurora | `MorningFog`, `Dew`, `Fireflies`, `LeafFall`, `Aurora`, `Rainbow`, `StarRules`, `SeasonBlend`, `Daylight`, `ShadowLength`, `LampRules`, `ChimneySmoke`, `ThunderDelay`, `WildlifeRules`, `CropSway`, `MoonPhaseName`, `CompassName` | effects and materials, judged by eye |

The text rules (`MoneyText`, `DateText`, `DayPhase` and the other 18 in `UI/`) are wired with the screen that needs them, not on their own.
`Bedtime`, `Nap`, `Swim`, `Climb`, `FallStrain`, `ToolCharge` and `Trellis` are small and join whichever batch touches the same code.

## Not to be wired

Something in the game already does their job. Wiring them too would give the farm two wallets or two energy bars.

| Rule | Already done by |
|---|---|
| `ShopCounter` | the stall (`AFarmStation`, D48) |
| `FarmBooks` | `FFarmAccounts` (D47) |
| `MineRun` | the rocks on the map, gems included (`GemRocks`, D57). It is for a mine level, which does not exist |
| `BridgeRepair` | nothing: there are no bridges |
| `Insurance` | nothing to insure: storms and frost take no gold, and paying for frozen crops would reward planting before winter |
| `AnimalBarn` | `FAnimalYard` (D50), which has the hens. Its cows can move there with batch 3b |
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
| `AuctionBid`, `StallRent` | nothing: there is nobody to bid against and no stall to rent |
| `Well` | the watering can refills at any water and overnight |
| `Chill`, `Wetness` | nothing: the farmer feels neither cold nor rain (D51) |

## Tasks that are not in `Source/` or not settled

| Task | State |
|---|---|
| 001 | a test of the pipeline, nothing to wire |
| 033 | replaced by 106 to 109 |
| 034 | a plan only, needs decisions |
| 109 | `SoilWaterWiringSpec` exists, so it looks done: confirm |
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
