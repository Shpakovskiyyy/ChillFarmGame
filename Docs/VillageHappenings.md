# Small scenes in the village

Things that happen to the farmer and the villagers without a quest: the note on the farmer's back, a hat in the wind, two who cannot agree. In code they are *happenings* (`VillageHappenings`); the console calls them events. Why they work as they do: D130 to D132 in `Architecture.md`.

## What there is

| Id | What happens | What the farmer can do |
| --- | --- | --- |
| `KickMe` | A friend or a joker says good day, pats the farmer's back and leaves a note there. Only the player can see it. | Walk away before the pat |
| `NoteSmile`, `NoteWhisper`, `NoteInnocent` | Others smile, whisper or look very innocent, and explain nothing. | |
| `NoteKick` | On some days somebody does what the note asks: a stumble. | |
| `NotePeel` | On most days somebody kind takes it off. Otherwise it is gone in the morning. | Stand still |
| `RunawayHat` | The wind takes a hat three times. | Catch it, or watch |
| `DroppedPurse` | Somebody loses a purse and walks on. | Leave it, keep it, or bring it back the same day |
| `PurseSearch`, `PurseBack` | The owner looks for it; the offer to give it back is on their wheel. | |
| `SettleThis` | Two make the farmer their judge. | Take a side, agree with both, or walk off |
| `Rehearsal` | Somebody who writes poems in secret says one to the well. | Keep away and hear all of it |
| `WellStare` | One looks into the well, then two, then three. | Stand with them |
| `WalkHome` | Somebody who fears the dark would like company. | Walk with them: they stop when the farmer does |
| `Rumour` | Something small about the farmer grows from mouth to mouth. | Tell the truth, or add to it |
| `Applause` | Somebody has finished something, and it has nothing to do with the farmer. | Clap |
| `Race` | First to the well. | Run, or not |
| `Hiccups`, `Hic` | Somebody has the hiccups all day. | Run at them |
| `HoldStill` | Something has sat down on the farmer. | Do nothing at all |

Left out, for being weak or a copy of another: somebody who follows the farmer, a staring contest, "hold this for me", a wrong greeting, a lost coin, spare bread.

## Adding one

1. **The scene** goes into `VillageHappeningBook.cpp`: when it can begin, its roles, its steps. A step lists what is done once (`Effects`), where everybody goes (`Acts`), what is said (`Cues`), what the farmer can choose (`Offers`) and where it goes on (`Exits`, the first true one). A step without a true exit ends after `Seconds`, and the scene comes to nothing.
2. **The lines** go into `VillageHappeningLines.cpp`, by scene and cue. At least two per cue, or one per theme, that anybody can say; then some for a trait or a past. No more than 80 letters, no full stop.
3. **What is said later** goes into `VillagerLines.cpp` and `VillageChatLines.cpp`, with a `Topic`: the scene, its ending, and the speaker's part in it.
4. **Never change** the id of a scene, an ending or a line that was in a build: saves keep them.
5. **Run the specs** `VillageHappenings` and `VillageHappeningRun`. They check every scene in the book: steps that lead somewhere, lines for every cue, a cast in most villages, and that it ends whatever the farmer does.

Rules of taste: nothing cruel, nothing that costs the farmer real progress, and no two with the same shape. For the note: no line, message, sound or journal entry may give it away, also not later. A spec looks for the words.

## Trying one

| Command | What it does |
| --- | --- |
| `CFG.Village.Events` | What could happen now and with whom, why the others cannot, today's marks and what is over |
| `CFG.Village.Event Name` | Starts one, whatever the day, the hour and the weather. Enough people have to be outside and near, with no river between them and the farmer |
| `CFG.Village.EventAnswer N` | Takes the N-th offer, as from the wheel |
| `CFG.Village.EventStop` | Ends the one that is running |
| `CFG.Village.EventGo [N]` | Puts the farmer where the scene is: on what lies there, or beside whoever has an offer or plays first in it. With a number, beside that villager |
| `CFG.Village.EventLook` | Turns the shoulder view to whoever has an offer |
| `CFG.Village.EventAim N` | Pushes the right stick to the N-th offer on the open wheel, which `Input.+key RightMouseButton` holds open |
| `CFG.Village.EventClear` | Forgets all of them |
| `CFG.Village.EventShots 1` | A screenshot at every step |

`CFG.Village.SetTime 5 12` and `CFG.Village.GoToWell` make a good start.
