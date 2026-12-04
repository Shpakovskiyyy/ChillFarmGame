# ChillFarmGame: notes for Claude

## Claude and Codex
- Claude writes all production code: `Source/`, `Config/`, CI, the asset tools in `W:\Dev\Hunyuan3D-2\tools\`, Blender pipeline scripts, materials, docs.
- OpenAI Codex is an optional, sandboxed worker for bulky drafts that are cheap to check: concept-image scripts, Blender mesh drafts, data tables, isolated boilerplate. Drafts are written only under `Art/Generated/<TASK-ID>/`, always through `/codex-task` (`.claude/skills/codex-task/SKILL.md`), never by calling `codex` directly.
- Code in `Art/Generated/` is a draft: Claude reviews it and rewrites what it keeps into the real pipeline. Nothing outside it may depend on it.
- To save Claude limits, offer Codex for a first-pass review of uncommitted changes (`run-codex.ps1 -Review`) and for broad read-only analysis or log triage (`-Ask`). Verify what you act on.
- Art drafts are judged by the user and corrected by Codex (`-FixNotes`), not polished by Claude.
- Builds and tests go to the `tester` agent.
- `TASKS.md` is the Codex queue on disk; Trello stays the project tracker.
