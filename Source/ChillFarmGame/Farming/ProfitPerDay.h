#pragma once

#include "CoreMinimal.h"

// How much money a crop earns per day, once grown and sold. A pure comparison number: nothing
// in the game uses it yet.
namespace ProfitPerDay
{
	// Sell price minus seed cost, spread over the grow days. Grow days below 1 count as 1, so
	// the result never divides by zero.
	CHILLFARMGAME_API float Get(int32 InSellPrice, int32 InSeedCost, int32 InGrowDays);
}
