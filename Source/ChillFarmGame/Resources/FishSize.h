#pragma once

#include "CoreMinimal.h"

// Size of a caught fish. A pure rule: the caller passes a roll in 0..1 (for example from the same
// deterministic weather roll the rest of the game uses), and the size comes back in centimetres.
namespace FishSize
{
	// A trophy is this big a share of the maximum size, per hundred: size * 100 >= max * TrophyPercent.
	inline constexpr int32 TrophyPercent = 90;

	// Min plus (Max - Min) * Roll rounded down, with Roll clamped to 0..1.
	CHILLFARMGAME_API int32 Centimetres(int32 InMin, int32 InMax, float InRoll);

	// Whether the fish counts as a trophy for its species: at least TrophyPercent percent of InMax.
	CHILLFARMGAME_API bool IsTrophy(int32 InSize, int32 InMax);
}
