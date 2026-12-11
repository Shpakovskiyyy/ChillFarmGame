#pragma once

#include "CoreMinimal.h"

class FTileGrid;


// How close a tile is to water, and how much that should wet it. Pure rules over a grid: they never
// touch the world.
namespace TileMoisture
{
	// One entry per tile, in grid order: 0 for water tiles, otherwise the number of steps to the
	// nearest water tile (four direct directions, steps may cross any tile). INDEX_NONE when the
	// map has no water at all.
	CHILLFARMGAME_API void ComputeWaterDistance(const FTileGrid& InGrid, TArray<int32>& OutDistance);

	// (1 - weight) * noise + weight * (1 - min(distance / range, 1)). INDEX_NONE counts as far
	// away (the water part is 0). A weight of 0 or a range of 0 or less returns the noise unchanged.
	CHILLFARMGAME_API float BlendWithWater(float InNoise, int32 InDistance, float InWeight, int32 InRange);
}
