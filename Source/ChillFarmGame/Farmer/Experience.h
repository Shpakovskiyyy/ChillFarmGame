#pragma once

#include "CoreMinimal.h"

// Farmer experience as pure rules: a level is a function of total XP alone, so nothing holds state
// and the same XP always gives the same level.
namespace Experience
{
	// The highest level a farmer can reach.
	inline constexpr int32 MaxLevel = 10;

	// What working one tile gives, and picking one crop.
	inline constexpr int32 XpPerTile = 1;
	inline constexpr int32 XpPerHarvest = 3;

	// The level the total XP gives. Total XP needed for level L is 50 * L * (L - 1); negative XP
	// counts as 0, so the level never drops below 1.
	CHILLFARMGAME_API int32 LevelFor(int32 InXp);

	// XP left until the next level, 0 at MaxLevel. Negative XP counts as 0.
	CHILLFARMGAME_API int32 XpToNext(int32 InXp);
}
