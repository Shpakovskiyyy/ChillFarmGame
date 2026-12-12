#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationContext.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileGeneration, Log, All);


FTilePassRun::FTilePassRun(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext)
	: Context(&InOutContext)
	, bValid(true)
{
	for (const auto* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;

		const auto SetupError = Pass->GetSetupError(InOutContext);
		if (SetupError.IsEmpty())
		{
			Steps.Add(Pass);
			continue;
		}

		UE_LOG(LogTileGeneration, Error, TEXT("Pass '%s' cannot run: %s"), *Pass->GetStepName().ToString(), *SetupError);
		bValid = false;
	}
	// A broken setup never leaves a half generated grid: keep nothing of a run that cannot finish.
	if (!bValid) Steps.Empty();
}

bool FTilePassRun::RunNext()
{
	if (!bValid || IsDone()) return false;

	const auto* Pass = Steps[StepIndex];
	const auto StepName = Pass->GetStepName();
	Context->CurrentStep = StepName;
	const auto Start = FPlatformTime::Seconds();
	{
		// Each pass under its own name in Unreal Insights (-trace=default).
		TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(*StepName.ToString());
		Pass->Execute(*Context);
	}
	Context->CurrentStep = NAME_None;
	++StepIndex;
	StepTimes.Emplace(StepName, FPlatformTime::Seconds() - Start);
	return true;
}

bool TileGeneration::RunPasses(TConstArrayView<const UTileGenerationPass*> InPasses, FTileGenerationContext& InOutContext)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TileGeneration::RunPasses);

	FTilePassRun Run(InPasses, InOutContext);
	if (!Run.IsValid()) return false;

	while (Run.RunNext()) {}

	// One line with the time of every pass, so slow steps show up in the log without a profiler.
	FString Times;
	for (const auto& Entry : Run.GetStepTimes())
	{
		Times += FString::Printf(TEXT("%s%s %.3f s"), Times.IsEmpty() ? TEXT("") : TEXT(", "), *Entry.Key.ToString(), Entry.Value);
	}
	UE_LOG(LogTileGeneration, Log, TEXT("Pass times: %s"), *Times);
	return true;
}
