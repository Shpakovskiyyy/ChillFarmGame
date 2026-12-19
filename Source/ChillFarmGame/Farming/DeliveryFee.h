#pragma once

#include "CoreMinimal.h"

// What an order costs to deliver. Pure arithmetic: no world, no state, nothing saved.
namespace DeliveryFee
{
	// The numbers behind Fee, in one place.
	inline constexpr int32 BaseFee = 10;
	inline constexpr int32 PerHundredTiles = 2;
	inline constexpr int32 HundredTiles = 100;
	inline constexpr int32 FreeShipValue = 1000;

	// The fee for one delivery: 0 when the order is worth FreeShipValue or more, otherwise
	// BaseFee plus PerHundredTiles for every started HundredTiles of distance. A distance of
	// 0 or less costs BaseFee only; a negative order value counts as 0.
	CHILLFARMGAME_API int32 Fee(int32 InDistanceTiles, int32 InOrderValue);
}
