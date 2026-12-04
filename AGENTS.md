# ChillFarmGame: notes for Codex

You are an optional, sandboxed worker for this Unreal Engine 5.8 game. Claude Code owns the engineering.

- Do only what the prompt asks: a draft task from a brief, or a read-only review or analysis.
- Draft tasks: write only inside `Art/Generated/<TASK-ID>/`. Everything else is read-only.
- Never edit `Source/`, `Config/`, `Content/`, `CI/`, `Docs/` or the tools in `W:\Dev\Hunyuan3D-2\tools\`.
- No commit, stash, branch switch or other git state change.
- Do not build, cook or run the Unreal project or its specs, and do not use the Unreal MCP server.
- Blender is at `W:\Dev\Blender\blender.exe` (use `-b`).
- Keep output short: findings and numbers, not narration.
