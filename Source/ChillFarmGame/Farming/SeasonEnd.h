#pragma once

#include "CoreMinimal.h"

// How many days are left in the season, from the day number alone, as in DateText: day 1 is the
// first day of spring and every season is 28 days. Pure rules: nothing is saved and nothing reads
// the world.
namespace SeasonEnd
{
	// The days a season has.
	inline constexpr int32 DaysPerSeason = 28;

	// The days after today in the season. Day 1 gives 27, day 28 gives 0, day 29 (summer 1) gives
	// 27 again. A day below 1 gives 0.
	CHILLFARMGAME_API int32 DaysLeft(int32 InDay);

	// Whether a crop that needs InDaysToGrow days still has that many days left in its season
	// today. A negative growth need counts as 0.
	CHILLFARMGAME_API bool CanFinish(int32 InDaysToGrow, int32 InDay);
}
