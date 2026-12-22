#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// Which crops the birds visit in a night. Like the weather, it is decided by the world seed and the day number
// only, so nothing is saved and a load gives the same result. A visit costs the crop that night's growth.
namespace Birds
{
	// Whether birds visit one tile tonight. The chance is per cent, clamped to 0..100. The roll is not the one
	// storms use (StormDamage::IsHit), or both would always pick the same tiles.
	CHILLFARMGAME_API bool IsVisited(int32 InSeed, int32 InDay, const FIntPoint& InTile, int32 InChancePercent);

	// The tiles of InCrops the birds visit in the night of InDay: none under a scarecrow or in winter
	// (Scarecrow::GetBirdChancePercent).
	CHILLFARMGAME_API TSet<FIntPoint> GetVisited(int32 InSeed, int32 InDay, TConstArrayView<FIntPoint> InCrops, TConstArrayView<FIntPoint> InScarecrows);
}
