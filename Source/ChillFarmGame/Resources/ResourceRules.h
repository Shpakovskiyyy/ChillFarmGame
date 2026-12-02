#pragma once

#include "CoreMinimal.h"
#include "TileData.h"


// Rules every resource follows, whatever its type allows. Shared by the Resources pass and the
// resource subsystem so generation and play agree.
namespace ResourceRules
{
	// Ground a resource can stand on: generated land that is not a road, farmland or a slope.
	// Occupied is not checked: a resource's own tile is occupied.
	inline bool CanStandOn(const FTileData& InTile)
	{
		return InTile.IsGenerated() && !InTile.IsWater() && InTile.Type != ETileType::Road && InTile.Type != ETileType::Farmland
			&& !InTile.IsSlope();
	}
}
