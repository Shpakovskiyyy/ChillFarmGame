# Village slice: what it needs

Written 2026-12-20. The goal is one finished feature from end to end, to learn what "finished" costs.

## Done means

On a new 1024 world you follow a road from your farm to a village. Buildings and a well stand there. Villagers are
where their day puts them. You buy seeds at the seed stall while it is open, the money comes off, the seeds appear
in your inventory, and everything is still right after saving and loading.

To keep it small: **one working shop** (the seed stall), three villagers, no dialogue, no interiors, no quests.
The general store, smithy and feed store are closed buildings for now.

## State (2026-12-22)

Built with placeholders; how it works is D48 in `Docs/Architecture.md`. Two things differ from the first plan:
the stall is a farm station with opening hours, so `FShopCounter` and its save (step 8) are not needed, and one
village now stands near the farm.

| # | Work | State |
|---|---|---|
| 1–3 | Rules reviewed, room measured, villages laid out on load | done |
| 4 | Resources stay off buildings, doors and the ring around the well | done; grass decoration may still grow at doors |
| 5 | A road from the farm to each village | done |
| 6 | Box buildings | done |
| 7 | Seed stall: hours, price, one money, seeds into the inventory | done |
| 8 | Save the shop's daily spend | not needed |
| 9 | Three villagers standing where the schedule says | done; they walk between their places (D68), and there are six since D72 |
| 10 | **Play it with placeholders and judge it** | you |
| 11 | Models: well, seed stall, four shop buildings, house | your concept verdict |
| 12 | Villager models, idle and walk: store keeper, seed seller, blacksmith | your design approval |
| 13 | Shop sign or price prompt on the HUD, open and closed state | to do |
| 14 | Final pass on 1024 worlds: walking, collision, frame rate, save and load | to do |

Steps 11 and 12 can start as soon as the concepts are approved. The model tools and Qwen both load the PC heavily,
so they take turns.

## Your decisions

Decided 2026-12-20: one working shop, the seed stall. Trees, rocks and bushes may stand in villages and towns.
Placeholder buildings are plain boxes.

1. Your verdict on the waiting concept sheets (T-047, T-048, T-050).
