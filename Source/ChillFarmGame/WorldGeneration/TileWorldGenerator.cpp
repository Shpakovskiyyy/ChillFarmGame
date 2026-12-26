#include "TileWorldGenerator.h"

#include "BridgeSubsystem.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "SGenerationProgress.h"
#include "TileGenerationRunner.h"
#include "TileGrid.h"
#include "TileVisualGrid.h"
#include "TileWorldSubsystem.h"
#include "ResourceSubsystem.h"
#include "BiomeTypeDataSet.h"
#include "RegionRules.h"
#include "TilesGenerationRuleSet.h"
#include "VillageSubsystem.h"
#include "Generation/TileGenerationContext.h"
#include "Generation/TileGenerationPass.h"
#include "Generation/TileGenerationPasses.h"

#include "Algo/Count.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"


DEFINE_LOG_CATEGORY(LogTileWorldGenerator);

namespace TileWorldGeneratorPrivate
{
	constexpr double MillisecondsPerSecond = 1000.0;
}

namespace
{
#if !UE_BUILD_SHIPPING
	// Every game world has regions. Off is only a development tool, to compare with the maps from before them.
	TAutoConsoleVariable<int32> CVarWorldRegions(
		TEXT("CFG.World.Regions"),
		1,
		TEXT("Development only: 0 generates the next map without regions, for comparisons."));
#endif

	bool UseRegions()
	{
#if UE_BUILD_SHIPPING
		return true;
#else
		return CVarWorldRegions.GetValueOnGameThread() != 0;
#endif
	}

	// LoadOnStart refuses a different map, but the next morning would still replace that save.
	// Protect the default slot even for New Game. Leave other worlds and manual saves alone.
	void ProtectOldFarm(UWorld& World, FIntPoint Size)
	{
		if (!World.IsGameWorld()) return;
		auto* Days = World.GetSubsystem<UDayCycleSubsystem>();
		auto* Saves = World.GetSubsystem<UFarmSaveSubsystem>();
		const auto& Slot = UFarmSaveSubsystem::DefaultSlot;
		if (!Days || !Saves || !UGameplayStatics::DoesSaveGameExist(Slot, 0)) return;

		const auto* Saved = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		if (Saved && Saved->MapSize == Size) return;

		Days->OnDayStarted.RemoveAll(Saves);
		const auto OldSize = Saved ? FString::Printf(TEXT("%d x %d"), Saved->MapSize.X, Saved->MapSize.Y)
			: FString(TEXT("unreadable"));
		UE_LOG(LogFarmSave, Warning,
			TEXT("Keeping '%s' (%s). This map is %d x %d. Autosave is off for this session. ")
			TEXT("Use CFG.Save.Save with a different slot name to keep the new farm."),
			*Slot, *OldSize, Size.X, Size.Y);
	}
}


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
	Passes.Add(CreateDefaultSubobject<UVillagePass>(TEXT("VillagePass")));
	Passes.Add(CreateDefaultSubobject<UVillageRoadPass>(TEXT("VillageRoadPass")));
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

TArray<const UTileGenerationPass*> ATileWorldGenerator::MakePassList(bool bUseBuiltInRegions) const
{
	check(IsInGameThread());
	TArray<const UTileGenerationPass*> Result;
	auto bRegions = bUseBuiltInRegions;
	for (const auto& Entry : RegionOverrides) if (Entry.Value) bRegions = true;
	if (bRegions)
	{
		auto* Layout = NewObject<URegionLayoutPass>();
		Layout->Profiles = RegionRules::BuiltInProfiles();
		for (const auto& [Id, Region] : RegionOverrides)
		{
			const int32 Index = static_cast<int32>(Id);
			if (Region && Layout->Profiles.IsValidIndex(Index)) Layout->Profiles[Index] = Region->Settings;
		}
		Result.Add(Layout);
	}
	for (const UTileGenerationPass* Pass : Passes) Result.Add(Pass);
	return Result;
}

void ATileWorldGenerator::GenerateWorld()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ATileWorldGenerator::GenerateWorld);
	StopGeneration();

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

	const auto StartTime = FPlatformTime::Seconds();
	TileWorld->ClearWorld();

	RegionalFarm.Reset();
	const auto PassList = MakePassList(UseRegions());
#if !UE_BUILD_SHIPPING
	// Try another map size in a standalone game without resaving the level.
	int32 WantedSize = 0;
	if (World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("CFGWorldSize="), WantedSize))
	{
		GridSizeX = GridSizeY = FMath::Clamp(WantedSize, 64, 2048);
	}
	// Reproduce a map in a standalone game without resaving the level.
	if (World->IsGameWorld())
	{
		FParse::Value(FCommandLine::Get(), TEXT("CFGWorldSeed="), WorldSeed);
	}
