#pragma once

#include "CoreMinimal.h"

// How much stamina a fall costs. The first level is free, each further level costs a flat amount,
// up to a cap, so one stumble costs nothing and a long fall does not drain everything.
namespace FallStrain
{
	// The stamina lost for each level beyond the first, and the most any fall can cost.
	inline constexpr int32 LevelCost = 10;
	inline constexpr int32 MaxLoss = 50;

	// The stamina lost by a fall of InLevels levels. Levels at or below 1 cost nothing;
	// each level past the first costs LevelCost, and the loss never passes MaxLoss.
	CHILLFARMGAME_API int32 Loss(int32 InLevels);
}
