#pragma once

#include "CoreMinimal.h"

// How a crab pot behaves per day: 1 bait per day catches 1 crab per day, and the pot holds at most
// PotCapacity crabs. Negative days or bait count as 0.
namespace CrabPot
{
	// The most crabs a pot holds.
	inline constexpr int32 PotCapacity = 5;

	// Crabs caught by the pot so far: 1 per day, never more than the bait used or the pot holds.
	CHILLFARMGAME_API int32 Crabs(int32 InDays, int32 InBait);

	// Bait the pot has not used yet.
	CHILLFARMGAME_API int32 BaitLeft(int32 InDays, int32 InBait);
}
