#pragma once

#include "CoreMinimal.h"

// The next bid at an auction, given the current bid. Pure arithmetic, so it is the same everywhere
// and is not saved. MarketDay runs the auction with it.
namespace AuctionBid
{
	// The next bid adds the larger of 10 and one twentieth of the current bid, rounded down.
	// A current bid of 0 or less gives 10.
	CHILLFARMGAME_API int32 NextBid(int32 InCurrent);
}
