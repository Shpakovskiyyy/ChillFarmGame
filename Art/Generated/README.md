# Art/Generated: Codex sandbox

The only folder OpenAI Codex may write to (`/codex-task`, see `.claude/skills/codex-task/SKILL.md`).
One subfolder per task (`T-NNN/`): concept-image scripts and their PNGs, Blender mesh drafts, data tables, boilerplate.

Everything here is a **draft**. Claude reviews it and integrates what is worth keeping into the real pipeline
(`Source/`, `W:\Dev\Hunyuan3D-2\tools\`, `Content/`). Nothing in `Source/` or `Content/` may depend on files here.
Generated images, audio and model files are git-ignored. Codex can write only inside its own task folder.
Delete a task's folder once its result has been integrated or rejected.
