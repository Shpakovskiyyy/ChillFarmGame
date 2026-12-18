#pragma once

#include "CoreMinimal.h"

// How much wool a sheep is ready to give, decided only by the days since its last shearing and
// whether it was fed, so nothing is saved and the same inputs always give the same result.
namespace WoolRegrowth
{
	// Days a fleece needs to come back: shorter for a fed sheep than a hungry one.
	inline constexpr int32 DaysToFleeceFed = 6;
	inline constexpr int32 DaysToFleeceHungry = 9;

	// How much the fleece has grown back, 0..1: InDays over the regrowth time, clamped. Negative
	// InDays counts as 0.
	CHILLFARMGAME_API float Fraction(int32 InDays, bool bFed);

	// Wool ready to shear: 0 until the fraction reaches 1, then 2 for a fed sheep and 1 for a
	// hungry one.
	CHILLFARMGAME_API int32 Wool(int32 InDays, bool bFed);
}
