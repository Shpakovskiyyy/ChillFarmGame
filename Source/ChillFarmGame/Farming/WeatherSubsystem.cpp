#include "WeatherSubsystem.h"

#include "DayCycleSubsystem.h"
#include "TileFarming.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"

#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGWeather, Log, All);


namespace WeatherSubsystemPrivate
{
	FString Describe(const FDayWeather& InWeather)
	{
		return WeatherRules::DescribeDay(InWeather).ToString();
	}

	TAutoConsoleVariable<int32> CVarForce(
		TEXT("CFG.Weather.Force"),
		0,
		TEXT("Debug: today's weather from dawn, whatever the seed says. 0 off, 1 clear, 2 cloudy, 3 rain, 4 storm."));

	// Today's weather with CFG.Weather.Force applied.
	FDayWeather ApplyForce(FDayWeather InWeather)
	{
		const int32 Forced = CVarForce.GetValueOnGameThread();
		if (Forced >= 1 && Forced <= 4)
		{
			InWeather.Type = static_cast<EWeatherType>(Forced - 1);
			InWeather.RainStart01 = 0.f;
		}
		return InWeather;
	}

	FAutoConsoleCommandWithWorld ReportCommand(
		TEXT("CFG.Weather.Report"),
		TEXT("Logs today's weather, the weather now and tomorrow's forecast."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* InWorld)
		{
			const UWeatherSubsystem* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
			if (!Weather || !Weather->HasSeed())
			{
				UE_LOG(LogCFGWeather, Warning, TEXT("No weather in this world: start Play first"));
				return;
			}
			const FWeatherNow Now = Weather->GetNow();
			UE_LOG(LogCFGWeather, Log, TEXT("Today: %s; now %s (%.0f%% turned to %s), ground %.0f%% wet, puddles %.0f%% full; tomorrow: %s"),
				*Describe(Weather->GetToday()), Now.bRaining ? TEXT("raining") : TEXT("dry"), Now.Blend * 100.f,
				*WeatherRules::GetName(Now.To).ToString(), Weather->GetWetness() * 100.f, Weather->GetPuddleLevel() * 100.f,
				*Describe(Weather->GetTomorrow()));
		}));
}


bool UWeatherSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// Weather only happens while playing, like the day cycle it follows.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UWeatherSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UTileWorldSubsystem* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	UDayCycleSubsystem* Days = Collection.InitializeDependency<UDayCycleSubsystem>();
	if (Tiles && Days) Bind(*Tiles, *Days);
}

void UWeatherSubsystem::Deinitialize()
{
	if (UTileWorldSubsystem* Tiles = TileWorld.Get()) Tiles->OnTileChanged.Remove(TileChangedHandle);
	Super::Deinitialize();
}

void UWeatherSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UDayCycleSubsystem& InDayCycle)
{
	if (UTileWorldSubsystem* Old = TileWorld.Get()) Old->OnTileChanged.Remove(TileChangedHandle);
	TileWorld = &InTileWorld;
	DayCycle = &InDayCycle;
	TileChangedHandle = InTileWorld.OnTileChanged.AddUObject(this, &UWeatherSubsystem::HandleTileChanged);
}

void UWeatherSubsystem::SetSeed(int32 InSeed)
{
	Seed = InSeed;
	bHasSeed = true;
}

TStatId UWeatherSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWeatherSubsystem, STATGROUP_Tickables);
}

void UWeatherSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay()) return;
	if (!bHasSeed) FindSeed();
	Update();
}

void UWeatherSubsystem::FindSeed()
{
	// The generator is a level actor; it exists once the level has loaded, after the subsystems.
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ATileWorldGenerator> It(World); It; ++It)
		{
			SetSeed(It->GetWorldSeed());
			return;
		}
	}
}

FDayWeather UWeatherSubsystem::GetToday() const
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	return WeatherSubsystemPrivate::ApplyForce(WeatherRules::GetWeatherForDay(Seed, Days ? Days->GetDay() : 1, Weights));
}

