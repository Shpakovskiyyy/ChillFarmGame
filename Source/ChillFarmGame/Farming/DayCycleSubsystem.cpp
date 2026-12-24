#include "DayCycleSubsystem.h"

#include "AnimalSubsystem.h"
#include "Birds.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmCalendar.h"
#include "FarmerRules.h"
#include "FarmlandRevert.h"
#include "Heatwave.h"
#include "PathWearSubsystem.h"
#include "PlaceableSubsystem.h"
#include "SoilFertility.h"
#include "SoilWater.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"
#include "VillageLifeSubsystem.h"
#include "WeatherSubsystem.h"
#include "WeedRules.h"
#include "WildSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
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
		TEXT("Skips to the next morning: crops grow and soil water evaporates."),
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
	auto* AnimalSystem = Collection.InitializeDependency<UAnimalSubsystem>();
	auto* PlaceableWorld = Collection.InitializeDependency<UPlaceableSubsystem>();
	auto* WearSystem = Collection.InitializeDependency<UPathWearSubsystem>();
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld, RevertSystem, PlaceableWorld, WearSystem, AnimalSystem);
}

void UDayCycleSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UFarmlandRevertSubsystem* InRevert,
	UPlaceableSubsystem* InPlaceables, UPathWearSubsystem* InPathWear, UAnimalSubsystem* InAnimals)
{
	TileWorld = &InTileWorld;
	Crops = &InCrops;
	Revert = InRevert;
	Placeables = InPlaceables;
	PathWear = InPathWear;
	Animals = InAnimals;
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
	RestoredTimeOfDay01 = GetTimeOfDay01();
}

float UDayCycleSubsystem::GetHoursLeft() const
{
	const auto Length = GetDayLengthSeconds();
	return Length > 0.f ? FarmerRules::SecondsToHours(Length - SecondsIntoDay, Length) : 0.f;
}

bool UDayCycleSubsystem::PassHours(float InHours)
{
	if (InHours <= 0.f || InHours >= GetHoursLeft()) return false;

	SecondsIntoDay += FarmerRules::HoursToSeconds(InHours, GetDayLengthSeconds());
	return true;
}

void UDayCycleSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const auto* World = GetWorld();
	const auto Length = GetDayLengthSeconds();
	if (!World || !World->HasBegunPlay() || World->IsPaused() || bStopped || Length <= 0.f) return;

	SecondsIntoDay += DeltaTime;
	if (SecondsIntoDay >= Length) StartNextDay();
}

