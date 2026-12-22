#pragma once

#include "CoreMinimal.h"
#include "TileGrid.h"
#include "VillageLayout.h"

// The villages of a map and the buildings in each: which centre got which buildings, and which
// resource tiles stand under a footprint. Plain values like FVillageBuilding, not UObjects.
struct CHILLFARMGAME_API FVillagePlan
{
	// The centre tile the village was laid out from.
	FIntPoint Centre = FIntPoint::ZeroValue;

	// The buildings, in the order VillageLayout::Build returns them.
	TArray<FVillageBuilding> Buildings;
};

struct CHILLFARMGAME_API FVillagePlanResult
{
	// In centre order; a centre the layout could not use is left out.
	TArray<FVillagePlan> Villages;

	// Resource tiles under any footprint, in village order and then north-west first.
	TSet<FIntPoint> ResourcesToClear;
};

// Which villages a map of village centres yields: a pure rule over the tile grid, like the weather.
// It reads the grid and changes nothing.
namespace VillagePlan
{
	// One village: the centre laid out with VillageLayout::Build(InGrid, InCentre, InSeed + i),
	// where i is the position of the centre in the list counting every centre, skipped villages
	// included. The footprints of earlier villages count as occupied ground for later ones. A centre
	// whose layout has no buildings is left out.
	//
	// InFreeGround are tiles that count as buildable ground even though they carry the Occupied flag
	// (resource tiles the generator placed). InReserved are tiles no building may take (farm plots).
	CHILLFARMGAME_API FVillagePlanResult Plan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround, TConstArrayView<FIntPoint> InReserved = {});
}
