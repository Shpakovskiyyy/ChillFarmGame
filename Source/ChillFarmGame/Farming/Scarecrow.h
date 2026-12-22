#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// Which tiles the scarecrows keep birds off. Pure rules over a list of scarecrow tiles: nothing
// here touches the world. The scarecrows are UPlaceableSubsystem's, the visits Birds'.
namespace Scarecrow
{
	// Tiles this far from a scarecrow or closer (straight line, in tiles) stay bird-free.
	inline constexpr int32 Radius = 4;

	// The chance, in percent, that birds land on an uncovered crop tile.
	inline constexpr int32 BaseBirdChancePercent = 10;

	// Whether a tile is covered by any scarecrow: dx*dx + dy*dy <= Radius*Radius.
	CHILLFARMGAME_API bool IsCovered(const FIntPoint& InTile, TConstArrayView<FIntPoint> InScarecrows);

	// The bird chance for a crop tile, in percent: BaseBirdChancePercent, but none when covered
	// or in winter.
	CHILLFARMGAME_API int32 GetBirdChancePercent(EFarmSeason InSeason, bool bInCovered);
}
