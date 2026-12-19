#pragma once

#include "CoreMinimal.h"

// How many backpack slots the farmer has and what the next upgrade costs. Level is clamped to
// 0..MaxLevel in both functions, so nonsense levels give the end values.
namespace BackpackUpgrade
{
	// The highest upgrade level.
	inline constexpr int32 MaxLevel = 4;

	// The slots a level 0 backpack has, and the slots each upgrade adds.
	inline constexpr int32 BaseSlots = 12;
	inline constexpr int32 SlotsPerLevel = 6;

	// The gold a level 0 backpack charges for its first upgrade.
	inline constexpr int32 BaseCost = 500;

	// How many backpack slots the farmer has at InLevel: 12 plus 6 per level.
	CHILLFARMGAME_API int32 Slots(int32 InLevel);

	// The gold cost of the next upgrade from InLevel, 0 at the maximum level: 500 * (level+1)^2.
	CHILLFARMGAME_API int32 Cost(int32 InLevel);
}
