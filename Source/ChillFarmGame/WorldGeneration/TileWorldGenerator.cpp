#include "TileWorldGenerator.h"

#include "TileGrid.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"
#include "ResourceSubsystem.h"
#include "BiomeTypeDataSet.h"
#include "TilesGenerationRuleSet.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

#include "Algo/Count.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Stats/StatsMisc.h"


DEFINE_LOG_CATEGORY(LogTileWorldGenerator);


ATileWorldGenerator::ATileWorldGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// The default pipeline. Every generator placed on a level gets its own copies, editable inline.
	Passes.Add(CreateDefaultSubobject<UTerrainNoisePass>(TEXT("TerrainPass")));
	Passes.Add(CreateDefaultSubobject<UBiomeAssignmentPass>(TEXT("BiomePass")));
	Passes.Add(CreateDefaultSubobject<UElevationPass>(TEXT("ElevationPass")));
	Passes.Add(CreateDefaultSubobject<ULakesAndRiversPass>(TEXT("LakesAndRiversPass")));
	Passes.Add(CreateDefaultSubobject<UTileTypePass>(TEXT("TileTypePass")));
	Passes.Add(CreateDefaultSubobject<ULevelConstraintPass>(TEXT("TerracePass")));
	Passes.Add(CreateDefaultSubobject<UShorePass>(TEXT("ShorePass")));
	Passes.Add(CreateDefaultSubobject<UTileSmoothingPass>(TEXT("SmoothingPass")));
	Passes.Add(CreateDefaultSubobject<UFertilityPass>(TEXT("FertilityPass")));
	Passes.Add(CreateDefaultSubobject<USlopePass>(TEXT("SlopePass")));
	Passes.Add(CreateDefaultSubobject<URampPass>(TEXT("RampPass")));
	Passes.Add(CreateDefaultSubobject<URoadPass>(TEXT("RoadPass")));
	Passes.Add(CreateDefaultSubobject<UFarmSitePass>(TEXT("FarmSitePass")));
	Passes.Add(CreateDefaultSubobject<UResourcePass>(TEXT("ResourcePass")));
}

void ATileWorldGenerator::PostLoad()
{
	Super::PostLoad();
	AddMissingDefaultPasses();
}

void ATileWorldGenerator::AddMissingDefaultPasses()
{
	const auto* Defaults = Cast<ATileWorldGenerator>(GetClass()->GetDefaultObject());
	if (!Defaults || Defaults == this) return;

	int32 InsertAt = 0;
	for (const UTileGenerationPass* DefaultPass : Defaults->Passes)
	{
		if (!DefaultPass) continue;

		const int32 Existing = Passes.IndexOfByPredicate([DefaultPass](const UTileGenerationPass* Pass)
		{
			return Pass && Pass->GetClass() == DefaultPass->GetClass();
		});
		if (Existing != INDEX_NONE)
		{
			InsertAt = FMath::Max(InsertAt, Existing + 1);
			continue;
		}

		// A copy of the default pass, with its default settings, owned by this generator like the others.
		const auto Name = MakeUniqueObjectName(this, DefaultPass->GetClass(), DefaultPass->GetFName());
		auto* Added = NewObject<UTileGenerationPass>(this, DefaultPass->GetClass(), Name, RF_Transactional, const_cast<UTileGenerationPass*>(DefaultPass));
		Passes.Insert(Added, InsertAt++);

		UE_LOG(LogTileWorldGenerator, Display, TEXT("'%s': Added the %s pass, which the default pipeline gained after this level was saved. Save the level to keep it"),
			*GetNameSafe(this), *Added->GetStepName().ToString());
	}
}

FTileGridLayout ATileWorldGenerator::MakeLayout() const
{
	FTileGridLayout Layout;
	Layout.Size = FIntPoint(FMath::Max(1, GridSizeX), FMath::Max(1, GridSizeY));
	Layout.TileSize = FMath::Max(1.f, GridTileSize);
	Layout.LevelHeight = FMath::Max(1.f, LevelHeight);
	Layout.Origin = GridOrigin;
	return Layout;
}

