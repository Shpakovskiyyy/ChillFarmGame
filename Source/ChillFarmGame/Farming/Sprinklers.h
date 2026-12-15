#pragma once

#include "CoreMinimal.h"

// Which tiles a sprinkler waters. A pure rule over the tile coordinates: the sprinkler's own tile is
// never included, and tiles outside the grid are left out. Nothing is saved or wired into the game yet.
namespace Sprinklers
{
	// The tiles a sprinkler waters, sorted by Y then X: tier 1 the 4 orthogonal neighbours,
	// tier 2 the 8 around, tier 3 the 5x5 square. Any other tier covers nothing.
	CHILLFARMGAME_API TArray<FIntPoint> GetCovered(FIntPoint InCentre, int32 InTier, FIntPoint InGridSize);
}
