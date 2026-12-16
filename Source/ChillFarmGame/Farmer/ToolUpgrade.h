#pragma once

#include "CoreMinimal.h"

// What a tool upgrade costs and how good the tool gets. Pure numbers: a level is 0..MaxLevel,
// anything outside is clamped, so a save from a future version cannot break the maths.
namespace ToolUpgrade
{
	// The best level a tool can reach.
	inline constexpr int32 MaxLevel = 3;

	// The cost to buy the next level from InLevel; 0 at MaxLevel, there is nothing to buy.
	CHILLFARMGAME_API int32 GetNextCost(int32 InLevel);

	// How many tiles one use of the tool works at InLevel.
	CHILLFARMGAME_API int32 GetTileCount(int32 InLevel);
}
