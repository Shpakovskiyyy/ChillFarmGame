# ChillFarmGame: notes for Claude

## Claude, Codex and Qwen
- Claude orchestrates: design, task writing, review, integration, and anything judged by eye or touching asset tools.
- Claude owns production code: `Source/`, `Config/`, CI, the asset tools in `W:\Dev\Hunyuan3D-2\tools\`, Blender pipeline scripts, materials, docs. C++ follows `Docs/CodeStyle.md`.
- Qwen (local, free, slow) gets C++ gameplay tasks whose behaviour can be written as examples with numbers, through `/qwen-task` (`.claude/skills/qwen-task/SKILL.md`). Offer it first for such work when there is no hurry.
- Codex mostly draws concepts, and takes the coding that is urgent or needs asset scripts. Such work (a data asset class, a component following an existing one, the script that creates its assets) goes to a code brief (`- mode: code`); Claude writes the brief, reviews the diff and runs the asset script.
- Codex also takes bulky drafts that are cheap to check: concept-image scripts, Blender mesh drafts, data tables, isolated boilerplate. Drafts are written only under `Art/Generated/<TASK-ID>/`, always through `/codex-task` (`.claude/skills/codex-task/SKILL.md`), never by calling `codex` directly.
- Code in `Art/Generated/` is a draft: Claude reviews it and rewrites what it keeps into the real pipeline. Nothing outside it may depend on it.
- To save Claude limits, offer Codex for a first-pass review of uncommitted changes (`run-codex.ps1 -Review`) and for broad read-only analysis or log triage (`-Ask`). Verify what you act on.
- Art drafts are judged by the user and corrected by Codex (`-FixNotes`), not polished by Claude.
- Builds and tests go to the `tester` agent; `.claude/scripts/ue-build.ps1` is the model-free editor build that code briefs verify with.
- Imports with a finished Unreal Python script need no model: `.claude/scripts/ue-import.ps1 -Script <file>`. Close the editor first.
- `TASKS.md` is the Codex and Qwen queue on disk; Trello stays the project tracker.

## Git
- `development` is the everyday branch; `main` gets merges at playable milestones. `TerrainGenerationMVP` is retired.
- Small fixes go straight to `development`, one focused commit each. Use a short feature branch for work that takes several days, is risky, touches many assets or is delegated.
- `.uasset` and `.umap` cannot be merged: never change the same asset on two branches.
- Offer a commit when a task is accepted.
