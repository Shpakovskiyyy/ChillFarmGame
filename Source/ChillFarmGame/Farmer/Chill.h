#pragma once

#include "CoreMinimal.h"

// Feeling cold: a pure rule with no state. The thresholds are in degrees Celsius; the farmer is
// cold strictly below the threshold for the coat they wear.
namespace Chill
{
	// The farmer is cold below this temperature without a coat.
	inline constexpr float ColdBelowNoCoat = 5.f;

	// The farmer is cold below this temperature with a coat.
	inline constexpr float ColdBelowWithCoat = -5.f;

	CHILLFARMGAME_API bool IsCold(float InCelsius, bool bInHasCoat);
}