#endif

	// After the command line, which changes what a save has to match.
	KeptHome = FFarmHome();
	auto* Saves = World->GetSubsystem<UFarmSaveSubsystem>();
	if (bContinuesSavedFarm && Saves)
	{
		KeptHome = Saves->FindKeptHome(WorldSeed, MakeLayout().Size, FFarmHome{ ChosenFarmSite, FindHomeTile() });
	}
	const auto Home = KeptHome.IsSet() ? KeptHome : FFarmHome{ ChosenFarmSite, FindHomeTile() };

	if (World->IsGameWorld() && !IsRunningCommandlet() && !GIsAutomationTesting)
	{
		GenerationStart = StartTime;
		LoadStep = ELoadStep::Generating;
		Runner = MakeShared<FTileGenerationRunner>(MakeLayout(), WorldSeed);
		if (!Runner->Start(PassList, BiomeDataSet, DefaultTileGenerationRuleSet, FarmSiteSettings, Home.Site, Home.Start,
			KeptHome.IsSet(), KeptHome.Fields))
		{
			Runner.Reset();
			return;
		}

		// Stop the day clock and gameplay. The core ticker and Slate keep running while paused.
		auto* Mode = World->GetAuthGameMode();
		auto* Player = World->GetFirstPlayerController();
		if (Mode && Player && !World->IsPaused())
		{
			bPausedForGeneration = Mode->SetPause(Player,
				FCanUnpause::CreateWeakLambda(this, [this]() { return !Runner; }));
		}
		if (auto* Viewport = World->GetGameViewport())
		{
			ProgressViewport = Viewport;
			constexpr int32 ProgressOverlayZOrder = 1000;
			Viewport->AddViewportWidgetContent(SAssignNew(Progress, SGenerationProgress), ProgressOverlayZOrder);
			UpdateProgress();
		}
		GenerationTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ATileWorldGenerator::TickGeneration));
		return;
	}

	auto Grid = FTileGrid(MakeLayout());
	auto Context = FTileGenerationContext(Grid, WorldSeed);
	Context.Biomes = BiomeDataSet;
	Context.DefaultRuleSet = DefaultTileGenerationRuleSet;
	Context.Instigator = this;
	Context.FarmSiteSettings = FarmSiteSettings;
	Context.ChosenFarmSite = Home.Site;
	Context.HomeTile = Home.Start;
	Context.bKeepFarm = KeptHome.IsSet();
	Context.KeptFields.Append(KeptHome.Fields);

	// Only pay for describing every change when a tool records them.
	if (TileWorld->WantsChangeNotifications())
	{
		TWeakObjectPtr<UTileWorldSubsystem> WeakTileWorld = TileWorld;
		Context.OnChange = [WeakTileWorld](const FTileChange& Change)
		{
			if (const UTileWorldSubsystem* Target = WeakTileWorld.Get()) Target->NotifyExternalChange(Change);
		};
	}

	if (!TileGeneration::RunPasses(PassList, Context) || !PublishTiles(Context)) return;
	if (Visuals) Visuals->RebuildAll(*TileWorld, ChunkSize, Context.Regions.IsEnabled());
	FinishPublishing(StartTime);
}

void ATileWorldGenerator::UpdateProgress() const
{
	if (!Progress) return;
	float Fraction;
	const auto Step = Runner->GetProgress(Fraction);
	Progress->SetProgress(Step, Fraction);
}

bool ATileWorldGenerator::TickGeneration(float DeltaTime)
{
	auto* World = GetWorld();
	if (!World || World->bIsTearingDown || IsActorBeingDestroyed())
	{
		GenerationTicker.Reset();
		StopGeneration();
		return false;
	}

	// A loading screen at 30 frames a second; whatever is left of the frame goes into the work.
	constexpr auto WorkMsPerFrame = 25.0;
	// The ground normally settles within a few frames. Better to start with a chunk missing than never.
	constexpr auto MaxSettleSeconds = 15.0;

	// Keeps the result alive through publication, even if a listener starts another run.
	const auto Current = Runner;
	auto* Visuals = FindVisualGrid();
	if (LoadStep == ELoadStep::Generating)
	{
		UpdateProgress();
		if (!Current->IsReady()) return true;

		auto* Context = Current->TakeResult();
		const auto bPublished = Context && PublishTiles(*Context);
		if (Runner != Current) return false;
		if (!bPublished)
		{
			StopGeneration();
			return false;
		}
		if (Visuals) Visuals->BeginRebuild(*World->GetSubsystem<UTileWorldSubsystem>(), ChunkSize, Context->Regions.IsEnabled(), FindStartFocus());
		LoadStep = ELoadStep::Drawing;
		return true;
	}

	if (LoadStep == ELoadStep::Drawing)
	{
		auto Fraction = 1.f;
		const auto bDrawn = !Visuals || Visuals->ContinueRebuild(WorkMsPerFrame, Fraction);
		if (Progress) Progress->SetProgress(NAME_None, Fraction);
		++Published.NumFrames;
		if (!bDrawn) return true;

		// The player appears now, and a loaded save may put them somewhere else.
		if (Visuals) Visuals->SetLoadingBudget(WorkMsPerFrame);
		SettleDeadline = FPlatformTime::Seconds() + MaxSettleSeconds;
		LoadStep = ELoadStep::Settling;
		FinishPublishing(GenerationStart);
		return Runner == Current;
	}

	const auto bInTime = FPlatformTime::Seconds() < SettleDeadline;
	const auto bSettled = !Visuals || Visuals->IsSettled();
	if (!bSettled && bInTime) return true;
	if (!bSettled) UE_LOG(LogTileWorldGenerator, Warning, TEXT("'%s': The ground around the player is not complete yet, starting anyway"), *GetNameSafe(this));
	StopGeneration();
	return false;
}

