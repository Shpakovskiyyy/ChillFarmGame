# TASK: <TASK-ID> <one-line goal>

<!-- Copy to .claude/handoff/<TASK-ID>/TASK.md and fill in. Write in plain words; the model sees this whole file.
     Keep it small: one class or one set of rules plus its spec. -->

## Config (parsed)
- spec: <automation spec to run, e.g. ChillFarmGame.Farming.Sprinklers>
- acceptance_spec: <Source/ChillFarmGame/Tests/NameAcceptanceSpec.cpp | none>
- plan_first: yes
- max_rounds: 6
- max_hours: 4
- effort: medium
- fix_effort: low
- max_effort: high
- max_consults: 3

## Goal
<What the player or the game can do when this exists. Two or three sentences.>

## Copy the pattern of
- <3-4 existing files, e.g. Source/ChillFarmGame/Crops/CropSubsystem.cpp>

## My design decisions
<Everything you already know you want. If you don't know yet, leave it: the plan phase asks you.>
- <e.g. "plus shape means a cross, no diagonals">

## Examples that must hold
<Concrete cases in plain words, with numbers you worked out yourself. They become the acceptance spec,
which the model cannot change once you approve the plan.>
- <e.g. "a radius-1 square at (0,0) on a 4x4 grid covers 4 tiles">

## Out of scope
- <e.g. "no saving, no meshes, no UI">
