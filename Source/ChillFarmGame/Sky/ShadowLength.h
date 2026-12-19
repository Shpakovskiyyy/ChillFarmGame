#pragma once

#include "CoreMinimal.h"

// How long a shadow is at a clock hour, as a multiplier of the object's height. The sun is highest
// at noon, so shadows are shortest then and longest in the morning and evening. Pure rule: no state.
namespace ShadowLength
{
	// Shadow length multiplier at a clock hour (0..24). Between 6:00 and 18:00 it is 0.5 plus
	// 2.5 times the hours from noon divided by 6; outside that it is 3.0.
	CHILLFARMGAME_API float Multiplier(float InClockHour);
}
