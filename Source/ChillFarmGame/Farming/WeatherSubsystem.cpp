#include "WeatherSubsystem.h"

#include "DayCycleSubsystem.h"
#include "Heatwave.h"
#include "NightFrost.h"
#include "SnowRules.h"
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
		TEXT("Debug: today's weather from dawn, whatever the seed says. 0 off, 1 clear, 2 cloudy, 3 rain, 4 storm, 5 snow, 6 sunny (clear without clouds)."));

	TAutoConsoleVariable<bool> CVarForceFrost(
		TEXT("CFG.Weather.ForceFrost"),
		false,
		TEXT("Debug: every night freezes, whatever the season."));

	// Today's weather with CFG.Weather.Force applied.
	FDayWeather ApplyForce(FDayWeather InWeather)
	{
		const int32 Forced = CVarForce.GetValueOnGameThread();
		constexpr int32 ForceSunny = 6;
		if (Forced == ForceSunny)
		{
			InWeather.Type = EWeatherType::Clear;
			InWeather.Cloudiness = 0.f;
		}
		else if (Forced >= 1 && Forced < ForceSunny)
		{
			InWeather.Cloudiness = 1.f;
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
			const auto* Weather = InWorld ? InWorld->GetSubsystem<UWeatherSubsystem>() : nullptr;
			if (!Weather || !Weather->HasSeed())
			{
				UE_LOG(LogCFGWeather, Warning, TEXT("No weather in this world: start Play first"));
				return;
			}
			const auto Now = Weather->GetNow();
			UE_LOG(LogCFGWeather, Log, TEXT("Today: %s, %d C, %d C at night; now %s (%.0f%% turned to %s), ground %.0f%% wet, puddles %.0f%% full, snow %.0f%%; tomorrow: %s"),
				*Describe(Weather->GetToday()), Weather->GetTemperature(), Weather->GetNightTemperature(), Now.bRaining ? TEXT("raining") : TEXT("dry"), Now.Blend * 100.f,
				*WeatherRules::GetName(Now.To).ToString(), Weather->GetWetness() * 100.f, Weather->GetPuddleLevel() * 100.f, Weather->GetSnowCover() * 100.f,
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

	auto* Tiles = Collection.InitializeDependency<UTileWorldSubsystem>();
	auto* Days = Collection.InitializeDependency<UDayCycleSubsystem>();
	if (Tiles && Days) Bind(*Tiles, *Days);
}

void UWeatherSubsystem::Deinitialize()
{
	if (auto* Tiles = TileWorld.Get()) Tiles->OnTileChanged.Remove(TileChangedHandle);
	Super::Deinitialize();
}

void UWeatherSubsystem::Bind(UTileWorldSubsystem& InTileWorld, UDayCycleSubsystem& InDayCycle)
{
	if (auto* Old = TileWorld.Get()) Old->OnTileChanged.Remove(TileChangedHandle);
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

	const auto* World = GetWorld();
	if (!World || !World->HasBegunPlay()) return;
	if (!bHasSeed) FindSeed();
	Update();
}

void UWeatherSubsystem::FindSeed()
{
	// The generator is a level actor; it exists once the level has loaded, after the subsystems.
	auto* World = GetWorld();
	if (!World) return;

	for (TActorIterator<ATileWorldGenerator> It(World); It; ++It)
	{
		SetSeed(It->GetWorldSeed());
		return;
	}
}

int32 UWeatherSubsystem::GetDay() const
{
	const auto* Days = DayCycle.Get();
	return Days ? Days->GetDay() : 1;
}

FDayWeather UWeatherSubsystem::GetWeatherFor(int32 InDay) const
{
	return WeatherRules::GetWeatherForDay(Seed, InDay, Weights.IsSet() ? Weights.GetValue() : WeatherRules::GetSeasonWeights(FarmCalendar::GetSeason(InDay)));
}

FDayWeather UWeatherSubsystem::GetToday() const
{
	return WeatherSubsystemPrivate::ApplyForce(GetWeatherFor(GetDay()));
}

FDayWeather UWeatherSubsystem::GetTomorrow() const
{
	return GetWeatherFor(GetDay() + 1);
}

FWeatherNow UWeatherSubsystem::GetNow() const
{
	const auto* Days = DayCycle.Get();
	return WeatherRules::GetWeatherAt(GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

FDayWeather UWeatherSubsystem::GetYesterday() const
{
	// Before the first day there was no weather to remember.
	const int32 Day = GetDay();
	return Day > 1 ? GetWeatherFor(Day - 1) : FDayWeather();
}

float UWeatherSubsystem::GetWetness() const
{
	const auto* Days = DayCycle.Get();
	return WeatherRules::GetWetness(GetYesterday(), GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

float UWeatherSubsystem::GetPuddleLevel() const
{
	const auto* Days = DayCycle.Get();
	return WeatherRules::GetPuddleLevel(GetYesterday(), GetToday(), Days ? Days->GetTimeOfDay01() : 0.f);
}

float UWeatherSubsystem::GetSnowCover() const
{
	const auto* Days = DayCycle.Get();
	const auto Hour = FarmCalendar::ToClockHour(Days ? Days->GetTimeOfDay01() : 0.f);
	return SnowRules::GetCover(GetYesterday().Type, GetToday().Type, Hour - FarmCalendar::DayStartHour);
}

int32 UWeatherSubsystem::GetTemperature() const
{
	return NightFrost::GetDayTemperature(Seed, GetDay(), GetToday().Type);
}

int32 UWeatherSubsystem::GetHotDays() const
{
	// Past this many the soil dries no faster.
	constexpr int32 MaxCounted = 10;
	int32 HotDays = 0;
	const int32 Today = GetDay();
	for (int32 Day = Today; Day >= 1 && HotDays < MaxCounted; --Day)
	{
		const auto Type = Day == Today ? GetToday().Type : GetWeatherFor(Day).Type;
		if (NightFrost::GetDayTemperature(Seed, Day, Type) < Heatwave::HotTemperature) break;
		++HotDays;
	}
	return HotDays;
}

int32 UWeatherSubsystem::GetNightTemperature() const
{
	const int32 Night = NightFrost::GetNightTemperature(Seed, GetDay(), GetToday().Type);
	return WeatherSubsystemPrivate::CVarForceFrost.GetValueOnGameThread() ? FMath::Min(Night, 0) : Night;
}

void UWeatherSubsystem::Update()
{
	const auto* Days = DayCycle.Get();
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
		if (RainedDay == INDEX_NONE) RainedDay = 0;
		PendingTiles.Reset();
		return;
	}

	if (RainedDay != Day)
	{
		// Once per rainy day, including fields that still hold water from earlier days.
		PendingTiles.Reset();
		const int32 Watered = WaterDryFarmland();
		RainedDay = Day;
		UE_LOG(LogCFGWeather, Log, TEXT("Day %d: rain began, %d farmland tiles watered"), Day, Watered);
	}
	else if (!PendingTiles.IsEmpty())
	{
		const auto Tiles = MoveTemp(PendingTiles);
		WaterTiles(Tiles);
	}
}

void UWeatherSubsystem::HandleTileChanged(const FTileChange& InChange)
{
	if (InChange.Context.Source == ETileMutationSource::SaveGame)
	{
		// The save restores the clock after the tile batch. Check it on the next update.
		RainedDay = INDEX_NONE;
		PendingTiles.Reset();
		return;
	}

	// Only newly tilled fields get rain here. A pour must not queue a second dose.
	if (InChange.Context.Source != ETileMutationSource::Gameplay) return;
	if (InChange.Before.Type == ETileType::Farmland || !TileFarming::CanWater(InChange.After)) return;
	if (!DayCycle.IsValid() || RainedDay != DayCycle->GetDay() || !GetNow().bRaining) return;
	PendingTiles.AddUnique(InChange.Coordinates);
}

int32 UWeatherSubsystem::WaterDryFarmland()
{
	auto* Tiles = TileWorld.Get();
	if (!Tiles) return 0;

	// A mid-rain save already includes the rain. A dawn autosave precedes the first weather update.
	const auto bLoadedInRain = RainedDay == INDEX_NONE && DayCycle.IsValid()
		&& DayCycle->GetRestoredTimeOfDay01() > GetToday().RainStart01;
	const auto& Grid = Tiles->GetGrid();
	TArray<FIntPoint> Fields;
	const auto AllTiles = Grid.GetTiles();
	for (int32 Index = 0; Index < AllTiles.Num(); ++Index)
	{
		const auto& Tile = AllTiles[Index];
		if (Tile.Type != ETileType::Farmland || (bLoadedInRain && Tile.IsWet())) continue;

		Fields.Add(Grid.GetLayout().ToTile(Index));
	}
	return WaterTiles(Fields);
}

int32 UWeatherSubsystem::WaterTiles(TConstArrayView<FIntPoint> InTiles)
{
	auto* Tiles = TileWorld.Get();
	if (!Tiles || InTiles.IsEmpty()) return 0;

	// A queued field may have changed since it was tilled. Use its level now.
	const auto& Grid = Tiles->GetGrid();
	const int32 Amount = TileFarming::GetRainWaterAmount();
	TArray<TPair<FIntPoint, FTileMutation>> Edits;
	Edits.Reserve(InTiles.Num());
	for (const auto& Point : InTiles)
	{
		const auto* Tile = Grid.FindTile(Point);
		if (!Tile || Tile->Type != ETileType::Farmland) continue;

		Edits.Emplace(Point, TileFarming::MakeWater(*Tile, Amount));
	}
	if (Edits.IsEmpty()) return 0;

	FTileChangeContext Context;
	Context.Source = ETileMutationSource::Simulation;
	Context.Step = TileFarming::RainStep;
	Context.Instigator = this;
	return Tiles->MutateTiles(Edits, Context);
}
