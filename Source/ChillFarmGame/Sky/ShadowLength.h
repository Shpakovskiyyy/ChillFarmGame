#pragma once

#include "CoreMinimal.h"

// How long a shadow is at a clock hour, as a multiplier of the object's height. The sun is highest
// at noon, so shadows are shortest then and longest in the morning and evening. Pure rule: no state.
namespace ShadowLength
{
	// The multiplier grows linearly from noon to sunrise or sunset and stays at its maximum overnight.
	CHILLFARMGAME_API float Multiplier(float InClockHour);
}
