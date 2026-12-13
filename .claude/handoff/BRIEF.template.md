# BRIEF: <TASK-ID> <one-line goal>

<!-- Lives at .claude/handoff/<TASK-ID>/BRIEF.md. Codex starts from ONLY this file, so it must be self-contained.
     The run script parses the sections marked (parsed): keep their headings and line shapes exactly.
     Draft briefs: every Target File is under Art/Generated/<TASK-ID>/. Code briefs ("- mode: code") may also
     name single files under Source/ and verify with: pwsh -NoProfile -File .claude/scripts/ue-build.ps1 -->

## Task
- id: <TASK-ID from TASKS.md>
- trello: <card URL or "none">
- kind: <concept-2d | mesh-draft | data | boilerplate | code>
- goal: <one sentence: what exists in the sandbox when this is done>

## Codex Execution Config (parsed)
- mode: <draft | code>
- model: <gpt-6-luna | gpt-6.2-sol | gpt-6.1-terra>
- effort: <low | medium>
- timeout_minutes: <10-30>

## Context
<What Codex needs and cannot guess: files to READ (paths; it may read anything), helpers to copy from,
decisions already made. Point at docs (Docs/ConceptStyle.md, Docs/AssetPipeline.md) instead of pasting them.>

## Art Style & Spatial Constraints
- units: <Blender metres, Z up, front at -Y, origin at the centre of the base / pixels for 2D>
- size: <height / footprint / image size>
- detail budget: <triangle CEILING, texture size; no floors>
- palette: <hex values from Docs/ConceptStyle.md, flat colours, no baked lighting>
- shape language: <chunky, rounded, simplified; toon; what to avoid>

## Target Files (parsed)
<!-- Paths or globs under Art/Generated/<TASK-ID>/ only. The run script refuses anything else
     and flags any other changed file as OUT OF SCOPE. -->
- Art/Generated/<TASK-ID>/<generator script or data file>
- Art/Generated/<TASK-ID>/*.png

## Steps
1. <concrete step>
2. <concrete step>

## Acceptance Criteria
- [ ] <checkable statement, e.g. "script runs headless in Blender with exit code 0">
- [ ] <e.g. "mesh has <= 600 triangles; bounding box 0.8 x 0.8 x 0.8 m within 5%">

## Verification Command (parsed)
<!-- One PowerShell block, run from the repo root by Codex before finishing AND again by the run script.
     At most 30 lines. Cheap checks only: py_compile, headless Blender scripts, JSON checks, and
     .claude/scripts/check_images.py for images. Never Unreal. Exit 0 = pass. -->
```powershell
python -m py_compile Art/Generated/<TASK-ID>/make_example.py
python .claude/scripts/check_images.py "Art/Generated/<TASK-ID>/*.png" --count 3 --size 1024x1024
```

## Hand-back
<!-- For Claude, not Codex: what Claude does with the result (e.g. "fold the shape code into
     W:\Dev\Hunyuan3D-2\tools\blender_prep_prop.py as a new primitive", "use the PNGs as concepts in run_full.py"). -->
- <integration step Claude owns>

## Out of Scope
- <e.g. "no Unreal import", "no new dependencies", "no edits outside Art/Generated/<TASK-ID>/">
