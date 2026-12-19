#include "DayCycleSubsystem.h"

#include "Birds.h"
#include "CropSubsystem.h"
#include "FarmlandRevert.h"
#include "PathWearSubsystem.h"
#include "PlaceableSubsystem.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGDayCycle, Log, All);


namespace DayCyclePrivate
{
	TAutoConsoleVariable<float> CVarDayLengthSeconds(
		TEXT("CFG.Farming.DayLengthSeconds"),
		600.f,
		TEXT("Real seconds one game day lasts. 0 stops the clock: days then only change with CFG.Farming.NextDay."));

	FAutoConsoleCommandWithWorld NextDayCommand(
		TEXT("CFG.Farming.NextDay"),
		TEXT("Skips to the next morning: watered crops grow and the land dries."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
			if (DayCycle)
			{
				DayCycle->StartNextDay();
			}
			else
			{
				UE_LOG(LogCFGDayCycle, Warning, TEXT("No day cycle in this world: start Play first"));
			}
		}));
}


bool UDayCycleSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Time only passes while playing.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDayCycleSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* CropWorld = Collection.InitializeDependency<UCropSubsystem>();
	auto* RevertSystem = Collection.InitializeDependency<UFarmlandRevertSubsystem>();
	auto* PlaceableWorld = Collection.InitializeDependency<UPlaceableSubsystem>();
	auto* WearSystem = Collection.InitializeDependency<UPathWearSubsystem>();
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld, RevertSystem, PlaceableWorld, WearSystem);
}

void UDayCycleSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UFarmlandRevertSubsystem* InRevert,
	UPlaceableSubsystem* InPlaceables, UPathWearSubsystem* InPathWear)
{
	TileWorld = &InTileWorld;
	Crops = &InCrops;
	Revert = InRevert;
	Placeables = InPlaceables;
	PathWear = InPathWear;
}

TStatId UDayCycleSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDayCycleSubsystem, STATGROUP_Tickables);
}

float UDayCycleSubsystem::GetDayLengthSeconds()
{
	return FMath::Max(0.f, DayCyclePrivate::CVarDayLengthSeconds.GetValueOnGameThread());
}

float UDayCycleSubsystem::GetTimeOfDay01() const
{
	const auto Length = GetDayLengthSeconds();
	return Length > 0.f ? FMath::Clamp(SecondsIntoDay / Length, 0.f, 1.f) : 0.f;
}

void UDayCycleSubsystem::RestoreTime(int32 InDay, float InSecondsIntoDay)
{
	Day = FMath::Max(1, InDay);
	SecondsIntoDay = FMath::Max(0.f, InSecondsIntoDay);
}

void UDayCycleSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const auto* World = GetWorld();
	const auto Length = GetDayLengthSeconds();
	if (!World || !World->HasBegunPlay() || World->IsPaused() || Length <= 0.f) return;

	SecondsIntoDay += DeltaTime;
	if (SecondsIntoDay >= Length) StartNextDay();
}

void UDayCycleSubsystem::StartNextDay()
{
	// Crops first: they grow from the water they got today, before the land dries. The night belongs
	// to the day that is ending, so that is the day the crops judge the season by.
	// The weather depends on this clock, so it is looked up now rather than in Initialize.
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	const auto bHasWeather = Weather && Weather->HasSeed();
	TSet<FIntPoint> Visited;
	if (bHasWeather && Crops.IsValid())
	{
		const auto Scarecrows = Placeables.IsValid() ? Placeables->GetTilesOf(EPlaceableKind::Scarecrow) : TArray<FIntPoint>();
		Visited = Birds::GetVisited(Weather->GetSeed(), Day, Crops->GetGrowingTonight(Day), Scarecrows);
	}
	BirdVisits = Visited.Num();
	const int32 Grown = Crops.IsValid() ? Crops->GrowOvernight(Day, Visited) : 0;

	// Untended farmland next: it must judge the night while the day's watering is still on the tiles,
	// before the drying block clears the Watered flag.
	const int32 Reverted = Revert.IsValid() ? Revert->ProcessOvernight() : 0;

	int32 Dried = 0;
	if (auto* Tiles = TileWorld.Get())
	{
		const auto& Grid = Tiles->GetGrid();
		TArray<FIntPoint> Watered;
		const auto AllTiles = Grid.GetTiles();
		for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
		{
			if (AllTiles[Index].IsWet()) Watered.Add(Grid.GetLayout().ToTile(Index));
		}

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Simulation;
		Context.Step = TileFarming::OvernightStep;
		Context.Instigator = this;
		Dried = Tiles->MutateTiles(Watered, TileFarming::MakeDry(), Context);
	}

	// Placed things judge the day that is ending. The sprinklers come last: the land has just dried.
	if (Placeables.IsValid()) Placeables->PassNight(Day, bHasWeather ? Weather->GetToday().Type : EWeatherType::Clear);
	if (PathWear.IsValid()) PathWear->PassNight();
	if (Placeables.IsValid()) Placeables->WaterFields();

	OnNight.Broadcast(Day);

	++Day;
	SecondsIntoDay = 0.f;
	UE_LOG(LogCFGDayCycle, Log, TEXT("Day %d: %d crops grew, %d tiles reverted, %d tiles dried"), Day, Grown, Reverted, Dried);
	OnDayStarted.Broadcast(Day);
}
