# ChillFarmGame: notes for Codex

You are an optional worker for this Unreal Engine 5.8 game. Claude Code owns the engineering and reviews your work.

- Do only what the prompt asks: a draft task or a code task from a brief, or a read-only review or analysis.
- Draft tasks: write only inside `Art/Generated/<TASK-ID>/`. Everything else is read-only.
- Code tasks: write only the Target Files of the brief (named files under `Source/`, scripts in the sandbox). Follow `Docs/CodeStyle.md` and `Docs/Architecture.md`, and copy the structure of the closest existing class.
- Never edit `Config/`, `Content/`, `CI/`, `Docs/`, build rules (`*.Build.cs`, `*.Target.cs`) or the tools in `W:\Dev\Hunyuan3D-2\tools\`.
- Unreal assets: write a Python script for the pythonscript commandlet; Claude runs it.
- No commit, stash, branch switch or other git state change.
- Do not build, cook or run the Unreal project or its specs, and do not use the Unreal MCP server.
- Blender is at `W:\Dev\Blender\blender.exe` (use `-b`).
- Keep output short: findings and numbers, not narration.
