#pragma once

#include "CoreMinimal.h"
#include "ETileType.h"

class FTileGrid;
struct FTileData;


// Where rain water gathers on the tile map, for the tile material (M_TileColor draws the puddles).
// Visual only, derived from the grid whenever a chunk is built, like the water's banks; no change to
// FTileData or saves. How full the puddles are at a moment is the weather's (WeatherRules::GetPuddleLevel).
//
// A tile's capacity says how much of it puddles cover when they are full: bare ground holds water
// (roads most, worn into ruts, then dirt, then the loose soil of farmland), grass, sand, rock and
// water hold none, and neither do slopes, which shed it. A tile with higher ground around it is a low
// spot and holds more, since the water runs down to it.
namespace TilePuddles
{
	// Floats per instance: the capacity (0..1), then GetDryEdges as a whole number. The material finds
	// where in its tile a pixel is from MPC_World's TileGrid.
	inline constexpr int32 NumCustomDataFloats = 2;

	// Bits of GetDryEdges, one per side. North is -Y.
	inline constexpr uint8 NorthEdge = 1 << 0;
	inline constexpr uint8 EastEdge = 1 << 1;
	inline constexpr uint8 SouthEdge = 1 << 2;
	inline constexpr uint8 WestEdge = 1 << 3;

	// What one higher neighbour (of eight) adds to a tile's capacity, and how far a tile's own
	// capacity strays from its type's, so a stretch of dirt does not flood evenly (0.2: 80..120%).
	inline constexpr float LowSpotPerHigherNeighbour = 0.08f;
	inline constexpr float TileVariation = 0.2f;

	// The capacity of a flat tile of the type with no higher ground around it. 0: never holds water.
	CHILLFARMGAME_API float GetTypeCapacity(ETileType InType);

	// True for a generated, flat tile of a type that holds water.
	CHILLFARMGAME_API bool CanHoldWater(const FTileData& InTile);

	// 0..1, 0 for tiles off the map or that cannot hold water.
	CHILLFARMGAME_API float GetCapacity(const FTileGrid& InGrid, const FIntPoint& InTile);

	// The tile's sides whose neighbour cannot hold water, stands on another level or is off the map.
	// Puddles shrink away from those sides, so they end before the grass instead of being cut by it.
	CHILLFARMGAME_API uint8 GetDryEdges(const FTileGrid& InGrid, const FIntPoint& InTile);

	CHILLFARMGAME_API void MakeCustomData(const FTileGrid& InGrid, const FIntPoint& InTile, float OutData[NumCustomDataFloats]);
}
