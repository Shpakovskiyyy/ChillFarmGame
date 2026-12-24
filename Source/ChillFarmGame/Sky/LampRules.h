#pragma once

#include "CoreMinimal.h"

// How bright the farm lamps are at a given hour. The brightness follows the hour alone, like the
// weather follows the seed and the day, so nothing is saved and a load gives the same result.
namespace LampRules
{
	// The lamp brightness, 0..1, at a given hour of the day (6..26): full at night and dusk,
	// none through the day, fading in both directions at the edges.
	CHILLFARMGAME_API float GetBrightness(float InHour);

	// The same under the farm's real sky, where winter gets dark hours before the clock says so: at least as bright as
	// the night is dark. InNight is SkyMath::GetNightAmount.
	CHILLFARMGAME_API float GetBrightness(float InHour, float InNight);
}
