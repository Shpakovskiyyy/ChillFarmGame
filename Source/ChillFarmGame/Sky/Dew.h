#pragma once

#include "CoreMinimal.h"

// How strong the morning dew is at a given hour. Purely a function of the clock hour and whether
// it rained, so nothing is saved and a load gives the same result.
namespace Dew
{
	// The strength at the given clock hour: a peak from 5:00 to 8:00, fading to 0 at 9:00.
	// A rainy night adds more. Returns 0 before 5:00 and after 9:00.
	CHILLFARMGAME_API float Strength(float InClockHour, bool bInRained);
}