void ATileWorldGenerator::StopGeneration()
{
	if (GenerationTicker.IsValid())
	{
		FTSTicker::RemoveTicker(GenerationTicker);
		GenerationTicker.Reset();
	}
	Runner.Reset();
	if (Progress && ProgressViewport.IsValid()) ProgressViewport->RemoveViewportWidgetContent(Progress.ToSharedRef());
	Progress.Reset();
	ProgressViewport.Reset();
	if (IsValid(VisualGrid.Get())) VisualGrid->SetLoadingBudget({});

	auto* World = GetWorld();
	if (bPausedForGeneration && World && !World->bIsTearingDown)
	{
		if (auto* Mode = World->GetAuthGameMode()) Mode->ClearPause();
	}
	bPausedForGeneration = false;
}

void ATileWorldGenerator::Destroyed()
{
	// The game mode can start generation before this actor gets its own BeginPlay (and hence EndPlay).
	// Removed while drawing in a world that goes on: finish the map now, or the grid would wait for it forever.
	const auto* World = GetWorld();
	auto* Visuals = IsValid(VisualGrid.Get()) ? VisualGrid.Get() : nullptr;
	float Fraction;
	if (Runner && LoadStep == ELoadStep::Drawing && Visuals && World && !World->bIsTearingDown)
	{
		Visuals->ContinueRebuild(UE_DOUBLE_BIG_NUMBER, Fraction);
	}
	if (Runner) StopGeneration();
	Super::Destroyed();
}

void ATileWorldGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Runner) StopGeneration();
	Super::EndPlay(EndPlayReason);
}

FIntPoint ATileWorldGenerator::FindHomeTile() const
{
	const auto* Start = UGameplayStatics::GetActorOfClass(this, APlayerStart::StaticClass());
	if (!Start) return FIntPoint::NoneValue;

	const auto Layout = MakeLayout();
	const auto Tile = Layout.WorldToTile(Start->GetActorLocation());
	return Layout.Contains(Tile) ? Tile : FIntPoint::NoneValue;
}

bool ATileWorldGenerator::PublishTiles(FTileGenerationContext& Context)
{
	auto* World = GetWorld();
	auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld || World->bIsTearingDown || IsActorBeingDestroyed()) return false;

	Published = FPublished();
	Published.Size = Context.Grid.GetSize();
	Published.Seed = Context.Seed;
	Published.Start = FPlatformTime::Seconds();
	ProtectOldFarm(*World, Published.Size);
	const auto TilesStart = FPlatformTime::Seconds();
	if (Context.Regions.IsEnabled() || KeptHome.IsSet()) RegionalFarm = Context.ChosenFarmSite;
	if (!Context.FarmSites.IsEmpty())
	{
		const int32 Good = Algo::CountIf(Context.FarmSites, [&Context](const FTileFarmSite& Site)
		{
			return Site.IsGood(Context.FarmSiteSettings);
		});
		UE_LOG(LogTileWorldGenerator, Display, TEXT("%d farm sites, %d good, best score %d"),
			Context.FarmSites.Num(), Good, Context.FarmSites[0].Score);
	}
	if (!Context.Resources.IsEmpty())
	{
		UE_LOG(LogTileWorldGenerator, Display, TEXT("%d resources"), Context.Resources.Num());
	}

	const auto Reserved = Context.GetReservedTiles();
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(UTileWorldSubsystem::SetGrid);
		TileWorld->SetGrid(MoveTemp(Context.Grid));
	}

	const auto ResourcesStart = FPlatformTime::Seconds();
	// After SetGrid: a new map clears the resources of the old one first.
	if (auto* ResourceWorld = World->GetSubsystem<UResourceSubsystem>())
	{
		ResourceWorld->SetGeneratedResources(Context.Resources);
	}
	// After SetGrid, which clears it: the save of this farm has to say where its home is.
	if (auto* Saves = World->GetSubsystem<UFarmSaveSubsystem>()) Saves->SetKeptHome(KeptHome);
	// After the resources, which it clears from the buildings, and after SetGrid, where the save system has
	// hashed the map: the buildings' tiles are not part of it.
	if (auto* VillageWorld = World->GetSubsystem<UVillageSubsystem>())
	{
		VillageWorld->BuildPlan(TileWorld->GetGrid(), Context.Villages, Context.Seed, Reserved, &Context.Town);
	}
	// After the villages, whose ground the bridges keep off.
	if (auto* BridgeWorld = World->GetSubsystem<UBridgeSubsystem>()) BridgeWorld->BuildPlan(TileWorld->GetGrid(), Context.Seed, Reserved);
	const auto End = FPlatformTime::Seconds();
	Published.SaveCheckMs = (TilesStart - Published.Start) * TileWorldGeneratorPrivate::MillisecondsPerSecond;
	Published.TilesMs = (ResourcesStart - TilesStart) * TileWorldGeneratorPrivate::MillisecondsPerSecond;
	Published.ResourcesMs = (End - ResourcesStart) * TileWorldGeneratorPrivate::MillisecondsPerSecond;
	return true;
}

