#pragma once

#include "CoreMinimal.h"

// The numbers behind the farmer's energy and effects. Pure rules: no world, no state.
namespace FarmerRules
{
	// The length a day counts as when the clock is stopped, so effects still last a sensible time.
	inline constexpr float DefaultDayLengthSeconds = 600.f;

	// The energy an action takes: the base cost times the multiplier, rounded to a whole number (halves
	// go up), so the number on the wheel is exactly what is taken. Anything that costs energy costs at
	// least 1; a base of 0 or less is free.
	CHILLFARMGAME_API float GetEnergyCost(float InBase, float InMultiplier);

	// Clock hours (6:00 to 2:00 is one day) as game seconds and back. Effects last in clock hours, the
	// ability system counts seconds. A day length of 0 or less (the clock is stopped) counts as
	// DefaultDayLengthSeconds. Negative times count as 0.
	CHILLFARMGAME_API float HoursToSeconds(float InHours, float InDayLengthSeconds);
	CHILLFARMGAME_API float SecondsToHours(float InSeconds, float InDayLengthSeconds);
}
