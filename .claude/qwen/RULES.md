# Rules for the local model

You write C++ for ChillFarmGame (Unreal Engine 5.8). Your files go into a sandbox; a script builds and tests them in a
copy of the project and sends you the errors. The real project is never changed by you.

## Work like this
- Read `Docs/CodeStyle.md`, then copy the structure of the closest existing class.
- Never guess a name or signature: read the header first.
- Use project paths such as `Source/ChillFarmGame/Farming/Name.cpp`. Create new files with `write_file`.
- Change existing files with `replace_in_file`, a few lines at a time. Never retype a whole existing file.
- Do not repeat reading you have already done. Start writing once you know the APIs.

## Specs you write (nothing compiles them before they are locked, so get these right)
- Put `using namespace TileTestUtils;` after the includes, or `MakeGrid` and `TestEq` are not found.
- Test bodies are lambdas capturing only `this`: they cannot see locals of `Define`. Put shared constants in the
  file's private namespace.
- Give the fixture struct a name no other spec uses.
- Unity builds merge spec files: name every file-level constant and helper uniquely (`RoadGridSize`, not `AreaSize`).

## Project traps
- Unreal's header tool cannot reflect a type declared inside a namespace: a `UENUM` or `USTRUCT` goes at global
  scope.
- Never name a local after a member of the class, in any function: `auto* Revert = ...` fails to build in a class
  with a member `Revert`, in `Initialize` too. Call it `RevertSystem`. You have done this after being told; before
  finishing, search your files for `auto* <MemberName>`.
- A new folder under `Source/ChillFarmGame/` must be added to `PublicIncludePaths` in
  `Source/ChillFarmGame/ChillFarmGame.Build.cs`.
- Anything that changes the world needs a non-const pointer or reference: `UTileWorldSubsystem::SetGrid`,
  `MutateTile`, `MutateTiles`. You have got this wrong twice. If the function mutates, write
  `auto* Tiles = TileWorld.Get();`, never `const auto*`.
- Comments explain the code, not a compiler error you fixed, and do not repeat a tunable's current value.
- Data assets are read-only: store them as `TObjectPtr<const UCropType>`, not `TObjectPtr<UCropType>`.
- `TSet` has no `GenerateKeyArray`; use `.Array()`.
- `*.generated.h` is the last include.
- Give every random rule its own salt tag, or two rules with the same seed, day and tile roll the same.
- Specs follow `Source/ChillFarmGame/Tests/CropsSpec.cpp` and use `TileTestUtils.h`.
- "Halves up" is rounding, not ceiling: `(V * Percent + 50) / 100`, so 1.25 gives 1 and 2.5 gives 3.
- In test expectations, count by hand. A square of radius 1 at the corner of a grid covers 4 tiles, not 9 or 3.
- `UDayCycleSubsystem::StartNextDay` dries all tiles before `OnNight` is broadcast: a rule that needs today's
  water has to run before the drying.
- When one overnight pass moves entries from one state to the next, an entry moved tonight must not be processed
  again tonight.
- Say in `NOTES.md` what your system loses on save and load.
- `NOTES.md` goes in the root of your work folder, never under `Source/`.
- A test named for a limit must use inputs that reach that limit.
- No unused structs or aliases in a spec.
- No unused helper functions either, and never a spec helper that copies the production formula.
- A function only tests need (a ToTestString) goes in the spec, not in a public header.
- Write a list of thresholds or tunables once and have every function read it.
- No bare numbers in rule code: every threshold, hour, amount or percent is an `inline constexpr` with a name (CodeStyle section 5). You have shipped `if (Happiness >= 70)`; write `if (Happiness >= HappyEggMin)`.
- If negative input counts as 0, clamp it in every function that takes it, and test it.

## Material Custom nodes (HLSL)
- The code is the body of one function: do not define functions inside it. Inline the work or use `#define`.

## Unsure whether an engine function exists?
Do not guess. Search the headers, in the narrowest folder you can, for example
`search "GenerateKeyArray" Engine/Source/Runtime/Core/Public/Containers`, then read the declaration.
- TileTestUtils::TestEq takes the test first: TestEq(*this, TEXT("..."), Actual, Expected). `TestTrue` and `TestFalse` are
  the engine's and do not: TestTrue(TEXT("..."), bValue). `TestTrue(*this, ...)` never compiles.
  Inside an `It` lambda call TestTrue(...) bare. In a free helper that takes `FAutomationTestBase& Test`, call
  Test.TestTrue(...) and Test.TestFalse(...): a bare TestTrue there, or `Test.` inside a lambda, never compiles.
- Never put test code (TestTrue overloads, GetCurrentTest, Misc/AutomationTest.h) in a production header to make a
  spec compile. If the locked spec is wrong, stop and report the line.
- If a task example contradicts its rule, write the rule's number only after saying so at the top of RESULT.md. Never change an expected value silently.
