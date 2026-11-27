#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationContext.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileGeneration, Log, All);


bool TileGeneration::RunPasses(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext)
{
	bool bSetupValid = true;
	for (const UTileGenerationPass* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;

		const FString SetupError = Pass->GetSetupError(InOutContext);
		if (!SetupError.IsEmpty())
		{
			UE_LOG(LogTileGeneration, Error, TEXT("Pass '%s' cannot run: %s"), *Pass->GetStepName().ToString(), *SetupError);
			bSetupValid = false;
		}
	}
	if (!bSetupValid) return false;

	// One line with the time of every pass, so slow steps show up in the log without a profiler.
	FString Times;
	for (const UTileGenerationPass* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;

		InOutContext.CurrentStep = Pass->GetStepName();
		const double Start = FPlatformTime::Seconds();
		Pass->Execute(InOutContext);
		Times += FString::Printf(TEXT("%s%s %.3f s"), Times.IsEmpty() ? TEXT("") : TEXT(", "), *InOutContext.CurrentStep.ToString(), FPlatformTime::Seconds() - Start);
	}
	UE_LOG(LogTileGeneration, Log, TEXT("Pass times: %s"), *Times);

	InOutContext.CurrentStep = NAME_None;
	return true;
}
