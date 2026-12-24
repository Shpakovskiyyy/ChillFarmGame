#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// The ground a station takes: a rectangle of tiles named by its north-west one. The player uses it at the middle of its
// front (southern) row, and the actor stands there.
namespace StationLot
{
	// From the corner to the middle of the front row.
	inline FIntPoint GetFrontOffset(const FIntPoint& InSize) { return FIntPoint(InSize.X / 2, InSize.Y - 1); }

	CHILLFARMGAME_API TArray<FIntPoint> GetTiles(const FIntPoint& InCorner, const FIntPoint& InSize);

	// Whether the whole lot is good ground on one level.
	CHILLFARMGAME_API bool Fits(const FTileGrid& InGrid, const FIntPoint& InCorner, const FIntPoint& InSize, TFunctionRef<bool(const FIntPoint&)> InIsGood);

	// The nearest corner to InWanted the lot fits at, ring by ring. NoneValue when there is none.
	CHILLFARMGAME_API FIntPoint Find(const FTileGrid& InGrid, const FIntPoint& InWanted, const FIntPoint& InSize, int32 InRadius,
		TFunctionRef<bool(const FIntPoint&)> InIsGood);

	// The nearest open tile on the same level, for someone who stands where a building goes up. NoneValue when there is none.
	CHILLFARMGAME_API FIntPoint FindStandingTile(const FTileGrid& InGrid, const FIntPoint& InTile);

	// Tiles between a tile and the nearest tile of the lot, diagonals counted as one. 0 on the lot.
	CHILLFARMGAME_API int32 GetDistance(const FIntPoint& InCorner, const FIntPoint& InSize, const FIntPoint& InTile);

	// The first tile that passes, ring by ring around the middle. NoneValue when none does.
	CHILLFARMGAME_API FIntPoint FindNear(const FIntPoint& InMiddle, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InPasses);
}
