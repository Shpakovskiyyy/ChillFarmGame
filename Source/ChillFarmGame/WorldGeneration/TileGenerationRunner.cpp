#include "TileGenerationRunner.h"

#include "BiomeTypeDataSet.h"
#include "TilesGenerationRuleSet.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

#include "Async/Async.h"

DEFINE_LOG_CATEGORY_STATIC(LogTileGenerationRunner, Log, All);


FTileGenerationRunner::FTileGenerationRunner(const FTileGridLayout& InLayout, int32 InSeed)
	: Grid(InLayout)
	, Context(Grid, InSeed)
{
}

FTileGenerationRunner::~FTileGenerationRunner()
{
	Cancel();
}

void FTileGenerationRunner::Cancel()
{
	bCancelled.store(true);
	if (Work.IsValid()) Work.Wait();
}

bool FTileGenerationRunner::Start(TConstArrayView<const UTileGenerationPass*> InPasses,
	const UBiomeTypeDataSet* InBiomes, const UTilesGenerationRuleSet* InRules,
	const FFarmSiteSettings& InSettings, FIntPoint InChosenSite, FIntPoint InHomeTile,
	bool bInKeepFarm, TConstArrayView<FIntPoint> InKeptFields)
{
	check(IsInGameThread());
	if (Work.IsValid() || bCancelled.load()) return false;

	// Copy the editable inputs on the game thread, including the assets referenced by other assets.
	// Nothing the worker reads belongs to the level or can change in the Details panel during PIE.
	auto Copy = [this]<typename T>(const T* Source) -> T*
	{
		if (!Source) return nullptr;
		auto* Object = NewObject<T>(GetTransientPackage(), Source->GetClass(), NAME_None,
			RF_Transient, const_cast<T*>(Source));
		Inputs.Emplace(Object);
		return Object;
	};

	auto* Biomes = Copy(InBiomes);
	if (Biomes)
	{
		for (auto*& Biome : Biomes->BiomeData)
		{
			if (!Biome) continue;
			Biome = Copy(Biome);
			Biome->TilesGenerationRuleSet = Copy(Biome->TilesGenerationRuleSet);
		}
	}
	Context.Biomes = Biomes;
	Context.DefaultRuleSet = Copy(InRules);
	Context.FarmSiteSettings = InSettings;
	Context.ChosenFarmSite = InChosenSite;
	Context.HomeTile = InHomeTile;
	Context.bKeepFarm = bInKeepFarm;
	Context.KeptFields.Append(InKeptFields);

	TArray<const UTileGenerationPass*> Steps;
	for (const auto* Pass : InPasses)
	{
		if (!Pass || !Pass->bEnabled) continue;
		auto* Step = Copy(Pass);
		Steps.Add(Step);
		StepNames.Add(Step->GetStepName());

		auto* Resources = Cast<UResourcePass>(Step);
		if (!Resources || !Resources->ResourceSet) continue;
		Resources->ResourceSet = Copy(Resources->ResourceSet.Get());
		for (auto& Type : Resources->ResourceSet->Types)
		{
			if (!Type) continue;
			auto* Original = Type.Get();
			Inputs.Emplace(Original);
			Type = Copy(Original);
			// A type with no explicit id salts placement with its original asset name.
			Type->Id = Original->GetResourceId();
			OriginalTypes.Add(Type.Get(), Original);
		}
	}

	FTilePassRun Run(Steps, Context);
	if (!Run.IsValid())
	{
		Cancel();
		return false;
	}

	// Only the counters are shared until the future is ready. No instigator or history callback.
	Work = Async(EAsyncExecution::Thread, [this, Run = MoveTemp(Run)]() mutable
	{
		while (!bCancelled.load() && Run.RunNext()) NumDone.store(Run.GetNumDone());
		if (bCancelled.load()) return;

		FString Times;
		for (const auto& Entry : Run.GetStepTimes())
		{
			Times += FString::Printf(TEXT("%s%s %.3f s"), Times.IsEmpty() ? TEXT("") : TEXT(", "),
				*Entry.Key.ToString(), Entry.Value);
		}
		UE_LOG(LogTileGenerationRunner, Log, TEXT("Pass times: %s"), *Times);
	});
	return true;
}

FName FTileGenerationRunner::GetProgress(float& OutFraction) const
{
	const int32 Done = NumDone.load();
	OutFraction = StepNames.IsEmpty() ? 1.f : static_cast<float>(Done) / StepNames.Num();
	return StepNames.IsValidIndex(Done) ? StepNames[Done] : NAME_None;
}

FTileGenerationContext* FTileGenerationRunner::TakeResult()
{
	check(IsInGameThread());
	if (!IsReady() || bCancelled.load() || bTaken) return nullptr;
	bTaken = true;
	for (auto& Resource : Context.Resources) Resource.Type = OriginalTypes.FindChecked(Resource.Type.Get());
	return &Context;
}
