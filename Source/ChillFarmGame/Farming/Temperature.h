#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "WeatherRules.h"

// The temperature of a day in whole degrees Celsius, and what it does to a crop.
//
// Like the weather, the daily variation is a function of the world seed and the day number, so
// nothing is saved: a loaded farm is as warm as it was, and tomorrow's warmth is free.
struct FCropTemperatureRange
{
	// The temperatures the crop grows best at; both ends included.
	int32 Min = 5;
	int32 Max = 30;
};

namespace Temperature
{
	// The daily variation never goes past this many degrees either way.
	inline constexpr int32 MaxVariation = 3;

	// How far past the range's end the growth factor falls, in degrees: it reaches 0 this far out.
	inline constexpr int32 GrowthFalloffDegrees = 5;

	// A whole number of degrees, -MaxVariation to +MaxVariation, decided by the seed and the day.
	CHILLFARMGAME_API int32 GetDayVariation(int32 InSeed, int32 InDay);

	// The day's temperature: the season's base, the weather's offset, the height above the valley and
	// the day's variation (clamped to -MaxVariation..+MaxVariation). A height level below 0 counts as 0.
	CHILLFARMGAME_API int32 GetTemperature(EFarmSeason InSeason, EWeatherType InWeather, int32 InHeightLevel, int32 InVariation);

	// 1 inside the range; outside it, falls in a straight line to 0 at GrowthFalloffDegrees beyond the
	// end and stays 0 past that.
	CHILLFARMGAME_API float GetGrowthFactor(int32 InTemperature, const FCropTemperatureRange& InRange);

	// Frost is 0 degrees or colder. It kills a tender crop and never a hardy one.
	CHILLFARMGAME_API bool IsKilledByFrost(int32 InTemperature, bool bInHardy);
}
