# Village slice: what it needs

Written 2026-12-20. The goal is one finished feature from end to end, to learn what "finished" costs.

## Done means

On a new 1024 world you follow a road from your farm to a village. Buildings and a well stand there. Villagers are
where their day puts them. You buy seeds at the seed stall while it is open, the money comes off, the seeds appear
in your inventory, and everything is still right after saving and loading.

To keep it small: **one working shop** (the seed stall), three villagers, no dialogue, no interiors, no quests.
The general store, smithy and feed store are closed buildings for now.

## What exists

| Piece | State |
|---|---|
| Village places | In the game. The Villages pass picks tiles (at least 2 per map); nothing is put there and nothing reads them but the pass. |
| Building layout (QWEN-187) | In the project, specs pass. Not called by the game. |
| Villager schedule (QWEN-188) | In the project, specs pass. Not called by the game. |
| Shop counter (QWEN-189) | In the project, specs pass. Not called by the game. |
| Shop hours, stock, price, friendship, birthdays | In the project, not called by the game. |
| Farm stations | In the game: shipping bin, seed stall and bed, usable actors. The pattern for a village stall. |
| Structure and villager concepts (T-047, T-048, T-050) | Waiting for your verdict. |

## Gaps the current tasks do not cover

1. **Room is mostly fine** (measured 2026-12-20: seeds 1–12 at 1024, 48 villages). All 48 fit the four shops. 2 got
   fewer houses than asked (0 and 1 of 3). 29 have no noticeboard: its fixed tile, two east of the well, is often
   not buildable (cause not checked). Trees and rocks were not counted.
2. **Trees and decorations** would grow through the buildings. The Resources pass and the world filling do not know
   about villages.
3. **No road reaches a village.** Roads are laid before villages are picked.
4. **Money is held twice.** The shop counter pays from `FWallet`; the game keeps `UFarmerComponent`'s own money.
5. **A purchase gives nothing.** The shop counter takes gold but puts no item in the inventory, and its items are
   names while the inventory is keyed by crop type.
6. **No villagers in the world.** There is no character class, placement or movement for them.

## Work, in order

| # | Work | Who | Depends on |
|---|---|---|---|
| 1 | Review and apply 187, 188, 189; run their specs | done 2026-12-20 | |
| 2 | Count how many buildings fit across 12 seeds | done 2026-12-20; the picker stays as it is | 1 |
| 3 | Village subsystem: lay out each village on load, mark its tiles occupied | Qwen | 2 |
| 4 | Keep resources and decorations out of buildings, doorways and the tiles around the well | Qwen (resources), Claude (world filling) | 3 |
| 5 | Road from the road network to each village | Claude (touches generation and its version) | 3 |
| 6 | Place plain box buildings, sized to their footprints | Claude | 3 |
| 7 | Village seed stall: hours, price, one money, seeds into the inventory | Qwen | 3, 6 |
| 8 | Save the shop's daily spend | Qwen | 7 |
| 9 | Villagers as placeholder mannequins that stand where the schedule says | Qwen (where), Claude (actor) | 3 |
| 10 | **Play it with placeholders and judge it** | you | 4–9 |
| 11 | Models: well, seed stall, four shop buildings, house | Claude (Hunyuan, Blender); Codex concepts | your concept verdict |
| 12 | Villager models and idle and walk animation: store keeper, seed seller, blacksmith | Claude, Codex concepts | your design approval |
| 13 | Shop sign or price prompt on the HUD, open and closed state | Claude | 7 |
| 14 | Final pass on 1024 worlds: walking, collision, frame rate, save and load | Claude, then you | all |

Hooking the village subsystem in (at review of step 3): pass it the map as generated, before the save is applied,
and mark tiles only after the save has hashed the generated map, or every save looks like a different map.

Steps 11 and 12 can start as soon as the concepts are approved; they do not wait for step 10. The model tools and
Qwen both load the PC heavily, so they take turns.

## Qwen tasks from 200 on

Each needs its examples with numbers before it is queued:

- QWEN-200: village subsystem (step 3).
- QWEN-201: resources stay off doorways and the tiles around the well (step 4).
- QWEN-202: village seed stall purchase (step 7).
- QWEN-203: save the shop counter (step 8).
- QWEN-204: which villager stands on which tile at a given day and hour (step 9).

## Your decisions

Decided 2026-12-20: one working shop, the seed stall. Trees, rocks and bushes may stand in villages and towns.
Placeholder buildings are plain boxes.

1. Your verdict on the waiting concept sheets (T-047, T-048, T-050).
