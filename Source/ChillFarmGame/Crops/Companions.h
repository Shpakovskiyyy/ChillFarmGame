#pragma once

#include "CoreMinimal.h"

// Growth bonus for planting certain crops side by side. Pure rules: no world, no state.
struct FCompanionPair
{
	FName A;
	FName B;
};

namespace Companions
{
	// The bonus one different companion crop among the neighbours adds, and the cap on the total.
	inline constexpr float BonusPerKind = 0.1f;
	inline constexpr float MaxBonus = 0.25f;

	// The growth multiplier for one crop: 1 + bonus, the bonus capped at MaxBonus. A pair works
	// both ways; each different companion crop among the neighbours adds BonusPerKind once.
	// NAME_None neighbours are ignored.
	CHILLFARMGAME_API float GetGrowthMultiplier(FName InCrop, TConstArrayView<FName> InNeighbours, TConstArrayView<FCompanionPair> InPairs);
}
