#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"

// Which items a shop sells today. Like the weather and the calendar, it is decided by the day number
// only, so nothing is saved and a load gives the same stock.
struct FShopItem
{
	FName Item;
	uint8 SeasonMask = 0x0F;
	int32 Price = 0;
	int32 FromYear = 1;
};

namespace ShopStock
{
	// The bit a season has in a mask: 1 << the season index, so Spring is 1, Summer 2, Autumn 4, Winter 8.
	CHILLFARMGAME_API uint8 SeasonBit(EFarmSeason InSeason);

	// The items the shop sells on a day, in the order given: those whose mask has today's season,
	// whose FromYear has arrived and that have a name and a positive price.
	CHILLFARMGAME_API TArray<FShopItem> GetStock(TConstArrayView<FShopItem> InAll, int32 InDay);
}
