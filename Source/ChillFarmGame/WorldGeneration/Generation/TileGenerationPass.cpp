#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationContext.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileGeneration, Log, All);


bool TileGeneration::RunPasses(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TileGeneration::RunPasses);

	auto bSetupValid = true;
	for (const auto* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;

		const auto SetupError = Pass->GetSetupError(InOutContext);
		if (SetupError.IsEmpty()) continue;

		UE_LOG(LogTileGeneration, Error, TEXT("Pass '%s' cannot run: %s"), *Pass->GetStepName().ToString(), *SetupError);
		bSetupValid = false;
	}
	if (!bSetupValid) return false;

	// One line with the time of every pass, so slow steps show up in the log without a profiler.
	FString Times;
	for (const auto* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;

		InOutContext.CurrentStep = Pass->GetStepName();
		const auto Start = FPlatformTime::Seconds();
		{
			// Each pass under its own name in Unreal Insights (-trace=default).
			TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(*InOutContext.CurrentStep.ToString());
			Pass->Execute(InOutContext);
		}
		Times += FString::Printf(TEXT("%s%s %.3f s"), Times.IsEmpty() ? TEXT("") : TEXT(", "), *InOutContext.CurrentStep.ToString(), FPlatformTime::Seconds() - Start);
	}
	UE_LOG(LogTileGeneration, Log, TEXT("Pass times: %s"), *Times);

	InOutContext.CurrentStep = NAME_None;
	return true;
}
