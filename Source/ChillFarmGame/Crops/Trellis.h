#pragma once

#include "CoreMinimal.h"

// How many harvests a regrowing crop (a trellis crop, like a tomato) has had by a given day.
// Nothing in the game uses it yet.
namespace Trellis
{
	// Harvests so far: none before maturity, one at maturity, then one more every InRegrowDays
	// days. A regrow below 1 means only the first harvest. Negative inputs count as 0.
	CHILLFARMGAME_API int32 Harvests(int32 InDaysPlanted, int32 InMatureDays, int32 InRegrowDays);
}
