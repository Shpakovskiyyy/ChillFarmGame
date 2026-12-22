---
name: qwen-task
description: Give a well-bounded C++ gameplay task to the local Qwen model (free, slow) while Claude writes the task, reviews and integrates. Use when the user says /qwen-task, "give this to Qwen", asks to work Qwen's queue or Trello lists, or when a task has testable rules and no hurry.
---

# /qwen-task [description | status | review <ID>]

Claude orchestrates: writes the task, reviews, integrates. Qwen writes the code in `Art/Generated/<ID>/` and checks it
itself. Keep your context small: read `status`, `PLAN.md` and `RESULT.md`, not logs or sandbox files you do not need.

`$qwen = 'python .claude/scripts/qwen-task.py'`

## Is it a Qwen task?
Yes: C++ rules, a subsystem, a data class, save fields, specs, where the expected behaviour can be written as examples
with numbers and there is a pattern to copy. About 20 to 30 minutes each for planning and building.
No: anything judged by eye, assets, Blender, materials, `Config/`, editor tools, a vague idea, or something needed now.

## Loop
1. **Write the task** to `.claude/handoff/QWEN-NNN/TASK.md` from `.claude/qwen/TASK.template.md`. The user's examples
   are what get locked as the test: ask for them if the request has none. Add a row to `TASKS.md` and a Trello card; put
   the card's id in `.claude/handoff/QWEN-NNN/card.txt` so plan and result are posted on it. (Cards the user adds to
   "Qwen: to plan" become `QWEN-C<n>` tasks by themselves.)
2. **Plan.** `$qwen plan <ID>`. Qwen plans, Claude Sonnet reviews it once, Qwen fixes.
3. **Approve.** Show the user the open questions in short. Write answers and corrections into `PLAN.md`. Only the
   user's yes creates `.claude/handoff/<ID>/APPROVED`.
4. **Build.** `$qwen build <ID>`, or leave it to `queue`.
5. **Review** `RESULT.md`: the diff of existing files, the second look (unverified: check before acting), and whether
   the specs test the examples. Changes: `$qwen fix <ID> "<specific changes>"`, once or twice. Do not polish by hand
   unless it is a few lines.
6. **Integrate** after the user agrees: `$qwen apply <ID>`, then the `tester` agent builds both targets and runs the
   specs RESULT.md names. Rename the acceptance spec and its
   fixture to the project's convention (a card task's is `QwenC<n>AcceptanceSpec.cpp`). Update docs. Do not commit unless asked.
7. **Teach.** Add each new kind of mistake as one blunt line in `.claude/qwen/RULES.md`; keep it short, Qwen reads it
   all. Update `.claude/qwen/PROJECT.md` when the architecture changes.

## Sharing the PC
- Qwen takes nearly all the RAM and its checks need the editor closed. Do not run the tester, Codex builds or Unreal
  while a run is going (`$qwen status`).
- A run started from a Claude session dies with that session. Short ones: run in the background. Long or overnight
  ones: ask the user to run `python .claude/scripts/qwen-task.py queue --watch` in their own terminal.
- A running `queue` tries each task once: after re-queueing one it already tried (a moved RESULT.md), run `$qwen build <ID>` or restart the queue.
- A stuck task may ask Claude Sonnet, up to 3 times (`- max_consults:`), which spends the user's limits.
