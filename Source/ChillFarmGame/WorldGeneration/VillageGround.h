#pragma once

#include "CoreMinimal.h"
#include "TileGrid.h"
#include "VillageLayout.h"

// The tiles around a village's buildings that nothing may stand on: doors stay reachable, the well
// stays reachable. A pure rule over plain values, like VillagePlan, not UObjects.
namespace VillageGround
{
	// Every footprint tile; for the well the 8 tiles around its footprint; for every other building
	// the row of tiles just outside the side it faces, as long as that side. Tiles outside the map
	// are left out. No buildings give an empty set.
	CHILLFARMGAME_API TSet<FIntPoint> GetTiles(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize);

	// The door tile of every building but the well, and the 8 tiles around it: a tree's trunk reaches into the
	// next tile, so one beside the door would still block it. Tiles outside the map are left out.
	CHILLFARMGAME_API TSet<FIntPoint> GetDoorways(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize);

	// Every tile up to InTiles from a footprint, the footprints included. No trees stand here: a crown is several
	// tiles wide and would hide a stall or noticeboard. Tiles outside the map are left out.
	inline constexpr int32 ClearingTiles = 3;
	CHILLFARMGAME_API TSet<FIntPoint> GetClearing(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize, int32 InTiles = ClearingTiles);
}
