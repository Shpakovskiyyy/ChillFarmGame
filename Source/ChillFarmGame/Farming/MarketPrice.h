#pragma once

#include "CoreMinimal.h"

// What a buyer pays today for a crop that has been sold a lot recently. Flooding the market
// pushes the price down, and every day the memory of the flooding fades. The rules are pure:
// they take counts and return numbers, and never touch the world.
namespace MarketPrice
{
	// How many units were sold recently before the price stops falling.
	inline constexpr int32 UnitsPerStep = 10;

	// How many percent off for each full step, and how far the discount may go.
	inline constexpr int32 PercentOffPerStep = 5;
	inline constexpr int32 MinPercent = 50;

	// The price a base-priced crop sells for with InRecentlySold units already sold recently.
	CHILLFARMGAME_API int32 GetPrice(int32 InBasePrice, int32 InRecentlySold);

	// The gold from selling InCount units one by one against the market: the sum of GetPrice for each
	// unit as InRecentlySold climbs by one per unit. A negative InRecentlySold counts as 0; a count or
	// base price of 0 or less gives 0; the sum is capped at FWallet::GoldCap.
	CHILLFARMGAME_API int32 GetBatchValue(int32 InBasePrice, int32 InRecentlySold, int32 InCount);

	// How many recently sold units are remembered after InDays days have passed.
	CHILLFARMGAME_API int32 Recover(int32 InRecentlySold, int32 InDays);
}
