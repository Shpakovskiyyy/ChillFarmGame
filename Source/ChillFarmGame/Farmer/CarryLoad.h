#pragma once

#include "CoreMinimal.h"

// How much a carried load slows the farmer down. A pure rule on the load and the capacity;
// UFarmerComponent weighs the inventory and applies it.
namespace CarryLoad
{
	// Speed multiplier at half the capacity or less.
	inline constexpr float FullSpeed = 1.0f;

	// Speed multiplier at exactly the capacity.
	inline constexpr float AtCapacitySpeed = 0.7f;

	// Speed multiplier past the capacity.
	inline constexpr float OverCapacitySpeed = 0.5f;

	// The speed multiplier for carrying InLoad against InCapacity. Between half and all of the
	// capacity the multiplier falls in a straight line from FullSpeed to AtCapacitySpeed; past the
	// capacity it is OverCapacitySpeed. A capacity of 0 or less gives FullSpeed. A negative load
	// counts as 0.
	CHILLFARMGAME_API float SpeedFor(float InLoad, float InCapacity);
}
