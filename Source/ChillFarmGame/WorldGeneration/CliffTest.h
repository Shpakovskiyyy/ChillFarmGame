#pragma once

#include "CoreMinimal.h"
#include "TileGridLayout.h"


// The test mountain, in map coordinates. Height is relative to the ground at the player's feet.
namespace CliffTest
{
	inline constexpr int32 DefaultLevels = 12;

	struct FTile
	{
		FIntPoint Coordinates;
		uint8 Height;
		uint8 Slope;
	};

	// North of the player, or south when there is no room. Empty if neither side fits.
	CHILLFARMGAME_API TArray<FTile> MakeLayout(const FTileGridLayout& InMap, const FIntPoint& InPlayer,
		int32 InLevels = DefaultLevels);
}
