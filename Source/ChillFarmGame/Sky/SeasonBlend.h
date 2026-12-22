#pragma once

#include "CoreMinimal.h"

// How far the current season is toward the next one, so visuals can lerp colours. A season is
// DaysPerSeason days; the blend is one BlendStepPerDay a day over the last four days and 0
// before them. Like the weather, it is a function of the day number only, so nothing is saved.
namespace SeasonBlend
{
	// Days in a season.
	inline constexpr int32 DaysPerSeason = 28;

	// The first day the blend runs from.
	inline constexpr int32 BlendFirstDay = DaysPerSeason - 3;

	// How much of the way to the next season each of the blend's days adds.
	inline constexpr float BlendStepPerDay = 0.25f;

	// The blend toward the next season on a day of season: 0 before the blend's first day, then
	// BlendStepPerDay more per day to a whole season. Any day outside 1..28 gives 0.
	CHILLFARMGAME_API float Alpha(int32 InDayOfSeason);
}
