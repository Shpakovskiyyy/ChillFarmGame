#pragma once

#include "CoreMinimal.h"
#include "TileGrid.h"
#include "VillageLayout.h"

struct FTownPlan;

// The villages of a map and the buildings in each: which centre got which buildings, and which
// resource tiles stand under a footprint. Plain values like FVillageBuilding, not UObjects.
struct CHILLFARMGAME_API FVillagePlan
{
	// The centre tile the village was laid out from. In a town, the middle of its square.
	FIntPoint Centre = FIntPoint::ZeroValue;

	// The buildings, in the order VillageLayout::Build returns them. In a town, in the order they were placed.
	TArray<FVillageBuilding> Buildings;

	// Only a town has these. Open ground is its streets, square, green and paths, and stays clear of everything.
	TArray<FIntPoint> OpenGround;
	TArray<FIntPoint> Gardens;
	TArray<FIntPoint> Fences;

	// Where the old tree on the green stands, FIntPoint::NoneValue without one.
	FIntPoint Tree = FIntPoint::NoneValue;

	bool IsTown() const { return !OpenGround.IsEmpty(); }
};

struct CHILLFARMGAME_API FVillagePlanResult
{
	// The town first, then in centre order; a centre the layout could not use is left out.
	TArray<FVillagePlan> Villages;

	// Resource tiles under any footprint and on any ground of the town.
	TSet<FIntPoint> ResourcesToClear;
};

// Which villages a map of village centres yields: a pure rule over the tile grid, like the weather.
// It reads the grid and changes nothing.
namespace VillagePlan
{
	// A town as a village: the same buildings, for all the code that knows villages.
	CHILLFARMGAME_API FVillagePlan FromTown(const FTownPlan& InTown);

	// One village: the centre laid out with VillageLayout::Build(InGrid, InCentre, InSeed + i),
	// where i is the position of the centre in the list counting every centre, skipped villages
	// included. The footprints of earlier villages count as occupied ground for later ones. A centre
	// whose layout has no buildings is left out.
	//
	// InFreeGround are tiles that count as buildable ground even though they carry the Occupied flag
	// (resource tiles the generator placed). InReserved are tiles no building may take (farm plots).
	//
	// InTown was laid out before the map was finished, so it is taken as it is. Villages keep off all of its ground.
	CHILLFARMGAME_API FVillagePlanResult Plan(const FTileGrid& InGrid, TConstArrayView<FIntPoint> InCentres, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround, TConstArrayView<FIntPoint> InReserved = {}, const FTownPlan* InTown = nullptr);
}