TOptional<FVector> ATileWorldGenerator::FindStartFocus() const
{
	const auto* World = GetWorld();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	FTileFarmSite Farm;
	if (!TileWorld) return {};
	if (!FindChosenFarmSite(TileWorld->GetGrid(), Farm))
	{
		const auto* Start = TileWorld->GetGrid().FindTile(KeptHome.Start);
		return Start ? TOptional<FVector>(TileWorld->GetLayout().TileCenter(KeptHome.Start, Start->Height)) : TOptional<FVector>();
	}
	return TileWorld->GetLayout().TileCenter(Farm.GetCenter(), Farm.Level);
}

void ATileWorldGenerator::FinishPublishing(double InGenerationStart)
{
	const auto Now = FPlatformTime::Seconds();
	const auto TotalMs = (Now - Published.Start) * TileWorldGeneratorPrivate::MillisecondsPerSecond;
	const auto DataMs = Published.SaveCheckMs + Published.TilesMs + Published.ResourcesMs;
	UE_LOG(LogTileWorldGenerator, Display, TEXT("Published in %.1f ms: save check %.1f, tiles %.1f, resources %.1f, visuals %.1f over %d frames"),
		TotalMs, Published.SaveCheckMs, Published.TilesMs, Published.ResourcesMs, TotalMs - DataMs, Published.NumFrames);
	UE_LOG(LogTileWorldGenerator, Display, TEXT("World generated in %.3f s (%d x %d tiles, seed %d)"),
		Now - InGenerationStart, Published.Size.X, Published.Size.Y, Published.Seed);

	// Marks the end of generation in a CSV profile. The nightly perf test starts its frame capture on it
	// (-csvStartOnEvent=WorldGenerated), so the frames it measures are the generated world being played.
	CSV_EVENT_GLOBAL(TEXT("WorldGenerated"));
	OnTerrainGenerated.Broadcast();
}

void ATileWorldGenerator::CleanGeneratedWorld()
{
	StopGeneration();
	RegionalFarm.Reset();
	KeptHome = FFarmHome();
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
	RegionalFarm.Reset();
	KeptHome = FFarmHome();
	if (ChosenFarmSite == InSiteMin) return;
	Modify();
	ChosenFarmSite = InSiteMin;
}

bool ATileWorldGenerator::FindChosenFarmSite(const FTileGrid& InGrid, FTileFarmSite& OutSite) const
{
	const auto Min = GetChosenFarmSite();
	if (Min == FIntPoint::NoneValue) return false;

	const int32 Size = FMath::Max(FTileGenerationContext::MinFarmPlotSideTiles, FarmSiteSettings.PlotSize);
	const auto* First = InGrid.FindTile(Min);
	if (!First || !InGrid.Contains(Min + FIntPoint(Size - 1, Size - 1))) return false;

	for (int32 Y = Min.Y; Y < Min.Y + Size; ++Y)
	{
		for (int32 X = Min.X; X < Min.X + Size; ++X)
		{
			const auto& Tile = InGrid.GetTile(FIntPoint(X, Y));
			if (!TileFarmSites::IsFlatLand(Tile) || Tile.Height != First->Height) return false;
		}
	}

	OutSite = FTileFarmSite();
	OutSite.Min = Min;
	OutSite.Size = Size;
	OutSite.Level = First->Height;
	return true;
}

ATileVisualGrid* ATileWorldGenerator::FindVisualGrid()
{
	if (!IsValid(VisualGrid.Get()))
	{
		VisualGrid = Cast<ATileVisualGrid>(UGameplayStatics::GetActorOfClass(this, ATileVisualGrid::StaticClass()));
	}
	return VisualGrid;
}
