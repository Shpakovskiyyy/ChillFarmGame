#pragma once

#include "CoreMinimal.h"

// How wet the farmer is, 0 (dry) to 1 (soaked). A pure rule: rain soaks, dry air dries off.
namespace Wetness
{
	// How much wetness a second of rain adds, and how much a second without rain removes.
	inline constexpr float RainRate = 0.02f;
	inline constexpr float DryRate = 0.01f;

	// Wetness after InSeconds: rain adds, dry removes. Negative seconds count as 0. Clamped to 0..1.
	CHILLFARMGAME_API float After(float InWetness, float InSeconds, bool bRain);
}
