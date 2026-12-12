#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TileGenerationPass.generated.h"

struct FTileGenerationContext;


// One step of world generation.
//
// The generator runs its passes in order. Each pass reads what earlier passes produced and adds
// its own layer: terrain, biomes, tile types, terraces, shores, and later roads, resources or farm
// site scoring. Passes are instanced objects, so their settings are edited inline on the generator
// and a new step is a new subclass rather than another branch in one big function.
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, CollapseCategories)
class CHILLFARMGAME_API UTileGenerationPass : public UObject
{
	GENERATED_BODY()

public:
	// Runs the pass. Must only depend on the context (and the pass settings) to stay deterministic.
	virtual void Execute(FTileGenerationContext& Context) const PURE_VIRTUAL(UTileGenerationPass::Execute, );

	// Name shown in tile history.
	virtual FName GetStepName() const { return GetClass()->GetFName(); }

	// Explains why the pass cannot run with this context; empty when it can.
	virtual FString GetSetupError(const FTileGenerationContext& Context) const { return FString(); }

public:
	UPROPERTY(EditAnywhere, Category = "Pass")
	bool bEnabled = true;
};


// Runs the generation passes one at a time, so a caller can spread them over frames or a loading
// screen and give exactly the map TileGeneration::RunPasses gives.
//
// The run keeps its own copy of the passes that will run: null and disabled passes are not steps.
// Every pass is checked in the constructor, so a broken setup never leaves a half generated grid:
// on a setup error the run is not valid, has no steps, changes nothing, and the errors are logged
// (as in TileGeneration::RunPasses, which is built on this class).
//
// The run only borrows the passes and the context: the caller keeps them alive until IsDone. No
// threads, no garbage collection: RunNext runs its pass on the calling thread and returns.
class CHILLFARMGAME_API FTilePassRun
{
public:
	FTilePassRun(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext);

	// False when a pass could not run with the context; then there are no steps and nothing runs.
	bool IsValid() const { return bValid; }

	int32 GetNumSteps() const { return Steps.Num(); }
	int32 GetNumDone() const { return StepIndex; }
	bool IsDone() const { return StepIndex >= Steps.Num(); }

	// The next step that has not run yet; none when the run is done.
	FName GetNextStepName() const { return StepIndex < Steps.Num() ? Steps[StepIndex]->GetStepName() : NAME_None; }

	// Runs the next pass and returns true, or returns false when nothing is left. The context's
	// CurrentStep names the pass that ran and is none after the call.
	bool RunNext();

	// Time of every step that has run, in seconds, in run order. For the "Pass times" log line.
	const TArray<TPair<FName, double>>& GetStepTimes() const { return StepTimes; }

private:
	TArray<const UTileGenerationPass*> Steps;
	FTileGenerationContext* Context = nullptr;
	int32 StepIndex = 0;
	bool bValid = false;
	TArray<TPair<FName, double>> StepTimes;
};


namespace TileGeneration
{
	// Runs the passes in order on the context's grid. Null and disabled passes are skipped.
	//
	// Every pass is checked before any of them runs, so a broken setup never leaves a half generated
	// grid: on a setup error nothing is changed and false is returned (the errors are logged).
	// Needs no world, which is what the generator, tests and a future background generation use.
	CHILLFARMGAME_API bool RunPasses(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext);
}
