# Plan: Gameplay Ability System for the farmer

Status 2026-12-16: design only, nothing built. Read against the project code and the UE 5.8 plugin source; not compiled.
Trello: https://trello.com/c/4UkyUduK

## Goal

Energy, speed, buffs, debuffs and tool actions go through Unreal's Gameplay Ability System (GAS), so that
food, tiredness, weather and gear can all change the same values without knowing about each other.
It goes in before the other farmer rules are wired, so they are wired once.

**First version plays the same as today**, with one addition: the *Tired* debuff.

## What goes in and what stays out

| In GAS | Why |
|---|---|
| Energy, maximum energy | Spent by actions, changed by food, sleep and debuffs |
| Energy cost multiplier, move speed multiplier | Several sources change one value: Tired, snow, load, food |
| Tool actions (till, water, plant, harvest; later chop, mine, fish) | Cost, conditions and blocking in one place |
| Timed and lasting effects | What GAS is for |

| Out of GAS | Where it lives |
|---|---|
| Money | `FWallet` in `UFarmerComponent` (economy card) |
| Inventory, selected tool | `UFarmerComponent`, as now |
| Tool wear, tool level, water in the can | State of one item, not of the farmer |
| Experience | One number that only grows; `Experience::LevelFor` reads it |
| Crops, tiles, shops, weather | Their own systems. They may *apply* an effect to the farmer, never hold one |

## Structure

```
AChillFarmGamePlayerController          owner: stays for the whole game
  ├─ UAbilitySystemComponent            effects, tags, abilities
  ├─ UFarmerAttributeSet                Energy, MaxEnergy, EnergyCostMultiplier, MoveSpeedMultiplier
  └─ UFarmerComponent                   the front door, same public functions as today
AChillFarmGameCharacter                 avatar: the body, may come and go
```

### G1. The system lives on the controller, the pawn is the avatar

`UFarmerComponent` already lives there because pawns come and go, and the save restores the farmer *before* the
pawn spawns (`LoadOnStart`). On the pawn, the loaded energy would have nowhere to go.

- The attribute set is a default subobject of the **controller**. GAS finds sets by looking for objects whose outer is
  the owner actor; inside `UFarmerComponent` it would not be found.
- `InitAbilityActorInfo(Controller, Pawn)` runs on possess, and again with no pawn on unpossess.
- Both the controller and the character implement `IAbilitySystemInterface`. The character forwards to its controller,
  so a trap, a campfire or a villager can target the body.
- This assumes one local player. Co-op would want it on the player state; see the open questions.

### G2. `UFarmerComponent` stays the front door

The HUD, the stations, the tile wheel and the save call `GetEnergy`, `GetMaxEnergy`, `GetEnergyCost`, `CanAfford`
and `RefillEnergy`. These keep their names and read from GAS inside, so none of those callers change.
`SpendEnergy` goes away once the ability pays (stage 5).

The tuning values (`MaxEnergy`, `TillCost` and the rest) stay on the component as starting values. Neither
`BP_CFG_PlayerController` nor `BP_CFG_Character` overrides them today.

### G3. Attributes

| Attribute | Base | Limits | Saved |
|---|---|---|---|
| `Energy` | 100 | 0 to `MaxEnergy` | yes, in the existing `FSavedFarmer::Energy` |
| `MaxEnergy` | 100 | at least 1 | no |
| `EnergyCostMultiplier` | 1 | 0 to 10 | no, effects rebuild it |
| `MoveSpeedMultiplier` | 1 | 0.1 to 3 | no, effects rebuild it |

- `Energy` is only changed by instant effects. Limits are applied in both `PreAttributeChange` (the current value) and
  `PreAttributeBaseChange` (the base value); one of them alone lets the base drift past the limit.
- When `MaxEnergy` falls below `Energy`, `Energy` comes down to it.
- Multipliers use the `MultiplyCompound` operation. The ordinary multiply *adds* its factors: two slowdowns of
  0.9 and 0.8 would give 0.7, not 0.72.
- The character listens for `MoveSpeedMultiplier` and sets `MaxWalkSpeed` to its starting value times that. Snow, carried
  load and sprint later change this attribute and never touch `MaxWalkSpeed`.

### G4. One rule decides what an action costs

A pure function, `FarmerRules::GetEnergyCost(Base, Multiplier)`: base times multiplier, rounded to the nearest whole
number (halves go up), never below 1 unless the base is 0. Whole numbers keep the wheel's label and the energy taken the same.

