#pragma once

#include "CoreMinimal.h"

// How deep a farmer stands in water slows movement. Depth alone decides it, so nothing is saved.
namespace Swim
{
	// Movement speed multipliers, one per depth band: dry or shoulder-deep, one deep, two or more.
	inline constexpr float SurfaceSpeed = 1.f;
	inline constexpr float WadingSpeed = 0.6f;
	inline constexpr float DeepSpeed = 0.35f;

	// The movement speed multiplier for a farmer whose feet are InDepth tiles below the water line.
	CHILLFARMGAME_API float SpeedFor(int32 InDepth);
}