void UDayCycleSubsystem::StartNextDay()
{
	// Growth, birds and neglect all use the water left at the end of the day, before evaporation.
	// Crops judge the season by the day that is ending.
	// The weather depends on this clock, so it is looked up now rather than in Initialize.
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	const auto bHasWeather = Weather && Weather->HasSeed();

	// The sprinklers left room for today's rain, but whoever goes to bed before it starts never gets it.
	if (Placeables.IsValid() && bHasWeather && WeatherRules::IsWet(Weather->GetToday().Type)) Placeables->WaterFields();

	const auto Growing = Crops.IsValid() ? Crops->GetGrowingTonight(Day) : TArray<FIntPoint>();
	TSet<FIntPoint> Visited;
	if (bHasWeather && Crops.IsValid())
	{
		const auto Scarecrows = Placeables.IsValid() ? Placeables->GetTilesOf(EPlaceableKind::Scarecrow) : TArray<FIntPoint>();
		Visited = Birds::GetVisited(Weather->GetSeed(), Day, Growing, Scarecrows);
	}
	BirdVisits = Visited.Num();
	// Asked before the night: a crop that ripens or freezes has still fed on the soil.
	TMap<FIntPoint, ECropDemand> Demands;
	for (const auto& Tile : Growing) if (!Visited.Contains(Tile)) Demands.Add(Tile, Crops->FindCrop(Tile)->Type->Demand);

	// The weeds that stood beside the crops today, before the night grows or ends any.
	TMap<FIntPoint, WeedRules::FDrain> Drains;
	if (Crops.IsValid() && Revert.IsValid())
	{
		for (const auto& Pair : Crops->GetCrops())
		{
			const int32 Weedy = Revert->CountWeedsBeside(Pair.Key);
			if (Weedy > 0) Drains.Add(Pair.Key, WeedRules::GetDrain(Weedy));
		}
	}

	TMap<FIntPoint, const UCropType*> Fallen;
	const int32 Grown = Crops.IsValid() ? Crops->GrowOvernight(Day, Visited, &Fallen) : 0;
	StormHits = 0;
	NewGiants = 0;
	if (Crops.IsValid() && bHasWeather && Weather->GetToday().Type == EWeatherType::Storm)
	{
		StormHits = Crops->HitByStorm(Weather->GetSeed(), Day, Placeables.IsValid() ? Placeables->GetTilesOf(EPlaceableKind::Fence) : TArray<FIntPoint>());
	}
	// After growth: a watered crop heals first, then the pests eat. Before the seedlings below, so that none comes up infested.
	const int32 Pests = Crops.IsValid() && bHasWeather
		? Crops->PassPestNight(Weather->GetSeed(), Day, Placeables.IsValid() ? Placeables->GetTilesOf(EPlaceableKind::Scarecrow) : TArray<FIntPoint>()) : 0;
	// Before the neglected land: a field where a seedling came up is not empty tonight.
	int32 Sown = 0;
	if (!Fallen.IsEmpty() && bHasWeather)
	{
		const auto Weedy = Revert.IsValid() ? TSet<FIntPoint>(Revert->GetWeedyTiles()) : TSet<FIntPoint>();
		Sown = Crops->SowFallen(Weather->GetSeed(), Day, Fallen, Weedy);
	}
	const int32 Reverted = Revert.IsValid() ? Revert->ProcessOvernight() : 0;
	// After the neglected land: a field the frost empties was not neglected tonight.
	FrostKills = Crops.IsValid() && bHasWeather ? Crops->Freeze(Weather->GetNightTemperature()) : 0;

	const auto WaterNeed = Heatwave::WaterNeed(bHasWeather ? Weather->GetHotDays() : 0);
	int32 FieldsChanged = 0;
	if (auto* Tiles = TileWorld.Get())
	{
		const auto& Grid = Tiles->GetGrid();
		TArray<TPair<FIntPoint, FTileMutation>> Edits;
		const auto AllTiles = Grid.GetTiles();
		for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
		{
			const auto& Tile = AllTiles[Index];
			if (Tile.Type != ETileType::Farmland) continue;

			const auto Coordinates = Grid.GetLayout().ToTile(Index);
			const auto* Demand = Demands.Find(Coordinates);
			const auto Drain = Drains.FindRef(Coordinates);
			if (!Tile.IsWet() && !Demand && Drain.Fertility == 0) continue;

			const int32 Lost = FMath::RoundToInt32(SoilWater::GetEvaporation(Tile.Type, Tile.Moisture) * WaterNeed);
			auto Mutation = FTileMutation().SetWater(static_cast<uint8>(SoilWater::Add(Tile.Water, -Lost - Drain.Water)));
			const int32 Fed = Demand ? SoilFertility::AfterGrowthNight(Tile.Fertility, *Demand, SoilFertility::RestoredFertility) : Tile.Fertility;
			if (Demand || Drain.Fertility > 0) Mutation.SetFertility(static_cast<uint8>(FMath::Max(0, Fed - Drain.Fertility)));
			Edits.Emplace(Coordinates, Mutation);
		}

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Simulation;
		Context.Step = TileFarming::OvernightStep;
		Context.Instigator = this;
		FieldsChanged = Tiles->MutateTiles(Edits, Context);
	}

	// Placed things judge the day that is ending. The sprinklers come last: the land has just dried.
	// They leave room for tomorrow's rain, which would drown a field that is already wet enough.
	if (Placeables.IsValid()) Placeables->PassNight(Day, bHasWeather ? Weather->GetToday().Type : EWeatherType::Clear);
	if (PathWear.IsValid()) PathWear->PassNight();
	const auto bRainTomorrow = bHasWeather && WeatherRules::IsWet(Weather->GetTomorrow().Type);
	if (Placeables.IsValid()) Placeables->WaterFields(bRainTomorrow ? TileFarming::GetRainWaterAmount() : 0);

	// Before OnNight and the morning's autosave, so the save has the eggs.
	if (Animals.IsValid()) Animals->RunNight(Day);

	if (auto* Village = GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr) Village->Change().RunNight(Day);

	OnNight.Broadcast(Day);

	++Day;
	SecondsIntoDay = 0.f;
	RestoredTimeOfDay01 = 0.f;
	// After the frost and the pests, and before the morning's autosave.
	NewGiants = Crops.IsValid() ? Crops->FormGiants(Day) : 0;
	UE_LOG(LogCFGDayCycle, Log, TEXT("Day %d: %d crops grew, %d fell and %d seeded themselves, %d froze, %d hit by the storm, %d with pests, %d tiles reverted, %d fields dried or changed soil"),
		Day, Grown, Fallen.Num(), Sown, FrostKills, StormHits, Pests, Reverted, FieldsChanged);

	// Before the morning's autosave.
	if (auto* Wild = GetWorld() ? GetWorld()->GetSubsystem<UWildSubsystem>() : nullptr)
	{
		const auto* Player = GetWorld()->GetFirstPlayerController();
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		FIntPoint Standing;
		const auto bStands = Pawn && TileWorld.IsValid() && TileWorld->FindTileAt(Pawn->GetActorLocation(), &Standing);
		Wild->StartDay(Day, bHasWeather ? Weather->GetSeed() : 0, bHasWeather && WeatherRules::IsWet(Weather->GetYesterday().Type),
			bStands ? TOptional<FIntPoint>(Standing) : TOptional<FIntPoint>());
	}
	OnDayStarted.Broadcast(Day);
}
