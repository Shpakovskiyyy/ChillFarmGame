#pragma once

#include "CoreMinimal.h"

// The chance of a night frost. Like the weather, it follows from the temperature alone, so nothing
// is saved and the same night always gives the same number.
namespace FrostRisk
{
	// The chance a night brings frost, 0..1. It is 0 at FrostFreeTemperature or warmer, 1 at or
	// below the hard frost temperature, linear in between. A cloudy sky traps warmth and halves
	// the result.
	CHILLFARMGAME_API float Chance(float InTemperature, bool bClearSky);
}
