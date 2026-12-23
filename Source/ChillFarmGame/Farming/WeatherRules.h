#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"

#include "WeatherRules.generated.h"

// Snow comes after Storm so the values already saved by assets stay valid.
UENUM(BlueprintType)
enum class EWeatherType : uint8
{
	Clear,
	Cloudy,
	Rain,
	Storm,
	Snow,
};


// How often each weather comes, as relative weights (they need not add up to 100). Data, so seasons
// can bring their own set later.
USTRUCT(BlueprintType)
struct FWeatherWeights
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float Clear = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float Cloudy = 25.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float Rain = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float Storm = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather", meta = (ClampMin = "0"))
	float Snow = 0.f;
};


// One day's weather, all of it decided by the world seed and the day number.
struct FDayWeather
{
	EWeatherType Type = EWeatherType::Clear;

	// Rain and storm days: the time of day (0..1) the rain begins. The day is cloudy until then.
	float RainStart01 = 0.f;

	// World yaw the wind blows towards that day, in degrees.
	float WindYaw = 0.f;

	// Clear days only: how cloudy the day is for its weather. The look's cloud cover is multiplied by it; 0 is a
	// sunny day without a single cloud (SunnyShare of the clear days).
	float Cloudiness = 1.f;

	// How windy the day is for its weather: the weather's wind speed is multiplied by this, so a clear
	// day can be still or breezy (MinDayWindStrength..MaxDayWindStrength, mostly towards the calm end).
	float WindStrength = 1.f;
};


// The weather at one moment: what the sky blends from and to, and whether it rains.
struct FWeatherNow
{
	EWeatherType From = EWeatherType::Clear;
	EWeatherType To = EWeatherType::Clear;

	// 0 shows From, 1 shows To. It ramps over TransitionDays once the rain begins.
	float Blend = 1.f;

	bool bRaining = false;

	// Scales the cloud cover of clear weather (FDayWeather::Cloudiness).
	float Cloudiness = 1.f;
};


// The weather's rules, apart from any world: a day's weather is a pure function of the world seed and
// the day number, so it is never saved, a load gets the same weather, and tomorrow's forecast is free.
namespace WeatherRules
{
	// How long the sky takes to turn when the rain begins, as a share of the day (about 30 game minutes).
	inline constexpr float TransitionDays = 0.025f;

	// The range of a day's wind strength (FDayWeather::WindStrength). The roll is squared, so calm days
	// are the common ones and breezy days the exception: the median day blows at about 0.65.
	inline constexpr float MinDayWindStrength = 0.5f;
	inline constexpr float MaxDayWindStrength = 1.1f;

	// Share of clear days with no cloud at all, and the range of cloudiness the rest are spread over.
	inline constexpr float SunnyShare = 0.45f;
	inline constexpr float MinDayCloudiness = 0.5f;
	inline constexpr float MaxDayCloudiness = 1.4f;

	// Share of rain and storm days whose rain is already falling at dawn.
	inline constexpr float RainAtDawnChance = 0.35f;

	// The rest start between these times of day.
	inline constexpr float EarliestRainStart01 = 0.1f;
	inline constexpr float LatestRainStart01 = 0.6f;

	// A well-mixed number in 0..1 for a seed, a day and a purpose (Salt), so each roll of a day is
	// independent of the others and of neighbouring days.
	CHILLFARMGAME_API float Roll01(int32 InSeed, int32 InDay, uint32 InSalt);

	// The weather a roll (0..1) lands on, in proportion to the weights. All weights 0 gives Clear.
	CHILLFARMGAME_API EWeatherType Pick(const FWeatherWeights& InWeights, float InRoll01);

	// How often each weather comes in a season, as relative weights. Snow comes in winter only.
	CHILLFARMGAME_API FWeatherWeights GetSeasonWeights(EFarmSeason InSeason);

	CHILLFARMGAME_API FDayWeather GetWeatherForDay(int32 InSeed, int32 InDay, const FWeatherWeights& InWeights);

	CHILLFARMGAME_API FWeatherNow GetWeatherAt(const FDayWeather& InDay, float InTimeOfDay01);

	// How long the ground takes to soak once the rain begins, and to dry the morning after a wet day,
	// as shares of the day (about 48 game minutes and 3 game hours).
	inline constexpr float WetRampDays = 0.04f;
	inline constexpr float DryDays = 0.15f;

	// How wet the ground looks, 0..1. Like the weather, a function of the days and the time only, so
	// it needs no saving and is right after a load.
	CHILLFARMGAME_API float GetWetness(const FDayWeather& InYesterday, const FDayWeather& InToday, float InTimeOfDay01);

	// Puddles fill more slowly than the ground soaks and outlast it: about 3 game hours of rain fills
	// them, and the morning after a wet day they shrink away over about 8 hours. A storm fills them
	// fuller than rain (the share of each tile's capacity they reach).
	inline constexpr float PuddleFillDays = 0.12f;
	inline constexpr float PuddleDryDays = 0.35f;
	inline constexpr float RainPuddleLevel = 0.75f;
	inline constexpr float StormPuddleLevel = 1.f;

	// How full the puddles are, 0..1 (M_TileColor shows each tile's capacity times this). A function of
	// the days and the time only, like the wetness: nothing to save, right after a load.
	CHILLFARMGAME_API float GetPuddleLevel(const FDayWeather& InYesterday, const FDayWeather& InToday, float InTimeOfDay01);

	CHILLFARMGAME_API bool IsWet(EWeatherType InType);

	// A clear day without clouds. It is still Clear to every rule (frost, rainbows, crops); only the sky
	// and the name differ.
	CHILLFARMGAME_API bool IsSunny(EWeatherType InType, float InCloudiness);

	CHILLFARMGAME_API FText GetName(EWeatherType InType);

	// A day's weather for the player: "Sunny", "Clear", "Rain all day", "Storm from 14:30".
	CHILLFARMGAME_API FText DescribeDay(const FDayWeather& InDay);

	// What the sky is doing now, in one word: the weather it has turned to, or the one before.
	CHILLFARMGAME_API FText DescribeNow(const FWeatherNow& InNow);
}
