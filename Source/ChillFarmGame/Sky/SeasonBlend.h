#pragma once

#include "CoreMinimal.h"

// How far the current season is toward the next one, so visuals can lerp colours. A season is
// 28 days; the blend is 0.25, 0.5, 0.75, 1.0 on the last four days (25 to 28) and 0 otherwise.
// Like the weather, it is a function of the day number only, so nothing is saved.
namespace SeasonBlend
{
	// Days in a season.
	inline constexpr int32 DaysPerSeason = 28;

	// The first day the blend runs from.
	inline constexpr int32 BlendFirstDay = DaysPerSeason - 3;

	// The blend toward the next season on a day of season: 0 on days 1 to 24, then 0.25, 0.5, 0.75,
	// 1.0 on days 25 to 28. Any day outside 1..28 gives 0.
	CHILLFARMGAME_API float Alpha(int32 InDayOfSeason);
}
