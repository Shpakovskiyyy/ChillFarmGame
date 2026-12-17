#pragma once

#include "CoreMinimal.h"

// Which donation tier the total donated money reaches. A pure rule: it takes the total and gives
// back a tier, and never touches the world. Nothing in the game uses it yet.
namespace CharityTier
{
	// The tier thresholds, lowest first: a tier starts at its threshold, tier 0 covers everything
	// below the first entry. Negative totals count as 0.
	inline constexpr int32 Thresholds[] = { 100, 500, 2000 };

	// The tier for a total donated: 0 under 100, 1 from 100, 2 from 500, 3 from 2000. Negative
	// input counts as 0.
	CHILLFARMGAME_API int32 Tier(int32 InTotalDonated);
}
