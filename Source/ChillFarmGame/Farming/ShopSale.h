#pragma once

#include "CoreMinimal.h"

// A pure rule: shop sale days. Every SaleEveryDays-th day (day SaleEveryDays, 2*SaleEveryDays, ...)
// carries a SalePercent discount; every other day has none. Days below 1 never have a sale. It depends
// only on the day number, so nothing is saved and a load gives the same result.
namespace ShopSale
{
	// How often a sale falls, in days: day 7, 14, 21 and so on have a sale.
	inline constexpr int32 SaleEveryDays = 7;

	// The discount on a sale day, per cent.
	inline constexpr int32 SalePercent = 20;

	// The discount a given day has: SalePercent on every SaleEveryDays-th day at or above day 1, none otherwise.
	CHILLFARMGAME_API int32 DiscountPercent(int32 InDay);

	// A price after the day's discount. A price of 0 or less stays 0; a price of 1 or more never drops
	// below 1 on a sale day.
	CHILLFARMGAME_API int32 Apply(int32 InPrice, int32 InDay);
}