| Action | Base | Normal | Tired (x1.25) |
|---|---|---|---|
| Till | 4 | 4 | 5 |
| Water | 2 | 2 | 3 |
| Plant | 1 | 1 | 1 |
| Harvest | 1 | 1 | 1 |

The wheel, the "too tired" check and the ability all use it. The ability overrides `CheckCost` and `ApplyCost`.

> **Trap:** GAS's own `CheckCost` builds a fresh spec from the cost effect and never sees a value set by the caller.
> It would read the cost as 0, log an error and always allow the action. Hence the override.

### G5. Effects last in farm time

GAS counts world seconds. A farm day is 600 real seconds for 20 clock hours (6:00 to 2:00), so one clock hour is 30 s.
The clock and GAS both follow pause and the wheel's slow motion, so they stay together, except when the player
sleeps: the clock jumps and GAS does not notice. So a farmer effect (`UFarmerEffect`) has a length in hours, turned into
seconds when it is applied, and the night ends every one of them.

Effects that last several nights (an illness) are left until something needs them: an infinite effect with one stack per
night left, which the night takes one from.

With the clock stopped (`CFG.Farming.DayLengthSeconds 0`), hours convert as if the day were 600 s.

### G6. The night, in order

`UFarmerComponent::RunNight`, called from `OnNight`. The clock still shows bedtime at that point and the autosave has
not run yet, so the save holds the finished result.

1. The shipping bin pays out, as now.
2. Every farmer effect ends.
3. Energy is refilled by an instant effect.
4. If the clock ran out (2:00) instead of the farmer going to bed, apply **Tired**. At this point `GetTimeOfDay01()` is
   still the bedtime: 1 means the clock ran out.

**Tired:** energy costs x1.25 and speed x0.9, for 6 clock hours (until noon). It proves a timed debuff, two modifiers,
a tag and saving, all at once.

`Stamina::GetMorningStamina` already says a late bedtime gives 75 or 50 energy. The first version keeps the full refill;
see the open questions.

### G7. One shared ability class, one small child per farm action

`UFarmerAbility` is the base: it holds the cost override and finds the farmer and the pawn. `UFarmActionAbility`
holds the steps all four farm actions share. Till, water, plant and harvest are children that only set their action and tags.
Chopping, mining and fishing get their own classes when they exist.

> **Trap:** one class that learns its action from the trigger cannot price itself. GAS checks the cost before the ability
> starts, and neither `CanActivateAbility` nor `CheckCost` receives the trigger's data.

Input does not change. `PerformFarmAction` stays the one entrance for the tool and the tile wheel:

1. The controller checks reach and the tile's rules, as now, and shows "Too tired" when `CanAfford` says no.
2. It triggers that action's ability with the tile and the slot, carried in a small target data struct.
3. The ability does the tile or crop work. That code moves out of the controller into `FarmActions::Execute`.
4. Only if the work succeeded, the ability commits its cost, plays the action clip and ends. Otherwise it cancels.
   Today nothing is paid when the work fails, and that must stay so.

Triggering only reports that the ability *started*. The ability keeps the result of its last run, and
`PerformFarmAction` returns that.

**Animation:** `UFarmerAnimInstance::PlayFarmAction` stays the only thing that plays action clips, including stopping
them when the farmer walks off. The GAS montage tasks are not used yet. They come in when the work should land on the hit
frame, and then the ability takes over the clip completely.

### G8. Tags and effects are C++

Native tags in one file, so they are checked at compile time:

| Tag | Meaning |
|---|---|
| `State.Tired` | Granted while Tired; the HUD icon and animation can read it |
| `Ability.Farm.Till`, `.Water`, `.Plant`, `.Harvest` | Names an action. An effect can block one |
| `Data.Energy` | The amount an energy change adds, filled in by code |

What ends at night and what is saved needs no tag: it is every effect that derives from `UFarmerEffect`.

The core effects are C++ classes: `UFarmerEnergyEffect`, one instant effect for costs, sleep and later food, and
`UFarmerEffect_Tired`. They are readable in a diff, in line with D40. Food and other content
effects can be Blueprint children later.

> **Trap:** in an effect's constructor, `AddComponent` and `FindOrAddComponent` assert, because they create an unnamed
> object. Use `CreateDefaultSubobject` and add the result to `GEComponents`.

