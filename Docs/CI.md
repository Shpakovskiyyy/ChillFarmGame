# CI

What builds and checks ChillFarmGame automatically, and how to run the same thing by hand.

## The pieces

| File | What it is |
| --- | --- |
| `CI/ChillFarmGame.BuildGraph.xml` | The steps (nodes) and what each needs. The one place to change what CI does. |
| `CI/Run-CI.ps1` | Runs a BuildGraph target. Same entry point locally and on Jenkins. |
| `CI/Run-Tests.ps1` | Runs the automation tests headless, writes `junit.xml`, fails if a test fails. |
| `CI/Run-PerfTest.ps1` | Plays the packaged build on a fixed-seed world and tracks its performance night to night. |
| `Jenkinsfile` | When to run, and what Jenkins keeps (test results, logs, the nightly build). |

Steps (BuildGraph nodes):

| Node | Does | Target |
| --- | --- | --- |
| Compile Editor | `ChillFarmGameEditor Win64 Development` | CI, Nightly |
| Compile Game | `ChillFarmGame Win64 Development` | CI, Nightly |
| Run Tests | CI: every top-level test group except `ChillFarmGame.Reports` (read from the test sources, so new groups are picked up). Nightly: everything, reports included. Override with `-TestFilter`. | CI, Nightly |
| Validate Content | `-run=DataValidation` over all project assets: each asset's `IsDataValid` plus the editor validators (`UContentRulesValidator`) | CI, Nightly |
| Package Game | BuildCookRun: cook, stage, pak (IoStore), archive to `Saved/CI/Package` | Nightly |
| Perf Test | Runs the packaged game on the generation test map and compares generation time, frame time and memory with recent nights (see below) | Nightly |

Everything lands in `Saved/CI/`: `Logs/` (UAT, UBT and editor logs), `Tests/` (`index.json` from the editor, `junit.xml`, `Editor.log`), `Package/` and `Perf/` (nightly).

## Running it by hand

```powershell
powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1                                       # compile + tests (no reports) + validation, ~4 min warm
powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1 -Target Nightly                       # ... + packaged build
powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1 -Target "Run Tests" -TestFilter ChillFarmGame.Sky
powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1 -ListOnly                             # show the graph
```

The engine defaults to `W:\Binary Unreal Engine\UE_5.8`; pass `-EngineDir` or set `UE_ROOT` for another one.
Close the editor on the same checkout first: tests and validation open the project headless.

Running it from a separate clean checkout (a worktree) is the honest test: it only has what git has, so a
reference into a git-ignored marketplace pack shows up as a failure there and not on your machine.

## Setting up the Jenkins job (one time)

Jenkins runs as a Windows service on `127.0.0.1:8080` with the Pipeline, Git and JUnit plugins already installed.

