#pragma once

#include "CoreMinimal.h"

// How many hits it takes to break an ore, decided by the ore's size and the pick's tier alone.
// A rock with a gem is as big as the gem has carats (GemRocks).
namespace OreHits
{
	// Size and tier are both clamped to this range before the count is worked out.
	inline constexpr int32 MinStep = 1;
	inline constexpr int32 MaxStep = 3;

	// The hits a size-1 ore needs at tier 1: its base hardness.
	inline constexpr int32 BaseHits = 3;

	// Every tier above 1 takes this many hits off the count, which never drops below 1.
	inline constexpr int32 HitsPerTier = 2;

	// The hits to break the ore. Size and tier are clamped to MinStep..MaxStep.
	CHILLFARMGAME_API int32 Hits(int32 InSize, int32 InPickTier);
}
