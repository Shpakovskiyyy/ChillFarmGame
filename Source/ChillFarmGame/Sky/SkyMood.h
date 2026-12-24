#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"
#include "WeatherRules.h"


// What the mood of a moment follows.
struct FSkyMoodSources
{
	EFarmSeason Season = EFarmSeason::Spring;
	int32 DayOfSeason = 1;

	// 6 to 26, see FarmCalendar::ToClockHour.
	float ClockHour = FarmCalendar::DayStartHour;

	// 0 by day to 1 at full night (SkyMath::GetNightAmount).
	float Night = 0.f;

	bool bRaining = false;
	bool bRainedYesterday = false;
	float SnowCover = 0.f;
	int32 Temperature = 15;

	// The days' weather, and whether the sky is clear right now.
	EWeatherType Yesterday = EWeatherType::Clear;
	EWeatherType Today = EWeatherType::Clear;
	bool bClearSky = false;
};

// The small things in the air and on the ground at one moment.
struct FSkyMood
{
	// Morning fog and dew, 0..1.
	float Fog = 0.f;
	float Dew = 0.f;

	// How many to show around the farmer.
	int32 Fireflies = 0;
	int32 Leaves = 0;
	int32 Butterflies = 0;

	// How strong the lights in the sky are, 0..1.
	float Aurora = 0.f;
	float Rainbow = 0.f;
};

// One puff of a chimney's smoke.
struct FSmokePuff
{
	// From the chimney's top, in cm.
	FVector Offset = FVector::ZeroVector;
	// Of a 100 cm sphere.
	float Scale = 0.f;
};


// Puts the single rules (MorningFog, Dew, LeafFall, WildlifeRules, Aurora, Rainbow) together for the sky the farm
// really has: its sunset moves with the season, and rain, snow and frost matter. Pure and never saved.
namespace SkyMood
{
	inline constexpr int32 MaxFireflies = 26;
	inline constexpr int32 MaxLeaves = 36;
	inline constexpr int32 MaxButterflies = 8;

	// How wet full dew makes the ground look, as a share of soaked (MPC_Sky Wetness).
	inline constexpr float DewWetness = 0.35f;

	inline constexpr int32 PuffsPerChimney = 6;

	CHILLFARMGAME_API FSkyMood Get(const FSkyMoodSources& InSources);

	// A firefly's light, 0..1: it glows up and goes dark again, each at its own time.
	CHILLFARMGAME_API float GetFireflyGlow(float InSeconds, float InPhase);

	// One of a chimney's PuffsPerChimney puffs. InAmount is ChimneySmoke::Amount; InWind the way the wind blows
	// times its speed.
	CHILLFARMGAME_API FSmokePuff GetPuff(int32 InPuff, float InSeconds, float InAmount, const FVector2D& InWind);
}
