#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// How much firefly activity there is at a given hour and season. Pure rule: like the rest of the sky,
// it is a function of the clock only, so nothing is saved and fireflies return after a load.
namespace Fireflies
{
	// The hours of the firefly night, as clock hours.
	inline constexpr float RiseStartHour = 19.f;
	inline constexpr float FullHour = 20.f;
	inline constexpr float GoneHour = 23.f;

	// Firefly amount 0..1. Only in summer: rises in a straight line from 0 at RiseStartHour to 1 at
	// FullHour, stays 1 until GoneHour, and is 0 at GoneHour and before RiseStartHour. Hours past
	// midnight (24..26 on the clock) are all after GoneHour, so they give 0.
	CHILLFARMGAME_API float Amount(float InClockHour, EFarmSeason InSeason);
}
