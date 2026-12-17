#pragma once

#include "CoreMinimal.h"

// What the festival lottery pays, given how many of the player's numbers matched.
namespace Lottery
{
	// The prize per number of matches, indexed by the count: 0 and 1 matches pay nothing.
	// A count beyond the table pays nothing.
	inline constexpr int32 PrizeTable[] = { 0, 0, 20, 200, 2000 };

	// How much the lottery pays for InMatches. Negative counts count as 0.
	CHILLFARMGAME_API int32 Prize(int32 InMatches);
}
