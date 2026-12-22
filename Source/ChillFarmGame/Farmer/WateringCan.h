#pragma once

#include "CoreMinimal.h"

// How much water a watering can holds and how it is spent and filled. Pure numbers: no world, no
// inventory, no saving. The caller owns the water count.
namespace WateringCan
{
	// The units of water a can of this tier holds when full: the tier's entry in the capacity
	// table; any other tier holds 0.
	CHILLFARMGAME_API int32 Capacity(int32 InTier);

	// Waters as many tiles as there is water for, one unit a tile. Returns the tiles watered and
	// spends that many units. Negative tiles count as 0.
	CHILLFARMGAME_API int32 Pour(int32& InOutWater, int32 InTiles);

	// Fills to the tier's capacity and returns the units added. Never removes water; an unknown
	// tier changes nothing.
	CHILLFARMGAME_API int32 Refill(int32& InOutWater, int32 InTier);
}
