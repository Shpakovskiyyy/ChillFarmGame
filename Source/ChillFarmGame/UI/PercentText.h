#pragma once

#include "CoreMinimal.h"

// Turns a fraction into the short percent text shown in the UI, e.g. 0.256 becomes "26%". Pure rule:
// no world, no state.
namespace PercentText
{
	// Multiply by 100, round to the nearest whole number, clamp to 0..100 and add a percent sign.
	CHILLFARMGAME_API FString Format(float InFraction);
}
