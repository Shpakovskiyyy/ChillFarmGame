---
name: codex-task
description: Use OpenAI Codex (ChatGPT plan) to save Claude limits - sandboxed drafts (2D concepts, Blender mesh drafts, data tables, isolated boilerplate), a read-only first-pass code review, a read-only codebase analysis, or a bounded C++ and Unreal asset task. Use when the user says /codex-task, "send this to Codex", asks for a Codex review, or asks to work the TASKS.md queue.
---

# /codex-task [TASK-ID | description | review | ask <question>]

Claude owns all engineering and reviews what Codex writes. Keep your context small: pass paths, never paste briefs, logs or whole drafts into the chat. Run the script in the background (a run can take many minutes).

`$run = 'pwsh -NoProfile -File .claude/scripts/run-codex.ps1'`

## Read-only (no queue row, no Trello card)

- Review of uncommitted work: `$run -Review [-Base <ref>] [-Focus "<what>"]`
- Analysis or log triage: `$run -Ask "<one self-contained question, with paths>"`

Verify each finding you act on against the code before fixing it. Do not re-review what Codex already covered.

## Code briefs (C++ and Unreal assets)

For well-bounded work with an existing pattern to copy: a data asset or other class, a spec, a change in a few files, the Python script that creates assets.

- Claude writes the brief itself (no `art-director`): `kind: code`, `- mode: code` in the execution config, each source file named under Target Files (no globs, no `Config/`, no `*.Build.cs`), the class to copy under Context.
- Verification Command: `pwsh -NoProfile -File .claude/scripts/ue-build.ps1` (call it through `pwsh -File`, so a failed build fails the run). Close the editor first. When behaviour is covered by specs, add a second line, `pwsh -NoProfile -File .claude/scripts/ue-spec.ps1 -Spec <name>,<name>`, so failures go back to Codex in its retry. For hard work add `- max_attempts: 4` (1..5, default 2) to the execution config: each round builds and runs the specs, then hands the log to a fresh Codex session. `- sandbox: full` (code mode) lets Codex build and run Unreal itself with no sandbox (user approved 2026-12-13); use it when the work has to be seen running.
- The run works in the real checkout: do not edit files while it runs, or they count as out of scope.
- Judge: read `git diff` on the targets against `Docs/CodeStyle.md`. Read any Unreal Python script in the sandbox before running it with `.claude/scripts/ue-import.ps1`; it runs unsandboxed.
- Corrections: `-FixNotes`. To drop the work, restore only the target files.

## Draft loop (one task)

1. **Pick.** The given ID, or the first `[ ]` row in `TASKS.md`. For a new description, add a row (next free `T-NNN`) and make sure it has a Trello card (project rule). Mark it `[~]`.
2. **Spec.** Brief goes to `.claude/handoff/<ID>/BRIEF.md`. If it repeats an earlier brief with other subjects, copy that one and edit it yourself. Otherwise spawn `art-director` with the task ID and notes. On `NOT_CODEX`, mark the row `claude`, say why in one line and do the task as normal work.
3. **Execute.** `$run -Task <ID>`
   Exit 0 PASS, 1 VERIFY_FAILED (all rounds used), 2 brief/Codex error or timeout, 3 files in the sandbox outside Target Files changed.
4. **Judge.**
   - Art (`concept-2d`): no `diff-reviewer`. Show the user the preview sheets; the user is the judge.
   - Everything else: agent `diff-reviewer` with the task ID and the script's summary lines.
5. **Decide.**
   - Accepted: go to 6.
   - Needs changes: one correction round by Codex, `$run -Task <ID> -FixNotes "<specific changes>"`. Do not polish art or rewrite drafts yourself in the sandbox. A fix of a few lines in a script you will integrate is fine (`-VerifyOnly` afterwards).
   - Still bad, REJECT or exit 2: mark `[!]` and ask the user whether to rewrite the brief or have Claude do the task.
6. **Integrate (Claude).** Follow the brief's `## Hand-back`: rewrite what is worth keeping into the real pipeline (`Source/`, `W:\Dev\Hunyuan3D-2\tools\`, `Art/Concepts/`), to production standard. Nothing outside the sandbox may import from `Art/Generated/`. For an Unreal build or spec run, spawn the `tester` agent.
7. **Record.** Row `[x]`, worker `codex:<model>/<effort>` (+`claude` if you fixed it), note of at most 150 characters. Details go in a Trello comment. Delete the sandbox folder only when the user agrees. Do not commit unless asked.
8. **Report** in 3 to 5 lines.
