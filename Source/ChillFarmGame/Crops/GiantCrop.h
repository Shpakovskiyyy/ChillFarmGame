#pragma once

#include "CoreMinimal.h"

// Whether a patch of crops grows a giant one. Like the weather, it is decided by the day number
// only, so nothing is saved and a load gives the same result.
namespace GiantCrop
{
	// The fewest mature crops in a square that can form a giant crop.
	inline constexpr int32 MatureInSquareNeeded = 9;

	// The day counts must be a positive multiple of this to form a giant crop.
	inline constexpr int32 DayEvery = 10;

	// Whether a giant crop forms: at least MatureInSquareNeeded crops in the square are mature
	// and the day is a positive multiple of DayEvery. Negative counts count as 0.
	CHILLFARMGAME_API bool CanForm(int32 InMatureInSquare, int32 InDay);
}
