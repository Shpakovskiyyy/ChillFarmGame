#pragma once

#include "CoreMinimal.h"

// How many berries a bush has grown since it was picked, as a pure rule: it depends only on the
// number of days since the pick, so nothing is saved and any load gives the same result.
namespace BerryRegrowth
{
	// The berries regrown per day since the pick.
	inline constexpr int32 BerriesPerDay = 2;

	// The most berries a bush holds at once.
	inline constexpr int32 MaxBerries = 6;

	// How many berries the bush has: (days - 1) * BerriesPerDay clamped to 0..MaxBerries.
	// The first day after the pick is still bare; negative input counts as 0.
	CHILLFARMGAME_API int32 Berries(int32 InDaysSincePick);

	// Whether the bush has no berries yet, so there is nothing to pick.
	CHILLFARMGAME_API bool IsBare(int32 InDaysSincePick);
}
