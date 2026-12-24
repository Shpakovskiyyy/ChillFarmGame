#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// The journal's map: a part of the tile map as flat washes of colour with ink outlines. North (-Y) is up.
namespace JournalMap
{
	// The part of the map that is shown, in tiles. Where it reaches past the map's edge the paper stays bare.
	struct FWindow
	{
		FVector2f Min = FVector2f::ZeroVector;
		FVector2f Size = FVector2f::ZeroVector;

		// Where a tile's centre is on the map, 0..1 each way inside it.
		FVector2f ToShare(const FIntPoint& InTile) const { return (FVector2f(InTile) + 0.5f - Min) / Size; }
	};

	// Fewer tiles than this from top to bottom are never shown.
	inline constexpr float MinTilesHigh = 96.f;

	// A window of this shape (width / height) with all the places in it and room around them. It is moved to stay on a
	// map of this many tiles, and lies in the middle of one that is smaller than it.
	CHILLFARMGAME_API FWindow MakeWindow(TConstArrayView<FIntPoint> InPlaces, float InAspect, const FIntPoint& InMapSize);

	// The picture, row by row from the north-west. Transparent where there is no map.
	CHILLFARMGAME_API TArray<FColor> Paint(const FTileGrid& InGrid, const FWindow& InWindow, const FIntPoint& InPixels);
}