FDayWeather UWeatherSubsystem::GetTomorrow() const
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	return WeatherRules::GetWeatherForDay(Seed, (Days ? Days->GetDay() : 1) + 1, Weights);
}

FWeatherNow UWeatherSubsystem::GetNow() const
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	return WeatherRules::GetWeatherAt(GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

FDayWeather UWeatherSubsystem::GetYesterday() const
{
	// Before the first day there was no weather to remember.
	const UDayCycleSubsystem* Days = DayCycle.Get();
	const int32 Day = Days ? Days->GetDay() : 1;
	return Day > 1 ? WeatherRules::GetWeatherForDay(Seed, Day - 1, Weights) : FDayWeather();
}

float UWeatherSubsystem::GetWetness() const
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	return WeatherRules::GetWetness(GetYesterday(), GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

float UWeatherSubsystem::GetPuddleLevel() const
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	return WeatherRules::GetPuddleLevel(GetYesterday(), GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

void UWeatherSubsystem::Update()
{
	const UDayCycleSubsystem* Days = DayCycle.Get();
	if (!bHasSeed || !Days || !TileWorld.IsValid()) return;

	const int32 Day = Days->GetDay();
	if (ReportedDay != Day)
	{
		ReportedDay = Day;
		UE_LOG(LogCFGWeather, Log, TEXT("Day %d weather: %s; tomorrow: %s"), Day,
			*WeatherSubsystemPrivate::Describe(GetToday()), *WeatherSubsystemPrivate::Describe(GetTomorrow()));
	}

	if (!GetNow().bRaining)
	{
		PendingTiles.Reset();
		return;
	}

	if (RainedDay != Day)
	{
		// Also the path after loading a farm mid-rain: watering is only for dry farmland, so doing it
		// again changes nothing that the save already had.
		RainedDay = Day;
		PendingTiles.Reset();
		const int32 Watered = WaterDryFarmland();
		UE_LOG(LogCFGWeather, Log, TEXT("Day %d: rain began, %d farmland tiles watered"), Day, Watered);
	}
	else if (!PendingTiles.IsEmpty())
	{
		const TArray<FIntPoint> Tiles = MoveTemp(PendingTiles);
		WaterTiles(Tiles);
	}
}

void UWeatherSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	// Only land the farmer tills or a save brings back. The night's drying is a Simulation change and
	// must not be undone by rain that belonged to the day before.
	const ETileMutationSource Source = InChange.Context.Source;
	if (Source != ETileMutationSource::Gameplay && Source != ETileMutationSource::SaveGame) return;
	if (!TileFarming::CanWater(InChange.After)) return;
	if (RainedDay == 0 || !GetNow().bRaining) return;
	PendingTiles.AddUnique(InChange.Coordinates);
}

int32 UWeatherSubsystem::WaterDryFarmland()
{
	UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	const FTileGrid& Grid = Tiles->GetGrid();
	TArray<FIntPoint> Dry;
	const TConstArrayView<FTileData> AllTiles = Grid.GetTiles();
	for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
	{
		if (TileFarming::CanWater(AllTiles[Index])) Dry.Add(Grid.GetLayout().ToTile(Index));
	}
	return WaterTiles(Dry);
}

int32 UWeatherSubsystem::WaterTiles(TConstArrayView<FIntPoint> InTiles)
{
	UTileWorldSubsystem* Tiles = TileWorld.Get();
	if (!Tiles || InTiles.IsEmpty()) return 0;

	// A queued tile may have stopped being dry farmland since; rain only waters fields.
	const FTileGrid& Grid = Tiles->GetGrid();
	TArray<FIntPoint> Fields;
	Fields.Reserve(InTiles.Num());
	for (const FIntPoint& Tile : InTiles)
	{
		if (Grid.GetLayout().Contains(Tile) && TileFarming::CanWater(Grid.GetTile(Tile))) Fields.Add(Tile);
	}
	if (Fields.IsEmpty()) return 0;

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Simulation;
	Context.Step = TileFarming::RainStep;
	Context.Instigator = this;
	return Tiles->MutateTiles(Fields, TileFarming::MakeWater(), Context);
}
