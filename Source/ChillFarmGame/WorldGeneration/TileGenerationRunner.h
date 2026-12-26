#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Generation/TileGenerationContext.h"
#include "UObject/StrongObjectPtr.h"

#include <atomic>

class UTileGenerationPass;


// One background run. The game thread starts it, polls progress and takes the finished map.
// Dropping the runner stops it between passes and joins the worker before releasing its inputs.
class FTileGenerationRunner
{
public:
	FTileGenerationRunner(const FTileGridLayout& InLayout, int32 InSeed);
	~FTileGenerationRunner();

	bool Start(TConstArrayView<const UTileGenerationPass*> InPasses, const UBiomeTypeDataSet* InBiomes,
		const UTilesGenerationRuleSet* InRules, const FFarmSiteSettings& InSettings, FIntPoint InChosenSite,
		FIntPoint InHomeTile = FIntPoint::NoneValue, bool bInKeepFarm = false,
		TConstArrayView<FIntPoint> InKeptFields = {});

	FName GetProgress(float& OutFraction) const;
	bool IsReady() const { return Work.IsReady(); }
	void Cancel();

	// Once only, after IsReady. The grid and context belong to this runner until the caller moves them out.
	FTileGenerationContext* TakeResult();

private:
	FTileGrid Grid;
	FTileGenerationContext Context;
	TArray<TStrongObjectPtr<UObject>> Inputs;
	TMap<UResourceTypeData*, UResourceTypeData*> OriginalTypes;
	TArray<FName> StepNames;
	std::atomic<int32> NumDone{0};
	std::atomic<bool> bCancelled{false};
	TFuture<void> Work;
	bool bTaken = false;
};
