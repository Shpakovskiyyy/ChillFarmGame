#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// The length of a day per season: when the sun rises and sets. Pure rules over the season, they
// never touch the world and depend on nothing but the season, so nothing is saved.
namespace Daylight
{
	// The clock hour the sun rises (inclusive daylight start) and sets (exclusive daylight end).
	CHILLFARMGAME_API float SunriseHour(EFarmSeason InSeason);
	CHILLFARMGAME_API float SunsetHour(EFarmSeason InSeason);

	// Sunset minus sunrise for the season.
	CHILLFARMGAME_API float DaylightHours(EFarmSeason InSeason);

	// Whether a clock hour is daytime. The hour wraps around 24 (25 is 1:00), sunrise is daytime,
	// sunset is not.
	CHILLFARMGAME_API bool IsDaytime(float InClockHour, EFarmSeason InSeason);
}
