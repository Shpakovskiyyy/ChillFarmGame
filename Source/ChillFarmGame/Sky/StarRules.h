#pragma once

#include "CoreMinimal.h"

// How bright the stars are at a given hour of the night. Pure rule: the sky itself is not saved, so
// stars follow the clock again after a load.
namespace StarRules
{
	// Star brightness 0..1. Hour runs 6..26 (evening to late night); night starts at hour 19.
	// Clouds hide the stars and a full moon washes them out to half brightness. Cloud and moon
	// are clamped to 0..1, hour is clamped to the night.
	CHILLFARMGAME_API float GetBrightness(float InHour, float InCloud01, float InMoonLit01);
}
