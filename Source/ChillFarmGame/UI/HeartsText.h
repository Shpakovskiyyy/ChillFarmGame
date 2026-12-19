#pragma once

#include "CoreMinimal.h"

// The text of a friendship meter: PointsPerHeart points make one heart, up to MaxHearts hearts.
// Pure rule, no world and no state; negative points count as 0.
namespace HeartsText
{
	inline constexpr int32 PointsPerHeart = 250;
	inline constexpr int32 MaxHearts = 10;

	// "1 heart" for exactly one heart, "N hearts" for any other count, hearts clamped to 0..MaxHearts.
	CHILLFARMGAME_API FString Format(int32 InPoints);
}
