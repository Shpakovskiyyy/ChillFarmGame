#pragma once

#include "CoreMinimal.h"

// Which tiles a one tile road path covers when the road has a width. Pure rule: it takes a path and
// returns a set of tiles, and touches nothing in the world.
namespace RoadWidth
{
	// The tiles a road of InWidth covers: each path tile becomes a Width x Width square centred on
	// it (Width 1 is the tile itself, 2 extends to +1 in X and Y, 3 is -1..+1), clipped to
	// 0..InGridSize-1. A width below 1 counts as 1, above 3 counts as 3.
	CHILLFARMGAME_API TSet<FIntPoint> Widen(TConstArrayView<FIntPoint> InPath, int32 InWidth, const FIntPoint& InGridSize);
}
