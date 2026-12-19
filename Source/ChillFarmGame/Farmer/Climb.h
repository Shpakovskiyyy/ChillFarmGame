#pragma once

#include "CoreMinimal.h"

// Climbing stamina cost as a pure rule: the cost is a function of the level change alone, so
// nothing holds state and the same change always gives the same cost.
namespace Climb
{
	// Stamina spent per level gained while climbing.
	inline constexpr int32 CostPerLevelUp = 4;

	// Stamina spent per level lost while climbing.
	inline constexpr int32 CostPerLevelDown = 1;

	// Stamina the level change costs: CostPerLevelUp for each level up, CostPerLevelDown for
	// each level down. A change of 0 costs 0.
	CHILLFARMGAME_API int32 Cost(int32 InLevelChange);
}
