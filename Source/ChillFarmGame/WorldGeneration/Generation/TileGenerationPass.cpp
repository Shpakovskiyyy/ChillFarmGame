#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationContext.h"

#include "ResourceType.h"

#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileGeneration, Log, All);


namespace TilePassHashes
{
	template <typename ElementType>
	uint32 HashBits(const TArray<ElementType>& InValues)
	{
		return FCrc::MemCrc32(InValues.GetData(), InValues.Num() * sizeof(ElementType));
	}

	uint32 HashResources(TConstArrayView<FTileResource> InResources)
	{
		uint32 Hash = 0;
		for (const auto& Resource : InResources)
		{
			const auto Id = Resource.Type ? Resource.Type->GetResourceId().ToString() : FString();
			Hash = FCrc::StrCrc32(*Id, FCrc::TypeCrc32(Resource.Seed, FCrc::TypeCrc32(Resource.Tile, Hash)));
		}
		return Hash;
	}

	uint32 HashRegions(TConstArrayView<RegionRules::FTileBlend> InTiles)
	{
		uint32 Hash = 0;
		for (const auto& Tile : InTiles) Hash = FCrc::MemCrc32(Tile.Weights, sizeof(Tile.Weights), Hash);
		return Hash;
	}

	// The fields are hashed bit by bit: a float can differ long before it changes a tile.
	void Log(FName InStep, const FTileGenerationContext& InContext)
	{
		const auto Tiles = InContext.Grid.GetTiles();
		const auto TilesHash = FCrc::MemCrc32(Tiles.GetData(), Tiles.Num() * sizeof(FTileData));
		const auto Fields = FString::Printf(TEXT("height %08x, moisture %08x, detail %08x"),
			HashBits(InContext.HeightField), HashBits(InContext.MoistureField), HashBits(InContext.DetailField));
		UE_LOG(LogTileGeneration, Display, TEXT("Pass hash %s: tiles %08x, regions %08x, %s, resources %08x (%d)"), *InStep.ToString(),
			TilesHash, HashRegions(InContext.Regions.Tiles), *Fields, HashResources(InContext.Resources), InContext.Resources.Num());
	}
}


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

	// -CFGPassHashes finds the first pass that differs between two builds (D106).
	if (FParse::Param(FCommandLine::Get(), TEXT("CFGPassHashes"))) TilePassHashes::Log(StepName, *Context);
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
