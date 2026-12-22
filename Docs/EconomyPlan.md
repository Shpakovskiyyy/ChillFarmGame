# Plan: wiring the economy rules into the game

Status 2026-12-17: design only, nothing built or compiled. Read against `regions-four` (9cc16fb), the code on
`FarmerGAS` (8dd41dc) and the uncommitted save work on `claude/save-generation-versioning-1610ee`.
Trello: https://trello.com/c/Ui7GYmhw

## Goal

Prices that react to what is sold, a stall with seasons and sales, a bank, a season tax and earnings milestones, all
built from the rules that already exist. It lands before villages, so a village shop only has to bring its own data.

**Start after `FarmerGAS` and the save branch are merged.** Both change `UFarmerComponent`, `FSavedFarmer` or
`UFarmSaveSubsystem::Apply`, the same places this plan touches.

## Who owns what

| State | Owner | Saved in |
|---|---|---|
| Gold (`FWallet`) | `FFarmAccounts` in `UFarmerComponent` | `FSavedFarmer::Money`, as now |
| Savings balance, loan debt | `FFarmAccounts` | `FSavedFarmer`, new fields |
| Earnings per day (`FEarningsLedger`) | `FFarmAccounts` | `FSavedFarmer`, new field |
| Units sold recently, per crop | `UShippingSubsystem`, next to the bin | `UFarmSaveGame`, new field |
| What the last night did (`FNightReport`) | `UFarmerComponent`; it contains today's payout, and `GetLastNightPayout` stays | no |
| A shop's goods and hours | `AFarmStation` properties | no, level data |

These are worked out when needed, never stored: today's stock, sale and opening hours, days left in the season, total
earned, milestones reached, profit per day.

### E1. One plain struct holds everything that is money

`FFarmAccounts` (`Farmer/FarmAccounts.h`) has the wallet, savings, debt and ledger. Every move between them is one of its
functions: `Deposit`, `Withdraw`, `Borrow`, `Repay`, `RunNight` (night steps 3, 4 and 6) and `PayTax` (step 5). Each does all of its
work or none.

- It knows no world, actor or ability system, so its specs need no GAS test world.
- `UFarmerComponent` stays the front door. `GetMoney`, `AddMoney` and `TrySpend` keep their names, so the HUD, stations
  and most specs do not change.
- A separate economy subsystem was rejected: it would need its own `OnNight` listener, and listeners of one
  delegate have no guaranteed order. The night needs one.

### E2. The market belongs to the shipping bin

`UShippingSubsystem` gets `RecentlySold`, an `FFarmInventory` of produce. Reusing that type also reuses its save
functions, including dropping crops that no longer exist.

## The night, in order

`UDayCycleSubsystem::StartNextDay` does not change: crops, neglect, drying, `OnNight`, day number up, `OnDayStarted`
(autosave, morning summary). All of this plan happens inside `UFarmerComponent::RunNight`, which also gets the day
that is ending.

1. **Sell the bin** at market prices, unit by unit. Add the units to `RecentlySold`.
2. **Market recovers** by one day (`MarketPrice::Recover`). After the sale, so the price shown in the day is the price paid.
3. **Pay in:** the total goes to the wallet and to the ledger, under the ending day.
4. **Savings interest**, only when there is no debt (see the traps).
5. **Season end**, when `SeasonEnd::DaysLeft(Day)` is 0: income tax on the ledger's last 28 days. After step 3, so the last
   day's sale counts.
6. **Milestones:** compare `GetReached` for the total before and after step 3.
7. **The farmer**, as on `FarmerGAS`: effects end, energy refills, Tired if the clock ran out.

The autosave runs afterwards, so a load never repeats a night.

**Worked example (a spec case).** The night of day 28: wallet 500, savings 2,000, no debt, 2,000 earned this season, 30
carrots in the bin at 25, none sold recently.

| Step | Result |
|---|---|
| Sell | 10 x 25 + 10 x 24 + 10 x 23 = 720 |
| Market | 30 sold, 20 remembered tomorrow |
| Wallet | 1,220 |
| Interest | 20, savings 2,020 |
| Tax on 2,720 | 10% of 1,720 = 172, wallet 1,048 |
| Milestones | total 2,000 to 2,720: none new, next is 5,000 |

## Prices

**Selling.** New `MarketPrice::GetBatchValue(Base, RecentlySold, Count)` adds up `GetPrice` for each unit as the count
climbs. Pricing the whole batch at the opening price would let 500 carrots sell at full price in one night.
The bin's value and the "Ship" choices use it too, counting what is already in the bin.

**Buying.** New `ShopPrice::Get(Base, Day, Hearts)`: the sale first, then friendship, per seed, then times the count.
10g on day 7 with 5 hearts: 8, then 7. Hearts are 0 until villagers exist.

**Stock.** The stall makes `FShopItem`s from its `UCropType`s (`Seasons` becomes the mask, an empty list means all year) and
shows what `ShopStock::GetStock` returns. `UCropType` stays the only place with prices.

**Hints on a seed:** gold per day, from `ProfitPerDay` with `SellPrice x HarvestYield`; and "Not ripe before the season
ends" when `SeasonEnd::CanFinish` says no (see the traps) and the crop does not grow in the next season. It is a hint, never a block.
Leave gold per day out for crops that regrow: the rule assumes one harvest.

## Savings, loans and tax

- The bank is a fourth station kind, `Bank`, added at the end of `EFarmStationKind` and last in the game mode's placement
  list, so the other three stay where they are. A level with hand-placed stations needs its own bank placed too: the game mode then adds none.
  Its wheel: deposit 100 or all, withdraw 100 or all, borrow 1,000 or 5,000,
  repay all it can. Its panel: savings, debt, this season's income and the tax so far.
