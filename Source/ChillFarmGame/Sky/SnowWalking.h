#pragma once

#include "CoreMinimal.h"

// How deep the snow makes walking slower. Pure numbers: nothing in the game reads them yet.
namespace SnowWalking
{
	// Cover depth where the slowdown is at its strongest; deeper snow does not slow more.
	inline constexpr float DeepCover = 0.6f;

	// The slowest the farmer walks in deep snow, as a share of the normal speed.
	inline constexpr float MinSpeedMultiplier = 0.85f;

	// The farmer's speed multiplier on a tile with this much snow cover. Roads are cleared, so a
	// road is always full speed. Cover is clamped to 0..1.
	CHILLFARMGAME_API float GetSpeedMultiplier(float InCover, bool bInOnRoad);
}
