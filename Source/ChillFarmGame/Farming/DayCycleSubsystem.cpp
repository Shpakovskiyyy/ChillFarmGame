#include "DayCycleSubsystem.h"

#include "CropSubsystem.h"
#include "FarmlandRevert.h"
#include "SoilWater.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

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
	if (Tiles && CropWorld) Bind(*Tiles, *CropWorld, RevertSystem);
}

void UDayCycleSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UCropSubsystem& InCrops, UFarmlandRevertSubsystem* InRevert)
{
	TileWorld = &InTileWorld;
	Crops = &InCrops;
	Revert = InRevert;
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
	// Both growth and neglect use the water left at the end of the day, before evaporation.
	// Crops judge the season by the day that is ending.
	const int32 Grown = Crops.IsValid() ? Crops->GrowOvernight(Day) : 0;
	const int32 Reverted = Revert.IsValid() ? Revert->ProcessOvernight() : 0;

	int32 Evaporated = 0;
	if (auto* Tiles = TileWorld.Get())
	{
		const auto& Grid = Tiles->GetGrid();
		TArray<TPair<FIntPoint, FTileMutation>> Edits;
		const auto AllTiles = Grid.GetTiles();
		for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
		{
			const auto& Tile = AllTiles[Index];
			if (Tile.Type != ETileType::Farmland || !Tile.IsWet()) continue;

			const int32 Level = SoilWater::Evaporate(Tile.Water, Tile.Type, Tile.Moisture);
			Edits.Emplace(Grid.GetLayout().ToTile(Index), FTileMutation().SetWater(static_cast<uint8>(Level)));
		}

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Simulation;
		Context.Step = TileFarming::OvernightStep;
		Context.Instigator = this;
		Evaporated = Tiles->MutateTiles(Edits, Context);
	}

	OnNight.Broadcast(Day);

	++Day;
	SecondsIntoDay = 0.f;
	RestoredTimeOfDay01 = 0.f;
	UE_LOG(LogCFGDayCycle, Log, TEXT("Day %d: %d crops grew, %d tiles reverted, %d tiles lost water"),
		Day, Grown, Reverted, Evaporated);
	OnDayStarted.Broadcast(Day);
}