void ATileWorldGenerator::GenerateWorld()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ATileWorldGenerator::GenerateWorld);

	auto* World = GetWorld();
	auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld)
	{
		UE_LOG(LogTileWorldGenerator, Error, TEXT("'%s' Cannot generate: the world has no UTileWorldSubsystem"), *GetNameSafe(this));
		return;
	}

	auto* Visuals = FindVisualGrid();
	if (!Visuals)
	{
		UE_LOG(LogTileWorldGenerator, Warning, TEXT("'%s': There is no ATileVisualGrid on the level, the map will not be drawn"), *GetNameSafe(this));
	}
	else
	{
		// The tile art loads in the background while the passes below run.
		Visuals->RequestAssets();
	}

	double TimeElapsed = 0.0;
	{
		SCOPE_SECONDS_COUNTER(TimeElapsed);

		// Listeners (visuals, the editor's history) drop what they know about the previous map.
		TileWorld->ClearWorld();

		auto Grid = FTileGrid(MakeLayout());
		auto Context = FTileGenerationContext(Grid, WorldSeed);
		Context.Biomes = BiomeDataSet;
		Context.DefaultRuleSet = DefaultTileGenerationRuleSet;
		Context.Instigator = this;
		Context.FarmSiteSettings = FarmSiteSettings;
		Context.ChosenFarmSite = ChosenFarmSite;

		// Only pay for describing every change when a tool records them.
		if (TileWorld->WantsChangeNotifications())
		{
			TWeakObjectPtr<UTileWorldSubsystem> WeakTileWorld = TileWorld;
			Context.OnChange = [WeakTileWorld](const FTileChange& Change)
			{
				if (const UTileWorldSubsystem* Target = WeakTileWorld.Get()) Target->NotifyExternalChange(Change);
			};
		}

		TArray<const UTileGenerationPass*> PassList;
		for (const UTileGenerationPass* Pass : Passes) PassList.Add(Pass);

		if (!TileGeneration::RunPasses(PassList, Context))
		{
			UE_LOG(LogTileWorldGenerator, Error, TEXT("'%s': Generation stopped, see the errors above"), *GetNameSafe(this));
			return;
		}

		if (!Context.FarmSites.IsEmpty())
		{
			UE_LOG(LogTileWorldGenerator, Display, TEXT("%d farm sites, %d good, best score %d"),
				Context.FarmSites.Num(),
				Algo::CountIf(Context.FarmSites, [this](const FTileFarmSite& Site) { return Site.IsGood(FarmSiteSettings); }),
				Context.FarmSites[0].Score);
		}
		if (!Context.Resources.IsEmpty())
		{
			UE_LOG(LogTileWorldGenerator, Display, TEXT("%d resources"), Context.Resources.Num());
		}

		{
			TRACE_CPUPROFILER_EVENT_SCOPE(UTileWorldSubsystem::SetGrid);
			TileWorld->SetGrid(MoveTemp(Grid));
		}

		// After SetGrid: a new map clears the resources of the old one first.
		if (auto* ResourceWorld = World->GetSubsystem<UResourceSubsystem>())
		{
			ResourceWorld->SetGeneratedResources(Context.Resources);
		}

		if (Visuals)
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(ATileVisualGrid::RebuildAll);
			Visuals->RebuildAll(*TileWorld, ChunkSize);
		}
	}

	UE_LOG(LogTileWorldGenerator, Display, TEXT("World generated in %.3f s (%d x %d tiles, seed %d)"), TimeElapsed, GridSizeX, GridSizeY, WorldSeed);

	// Marks the end of generation in a CSV profile. The nightly perf test starts its frame capture on it
	// (-csvStartOnEvent=WorldGenerated), so the frames it measures are the generated world being played.
	CSV_EVENT_GLOBAL(TEXT("WorldGenerated"));
	OnTerrainGenerated.Broadcast();
}

void ATileWorldGenerator::CleanGeneratedWorld()
{
	if (UWorld* World = GetWorld())
	{
		if (auto* TileWorld = World->GetSubsystem<UTileWorldSubsystem>())
		{
			// The visual grid listens to this and removes its chunks.
			TileWorld->ClearWorld();
		}
	}

	if (ATileVisualGrid* Visuals = FindVisualGrid()) Visuals->ClearAllChunks();
}

void ATileWorldGenerator::SetChosenFarmSite(const FIntPoint& InSiteMin)
{
	if (ChosenFarmSite == InSiteMin) return;
	Modify();
	ChosenFarmSite = InSiteMin;
}

bool ATileWorldGenerator::FindChosenFarmSite(const FTileGrid& InGrid, FTileFarmSite& OutSite) const
{
	if (ChosenFarmSite == FIntPoint::NoneValue) return false;

	const int32 Size = FMath::Max(2, FarmSiteSettings.PlotSize);
	const auto* First = InGrid.FindTile(ChosenFarmSite);
	if (!First || !InGrid.Contains(ChosenFarmSite + FIntPoint(Size - 1, Size - 1))) return false;

	for (int32 Y = ChosenFarmSite.Y; Y < ChosenFarmSite.Y + Size; ++Y)
	{
		for (int32 X = ChosenFarmSite.X; X < ChosenFarmSite.X + Size; ++X)
		{
			const auto& Tile = InGrid.GetTile(FIntPoint(X, Y));
			if (!TileFarmSites::IsFlatLand(Tile) || Tile.Height != First->Height) return false;
		}
	}

	OutSite = FTileFarmSite();
	OutSite.Min = ChosenFarmSite;
	OutSite.Size = Size;
	OutSite.Level = First->Height;
	return true;
}

ATileVisualGrid* ATileWorldGenerator::FindVisualGrid()
{
	if (!VisualGrid)
	{
		VisualGrid = Cast<ATileVisualGrid>(UGameplayStatics::GetActorOfClass(this, ATileVisualGrid::StaticClass()));
	}
	return VisualGrid;
}
