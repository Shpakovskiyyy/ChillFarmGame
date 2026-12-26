#pragma once

#include "CoreMinimal.h"

struct FRegionRock;
struct FRegionSettings;
class FTileGrid;
namespace RegionRules { struct FLayout; }


// What a region does to the looks of the things standing on it. Looks only: the resource and
// decoration maps are the same with and without regions.
namespace RegionLooks
{
	// The profile that dresses one instance. Drawn in proportion to the region weights at its tile, so
	// a border mixes both looks instead of switching along a line.
	CHILLFARMGAME_API const FRegionSettings& Pick(const RegionRules::FLayout& Layout, const FIntPoint& Tile, uint32 Seed);

	// The material to draw instead of Source, or an empty path to keep it.
	CHILLFARMGAME_API FSoftObjectPath Material(const FRegionSettings& Profile, const FSoftObjectPath& Source, uint32 Seed);

	// The rock to draw instead of the resource mesh Source on a tile of this height, or null to keep it.
	CHILLFARMGAME_API const FRegionRock* Rock(const FRegionSettings& Profile, const FSoftObjectPath& Source,
		int32 Level, bool bNearWater, uint32 Seed);

	// Whether water is within a few tiles.
	CHILLFARMGAME_API bool IsNearWater(const FTileGrid& Grid, const FIntPoint& Tile);

	// The scale for a replacement rock so it covers what the replaced one did, a little bigger or smaller
	// by the seed so neighbours are not copies.
	CHILLFARMGAME_API double RockScale(const FBox& Replaced, const FBox& Replacement, uint32 Seed);

	// Whether this piece of ground cover grows at all.
	CHILLFARMGAME_API bool Grows(const FRegionSettings& Profile, uint32 Seed);
}
