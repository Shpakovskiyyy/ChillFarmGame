#pragma once

#include "CoreMinimal.h"

// The village well: it holds at most WellCapacity water and refills 1 per hour, up to the cap.
// A plain value type with the rules as member functions; nothing in the world uses it yet.
struct CHILLFARMGAME_API FWell
{
	// Water the well can hold. It starts full.
	inline constexpr static int32 WellCapacity = 20;

	int32 Water = WellCapacity;

	// Refills 1 per hour for InHours hours, capped at WellCapacity. Hours of 0 or less do nothing.
	void PassHours(int32 InHours);

	// Takes as much water as the well has, up to InAmount, and returns what it took.
	// An amount of 0 or less does nothing.
	int32 Draw(int32 InAmount);
};
