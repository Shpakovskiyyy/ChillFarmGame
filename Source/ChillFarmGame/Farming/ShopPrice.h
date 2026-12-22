#pragma once

#include "CoreMinimal.h"

// What the shop asks for one item today. A pure rule: it takes numbers and returns a number, and never
// touches the world. The seed stall (FarmStations) asks it.
namespace ShopPrice
{
	// The price of one shop item today: the day's sale discount first, then the friendship discount.
	CHILLFARMGAME_API int32 Get(int32 InBasePrice, int32 InDay, int32 InHearts);
}
