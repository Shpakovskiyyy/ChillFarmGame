#pragma once

#include "CoreMinimal.h"

// Which tiles a windbreak shelters in a storm. A pure rule: it takes the tile and the shelters and
// returns an answer, never touching the world.
namespace StormShelter
{
	// One windbreak: the tile it stands on and how far it reaches in each direction.
	struct FShelter
	{
		FIntPoint Tile;
		int32 Radius = 2;
	};

	// Whether a tile is protected by some shelter: within Radius in both X and Y (a square).
	// A radius below 0 protects nothing; a radius of 0 protects only the shelter's own tile.
	CHILLFARMGAME_API bool IsProtected(const FIntPoint& InTile, TConstArrayView<FShelter> InShelters);
}
