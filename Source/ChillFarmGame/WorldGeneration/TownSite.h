#pragma once

#include "CoreMinimal.h"
#include "TileGrid.h"
#include "TownLayout.h"

struct FTownSiteSettings
{
	// The square's middle stands this far from the farm, in tiles, in a straight line.
	int32 Near = 80;
	int32 Far = 144;

	// Centres are tried every this many tiles.
	int32 Step = 4;

	// The disk whose room is counted.
	int32 Radius = 44;

	// Room for this many lots is plenty: of the places with that much, the nearest to the farm wins.
	int32 EnoughLots = 70;
};

// Where the town near the farm goes: a pure rule over the tile grid, like the village sites. See
// Docs/Architecture.md D111.
namespace TownSite
{
	// A lot is a building with its share of yard and lane, this many tiles a side.
	inline constexpr int32 LotSide = 6;

	// Fewest lots that are worth a town. A place with less is left to the old village rule.
	inline constexpr int32 LeastLots = 8;

	// The centre with the most room for lots that can be walked to from the farm, or NoneValue when no place
	// has room for LeastLots. Takes the farm, the kept tiles and the free ground from InInput.
	CHILLFARMGAME_API FIntPoint Pick(const FTileGrid& InGrid, const FTownInput& InInput, const FTownSiteSettings& InSettings);
}
