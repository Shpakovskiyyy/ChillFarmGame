#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WeatherRules.h"
#include "WeatherSubsystem.generated.h"

class UDayCycleSubsystem;
class UTileWorldSubsystem;
struct FTileChange;


// Today's weather and what it does to the farm.
//
// The weather itself is WeatherRules on the world seed and the day number: nothing is saved, and a
// loaded farm gets the same weather. What this adds is the gameplay: once the day's rain begins, every
// dry farmland tile is watered in one MutateTiles call (Simulation / Rain), and farmland tilled (or
// loaded) while it still rains is watered too. The night dries the land as on any other day.
UCLASS()
class CHILLFARMGAME_API UWeatherSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// Uses these systems. Done by Initialize in a real world; tests call it on their own.
	void Bind(UTileWorldSubsystem& InTileWorld, UDayCycleSubsystem& InDayCycle);

	// The world seed the weather follows. A real world takes it from its ATileWorldGenerator.
	void SetSeed(int32 InSeed);

	// Waters the farm if it rains now. Tick calls it every frame; tests call it directly.
	void Update();

public:
	FDayWeather GetYesterday() const;
	FDayWeather GetToday() const;
	FDayWeather GetTomorrow() const;
	FWeatherNow GetNow() const;

	// How wet the ground looks now, 0..1 (WeatherRules::GetWetness).
	float GetWetness() const;

	// How full the puddles are now, 0..1 (WeatherRules::GetPuddleLevel).
	float GetPuddleLevel() const;

	// How much snow lies on the ground now, 0..1 (SnowRules::GetCover).
	float GetSnowCover() const;

	// Today's temperature on the farm, and the coldest of the night that follows, in degrees Celsius
	// (NightFrost). The night freezes at 0 or below.
	int32 GetTemperature() const;
	int32 GetNightTemperature() const;
	bool IsFrostTonight() const { return GetNightTemperature() <= 0; }

	// Hot days in a row up to and including today (Heatwave).
	int32 GetHotDays() const;

	bool HasSeed() const { return bHasSeed; }
	int32 GetSeed() const { return Seed; }

public:
	// How often each weather comes. Unset: as the season has it (WeatherRules::GetSeasonWeights).
	TOptional<FWeatherWeights> Weights;

private:
	int32 GetDay() const;
	FDayWeather GetWeatherFor(int32 InDay) const;
	void FindSeed();
	void HandleTileChanged(const FTileChange& InChange);
	int32 WaterDryFarmland();
	int32 WaterTiles(TConstArrayView<FIntPoint> InTiles);

	TWeakObjectPtr<UTileWorldSubsystem> TileWorld;
	TWeakObjectPtr<UDayCycleSubsystem> DayCycle;
	FDelegateHandle TileChangedHandle;

	int32 Seed = 0;
	bool bHasSeed = false;

	// The day whose rain has watered the farm already, so it happens once per rainy day.
	int32 RainedDay = 0;

	// The day whose weather was last written to the log.
	int32 ReportedDay = 0;

	// Farmland that turned up dry while it rains, watered on the next update rather than inside the
	// change broadcast that reported it.
	TArray<FIntPoint> PendingTiles;
};