- Only shipped produce counts as earnings (later also deliveries). Loans, withdrawals and interest do not.
- Tax takes from the wallet down to 100g, then from savings. What is still missing is forgiven. It never becomes debt: a farmer
  with no gold, no seeds and a debt could not borrow either, and would be stuck.

## Save additions

| Where | Field | Missing in an old save |
|---|---|---|
| `FSavedFarmer` | `int32 Savings = 0` | 0 |
| `FSavedFarmer` | `int32 Debt = 0` | 0 |
| `FSavedFarmer` | `TArray<FSavedEarning> Earnings` (`Day`, `Amount`), sorted by day | empty: earnings and milestones count from 0 |
| `UFarmSaveGame` | `TArray<FSavedItemStack> RecentlySold` | empty: full prices |

- Only new tagged fields, so **no version bump**, and nothing depends on tiles or the map hash. A save carried over to
  a changed map keeps its economy.
- `Money` keeps its name and its -1 for very old saves.
- `RestoreFrom` always sets the new values, also to 0, or loading an old save mid-play would keep today's debt.
  It limits gold to 0..`GoldCap`, and savings and debt to 0 or more.
- The ledger keeps every day: 112 small entries a year. The total earned is summed from it, so the two cannot disagree.

## Traps in the existing rules

| Trap | What the wiring does |
|---|---|
| **The sale is always on the closed day.** Sales fall on days 7, 14, 21; `FShopHours` closes weekday 6, which is the same days. | The farm stall never closes. Village shops close on another day (question 2). |
| **A loan is free money.** 5,000 borrowed costs 500 once, but earns 50 a night in savings: paid off after 10 nights, then profit. | No interest while in debt. |
| `CanFinish` is a day too strict: the night of the planting day already counts, so a 1-night crop planted on day 28 does finish. | Ask it with `GetDaysToRipe() - 1`. |
| `FWallet::Spend(0)` fails; `TrySpend(0)` succeeds today. | `TrySpend` keeps accepting 0. |
| `Loan::Borrow` adds to a plain number and can pass `GoldCap`. | Borrow into a local 0, then `Wallet.Earn` it. |
| `GetStock` drops items with price 0. | A free seed disappears from the stall; none exists today. |
| With the clock stopped (`DayLengthSeconds 0`) it is always 6:00, so a shop opening at 9:00 never opens. | Count shops as open while the clock is stopped. |
| The morning summary works out each line as price x count. | `FShippingPayout` keeps the gold per stack and the summary reads it. |

## Stages

Each builds, passes its specs and can be committed alone.

| # | Stage | Done when | Who |
|---|---|---|---|
| 1 | Pure additions: `MarketPrice::GetBatchValue`, `ShopPrice::Get` | 30 at 25 gives 720; 10 then 20 gives the same; 10g, day 7, 5 hearts gives 7 | Qwen |
| 2 | `FFarmAccounts` with all its moves and its night, not wired | The worked example from "Wallet" on, the spec calling `RunNight` and then `PayTax`; no interest in debt; tax leaves 100g and forgives the rest | Qwen |
| 3 | The component holds `FFarmAccounts` instead of `Money` | Play is unchanged; old saves load; `TrySpend(0)` still works | Sonnet |
| 4 | Night with the day number, ledger, milestones, `FNightReport`, `Earnings` in the save | The summary shows a new milestone once; the ledger survives save and load; an old save starts empty | Sonnet |
| 5 | Market prices in the bin, `RecentlySold` in the save | The value shown equals the gold paid; the price recovers after quiet days, also across a load | Sonnet |
| 6 | Stall: stock by season, sale days, hints, and hours (always open here) | Day 7 is 20% off; a summer seed is missing in spring; a test shop with hours is closed at 18:00 | Sonnet |
| 7 | Bank station with savings and loans, interest at night, `Savings` and `Debt` in the save | Deposit, sleep, load: balance right; a second loan is refused; the other stations did not move | Sonnet |
| 8 | Tax at the season's end, a warning on the bed on the last day | The full worked example, through the component | Sonnet |

1 and 2 are independent. 3 needs 2; 4 needs 3; 5 needs 1 and 4; 6 needs 1 and 3; 7 and 8 need 4, and 8 comes after 7 because it also
takes from savings. The game's night does not call `PayTax` before stage 8. Interest is 0 until stage 7, because nothing can be
deposited.

`FShopHours` becomes a `USTRUCT` in stage 6, so a station can edit it. When this is accepted, record it in `Architecture.md`
as the next free decision (D43 and D44 are taken by the two branches).

Not in this plan: villagers, hearts, delivery requests, tool upgrade prices, `HarvestQuality` prices, final art for the bank.

## Open questions

| # | Question | If you don't mind either way |
|---|---|---|
| 1 | Does a chill game want income tax? It is the last stage, so it can be dropped alone. | Yes: the first 1,000 a season is free and it can never ruin you |
| 2 | Which day do village shops close? It cannot be the sale day. | The third day of each week (weekday 2) |
| 3 | Where is the bank before villages exist? | A box in the farm's station row; it moves to a village later |
| 4 | Must a loan be paid back by a date? The rule has none. | No: debt only stops savings interest and new loans |
| 5 | Do milestones give something, or only a message? | A message in the morning summary |
| 6 | Should the farm stall have opening hours? | No, always open; only village shops close |
| 7 | Selling about 10 of one crop a day keeps its price full. Is that the right size for your fields? | Keep it, and judge after playing stage 5 |