1. **New Item** > name `ChillFarmGame` > **Pipeline** > OK.
2. **Pipeline** section: Definition **Pipeline script from SCM**, SCM **Git**.
   - Repository URL: `https://github.com/Shpakovskiyyy/ChillFarmGame.git` (needs a GitHub credential, a fine-grained token with read access to the repo), or `file:///W:/Dev/ChillFarmGame` to build from the local repo without credentials (only sees committed, local branches).
   - Branch: `*/TerrainGenerationMVP` (or whichever branch you want watched).
   - **Additional Behaviours** > Add > **Git LFS pull after checkout** (without it every `.uasset` is a text pointer and the editor can't open them).
   - Script Path: `Jenkinsfile`.
3. Save, then **Build Now** once. The first run reads the `triggers` and `parameters` from the Jenkinsfile; after that:
   - it polls git every ~10 minutes and runs the **CI** target on a new commit (GitHub can't reach a Jenkins on localhost, so no webhook);
   - at ~03:30 (`H 3 * * *`; the hash picks the minute) it runs **Nightly** (CI + packaged build, kept as a build artifact; see **Disk use**);
   - **Build with Parameters** > `PACKAGE` runs Nightly on demand.

Things to know:

- The service runs as Local System, so its DDC and shader cache are separate from yours: the first run compiles all shaders and is slow, later ones reuse the cache.
- The engine allows one UnrealBuildTool per engine install at a time; CI compiles with `-WaitMutex`, so a Jenkins build queues behind your IDE build instead of failing.
- An open editor with Live Coding blocks editor builds of *every* project on this engine (UBT recognises the session by the shared `UnrealEditor.exe` path). The CI editor compile passes `-NoHotReloadFromIDE` so it builds anyway; it writes its own checkout's binaries, so nothing clashes.
- BuildGraph keeps its own bookkeeping in `<engine>\Engine\Saved\BuildGraph`. Don't run two graphs on the same engine at once (Jenkins runs one build at a time via `disableConcurrentBuilds`).

## Disk use

The Jenkins home is on the system drive (`C:\ProgramData\Jenkins\.jenkins`), so the `Jenkinsfile` keeps little:

- the last **10 builds** (logs and test results), and artifacts for only the last **3** of them. Every build counts, pushes too, so a nightly package (~1 GB) is gone a few builds later. Jenkins also spares the last successful and last stable builds' artifacts. To hold on to one, open the build and press **Keep this build forever**.
- after each build the workspace's copies of the package (`Saved/CI/Package`, `Saved/StagedBuilds`) are deleted.
- `Intermediate` and `Binaries` stay in the workspace (~6 GB) so builds are incremental.

A change to these numbers applies once a build has run with the new `Jenkinsfile`.

## Content rules (Data Validation)

`UContentRulesValidator` (editor module, `Validation/`) checks assets under `/Game/ChillFarmGame/`:

- **error**: a hard or soft reference into a folder that isn't in source control (the marketplace packs being evaluated, StarterContent, Developers). A clean checkout, and CI, can't load it. For a World Partition map this includes its external actor packages, which Data Validation otherwise skips.
- **warning**: a name without the prefix for its class (`SM_`, `T_`, `MI_`, `DA_` ...). The importer's own `SK_<Mesh>_Skeleton` / `SK_<Mesh>_PhysicsAsset` names are accepted.
- **warning**: a texture over 2048 px after its own Max Texture Size.
- **warning**: a data asset with a hard reference to art (mesh, texture, material, sound, Niagara system, widget Blueprint). Art is referenced with `TSoftObjectPtr` and loaded ahead of use (Architecture.md, D41).

Rules live in **Project Settings > Editor > Content Rules** (saved to `DefaultEditor.ini`). They run when an asset is saved, from the Content Browser (right click > **Asset Actions > Validate**), and in CI.

## What a cook contains

`Config/DefaultGame.ini`, `[/Script/UnrealEd.ProjectPackagingSettings]` and `[/Script/Engine.AssetManagerSettings]`:

- **MapsToCook**: `CFG_TestMap` and `GenerationTest`. Without a list the cooker takes every map under `Content/`, the packs' demo maps included.
- **DirectoriesToNeverCook**: the marketplace packs, StarterContent, Developers.
- **DirectoriesToAlwaysCook**: `/Engine/BasicShapes` (placeholder meshes loaded by path at runtime).
- **PrimaryAssetTypesToScan**: the game's `UPrimaryDataAsset` types (crop, resource, decoration, sky look, biome, tile visuals), always cooked. Several are loaded by path at runtime (from settings or from a save file), not referenced from a map, so the cooker wouldn't find them otherwise. A new `UPrimaryDataAsset` type needs a line here too.

## Timings (2026-12-03, this PC, warm caches)

| Step | Time |
| --- | --- |
| Compile Editor + Game (incremental) | under a minute; ~3 min from clean |
| Run Tests, per push (no reports; editor start-up is ~1 min of it) | ~3 min |
| Run Tests, nightly (with `Reports.TerrainStats`, ~4 min alone) | ~6 min |
| Validate Content | ~1 min |
| Package Game (cook, stage, pak, archive) | ~5 min warm; the first cook compiles every shader |
| Perf Test | ~25 s |

## Perf test (nightly)

A cheap version of what Epic's Gauntlet does: play a real packaged build, measure it, and notice the day
something got slower.

- **What runs:** the packaged game on `GenerationTest` (1024 x 1024, seed 5 as saved in the map), rendered
  offscreen at 1280 x 720 with no frame cap. When `ATileWorldGenerator::GenerateWorld` finishes it fires the CSV
  event `WorldGenerated`; the CSV profiler starts on that event, captures 1200 frames and quits the game.
- **What's recorded:** world generation time (and each pass, from the `Pass times` log line), the first chunk
  build, frame time median and 95th percentile, game / render thread and GPU medians, frames over 50 ms, and the
  game's peak working set.
- **Regression:** world generation, median frame time and peak memory are checked against the median of the last
  5 good runs. More than 10% worse (and over a small absolute floor) writes `Saved/CI/Perf/REGRESSION`, and Jenkins
  marks the build **unstable** with the numbers in its log. The package is still kept. Run-to-run noise on this
  PC was ~3% (generation 4.42-4.64 s, frame 7.90-8.00 ms, memory 1675-1686 MB over 4 runs).
- **Where:** `Saved/CI/Perf/report.html` (this run, the medians, a trend line per number), `perf.json`, the game log
  and the CSV, all archived by Jenkins. History: `C:\ProgramData\ChillFarmGameCI\perf-history.csv` on Jenkins
  (`CFG_PERF_HISTORY` in the Jenkinsfile), `Saved/CI/Perf/history.csv` when run by hand. Only complete runs join
  the history. After an intended change (a bigger world, new content) delete its rows to reset the baseline.
- **Failure:** the step fails only if the game doesn't start, crashes, times out (10 min) or never generates a world.
  If it can't create a GPU device (a service without one), it reruns with `-nullrhi` and records generation only.

```powershell
powershell -ExecutionPolicy Bypass -File CI\Run-PerfTest.ps1 -GameExe Saved\CI\Package\Windows\ChillFarmGame.exe
```

**Finding out why something is slow:** every generation pass, `GenerateWorld`, `SetGrid`, the visual rebuild and
the PCG fill nodes have CPU trace scopes. Run the game (or editor) with `-trace=cpu,frame` and open the `.utrace`
in Unreal Insights (`Engine\Binaries\Win64\UnrealInsights.exe`); each pass is its own named block.

## Nightly build while the PC sleeps (or is off)

Jenkins runs on this PC, so a sleeping PC runs no nightly build, and Jenkins doesn't make up a missed one.
`CI/NightlyWake/` fixes that:

- **`Install-NightlyWake.ps1`** (run once, admin PowerShell): turns on *Allow wake timers* in the active power
  plan and registers the scheduled task **ChillFarmGame Nightly Build Wake**: daily at 03:20, as SYSTEM, allowed
  to wake the PC. A missed 03:20 is skipped, never run later in the day.
- **`Nightly-Power.ps1`** (what the task runs; installed to `%ProgramData%\ChillFarmGameCI`): holds the PC awake,
  waits for the Jenkins nightly build (it reads the build logs on disk), then puts the PC back: **to sleep if it
  was asleep, shut down if it was off** (with 5 minutes' notice; `shutdown /a` cancels). It leaves the PC on if it
  was already on before 03:20, or if someone is signed in, unlocked and active. Log:
  `%ProgramData%\ChillFarmGameCI\nightly-power.log`.

```powershell
Start-Process powershell -Verb RunAs -ArgumentList '-NoExit -ExecutionPolicy Bypass -File "W:\Dev\ChillFarmGame-CI\CI\NightlyWake\Install-NightlyWake.ps1"'
```

Options: `-ReturnTo Hibernate` (or `Sleep` / `Shutdown`) instead of "back to how it was"; `-At 03:20` if the
nightly time changes (the job's *Build periodically* field shows Jenkins' next run: `H 3 * * *` is 03:30 for this
job); `-Uninstall` removes the task.

Timing: wake 03:20, Jenkins nightly 03:30, the build takes ~10-15 minutes (longer on its first cook), then back to
sleep. The task gives up waiting after 45 minutes for the build to start and 4 hours for it to finish.

**From off instead of asleep.** Windows can't wake a PC that is shut down; the motherboard can. In the BIOS/UEFI set
the RTC alarm (often *Resume by RTC Alarm* / *Wake on RTC*, under power management) to every day at **03:15**.
Windows boots, Jenkins (an auto-start service) comes up, the 03:20 task runs, and it shuts the PC down afterwards.
Fast Startup is already disabled on this PC by policy, which RTC wake from a full shutdown needs.

Nothing here signs in, so the PC sits at the lock screen while it builds.