> **Trap:** an effect collects its components' tags in `PostLoad`, which a C++ class's default object should not be relied on
> to run. Set granted tags in the constructor with `SetAndApplyTargetTagChanges`, which also fills the effect's own list. Stage 6 tests it.

### G9. Saving

GAS does not save anything itself. `FSavedFarmer` gains one array, `Effects`, of:

| Field | Holds |
|---|---|
| `Effect` | Class path (`FSoftClassPath`) |
| `HoursLeft` | Clock hours, not seconds, so a changed day length does not matter |

- Every `UFarmerEffect` is written. Such an effect is fully described by its class and time; it may not depend on other
  amounts filled in by code.
- Load order: remove every effect, apply the saved ones, then set `Energy`. The other way round, a saved effect that raises
  `MaxEnergy` would come too late and the energy would be cut.
- Old saves have an empty array and load as before. No version bump: the fields are tagged properties.
- An effect class that no longer exists is skipped and logged, like a missing crop.

## Stages

Each stage builds, passes its specs and can be committed on its own.

| # | Stage | Done when | Who |
|---|---|---|---|
| 1 | Pure rules: `GetEnergyCost`, clock hours to seconds and back, with specs | The table in G4 passes; 6 hours is 180 s at a 600 s day | Qwen |
| 2 | Plugin on (`.uproject`), `GameplayAbilities`, `GameplayTags`, `GameplayTasks` in `Build.cs`, native tags, the component on the controller, actor info on possess | Editor **and** game targets build; `showdebug abilitysystem` shows the farmer | Sonnet |
| 3 | Test harness: a temporary game world with an owner actor, the ability system and the farmer | One spec applies a 10 s effect, advances the world and sees it end | Sonnet |
| 4 | Attributes behind `UFarmerComponent`; cost and refill as instant effects | Play is unchanged; energy specs moved to the harness; old saves load | Sonnet |
| 5 | Farm action ability, till first, then the other three; `FarmActions::Execute` moved out of the controller | Failed work costs nothing; the wheel and the tool both work; `SpendEnergy` is gone | Sonnet, Opus reviews |
| 6 | Night order, Tired, effects in the save, move speed on the character | The farmer has `State.Tired` after it is applied. Run the clock out, wake Tired, quit, load: still Tired with the same time left | Sonnet |

1 and 2 are independent. 3 needs 2; 4 needs 1 and 3; 5 and 6 need 4.

**Why the harness comes first:** `FarmerSpec` makes a bare `NewObject<UFarmerComponent>()` with no actor or world. GAS
asserts without an owner actor and reads the world's clock for timed effects. The inventory and money specs can stay as they are;
every energy spec has to move. It goes in its own file, since `TileTestUtils.h` has uncommitted regions changes.

Not in this plan: gameplay cues, cooldowns, effect icons in the HUD, food items, prediction and replication.

## What the next cards get from this

| Rule | Becomes |
|---|---|
| `SnowWalking` | A lasting effect on `MoveSpeedMultiplier`, like the load's `UFarmerSpeedEffect` |
| `CarryLoad` | Done (D46) |
| Food (`Stamina::Eat`) | An instant energy effect, plus an optional effect that lasts hours |
| `Stamina::Spend` | Deleted: GAS replaces it. `Stamina::Max` stays as the scale of `GetMorningStamina` |
| `ToolWear`, `WateringCan`, `ToolArea`, `ToolUpgrade` | Done (D46): read and spent inside the farm action ability |
| `Sprint` | Done (D46) with the default below |

## Risks

- **Two owners of energy.** For the length of stage 4 the old float and the attribute both exist. The float is deleted in the same
  commit that adds the attribute.
- **The wrong mesh.** GAS takes the first skeletal mesh it finds on the pawn, and the farmer also wears a backpack mesh. It does
  not matter while `PlayFarmAction` plays the clips; check it when GAS montages come in.
- **Size.** GAS is a lot of machinery for four attributes. It pays off only if effects really arrive, so food or weather effects
  should follow soon.

## Open questions

| Question | If you don't mind either way |
|---|---|
| Is co-op ever planned? It moves the system to the player state and is cheap only now. | No: controller |
| Does sprinting use the day's energy? The `Sprint` rule also *recovers* 2 energy a second when not sprinting, which would refill the whole day's energy in 50 s. | Sprinting drains slowly, nothing recovers |
| Should a late bedtime give less energy (75 or 50), as `GetMorningStamina` says? | Yes, done (D46) |
| Is Tired only for running out the clock? | Yes |
