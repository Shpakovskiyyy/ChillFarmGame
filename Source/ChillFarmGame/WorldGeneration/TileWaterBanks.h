#pragma once

#include "CoreMinimal.h"

class FTileGrid;
struct FTileGridLayout;


// How far the water is from its banks, for the water material (foam along the banks, shallow and
// deep colour). Visual only, derived from tile types whenever a chunk is built; no change to FTileData.
//
// Distances are kept at tile corners, not tile centres: corner (X, Y) is the top-left corner of tile
// (X, Y), shared with its three other neighbours. The material blends a water tile's four corners
// across the tile, so the field is smooth inside a tile and the same on both sides of every tile and
// chunk border. A distance per tile would make the foam follow the tile squares.
//
// A bank corner (distance 0) touches at least one tile that is not water. Corners beyond the map edge
// do not exist, and the missing tiles there count as water, so the sea runs off the map without foam.
// Distances are in tiles, measured over the corner lattice with steps of 1 (along an edge) and sqrt 2
// (across a tile), and capped at the field's MaxDistance.
class CHILLFARMGAME_API FTileWaterBankField
{
public:
	// Floats per water instance: the four corner distances (X, Y), (X+1, Y), (X, Y+1), (X+1, Y+1), then the
	// tile's minimum corner in world X and Y, then the tile size, then GetLandNeighborMask as a whole
	// number. The minimum corner and size let the material find where in its tile a pixel is without a
	// grid origin parameter.
	//
	// The corners drive the shallow and deep colour. The foam uses the mask instead: from it the
	// material measures the exact distance from a pixel to the neighbouring land squares. Corners alone
	// cannot draw foam on a river one tile wide, where every corner touches land and reads 0.
	static constexpr int32 NumCustomDataFloats = 8;

	// Which of the eight neighbours are land (on the map and not water), one bit each, row by row:
	// bit 0 is (-1, -1), bit 1 (0, -1), bit 2 (1, -1), bit 3 (-1, 0), bit 4 (1, 0), bit 5 (-1, 1),
	// bit 6 (0, 1), bit 7 (1, 1). Any land within one tile of a point on a shared edge is a neighbour
	// of both tiles, so foam narrower than a tile has no seams.
	static uint8 GetLandNeighborMask(const FTileGrid& InGrid, const FIntPoint& InTile);

	// The field for the tiles in [InFirst, InEnd). Reads the grid up to MaxDistance tiles past that
	// area, so a chunk's border corners get the same distance as its neighbour's.
	static FTileWaterBankField Compute(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InEnd, float InMaxDistance);

	// True if any of the up to four tiles touching the corner is on the map and not water.
	static bool IsBankCorner(const FTileGrid& InGrid, const FIntPoint& InCorner);

	// Distance at a corner of a tile in the area Compute was given (corners from InFirst to InEnd,
	// both included). MaxDistance for any other corner.
	float GetCornerDistance(const FIntPoint& InCorner) const;

	// The instance's custom data for a water tile in the area, in the order NumCustomDataFloats lists.
	void MakeCustomData(const FTileGrid& InGrid, const FIntPoint& InTile, float (&OutData)[NumCustomDataFloats]) const;

	float GetMaxDistance() const { return MaxDistance; }

private:
	// Corners in [WindowMin, WindowMax], row by row.
	FIntPoint WindowMin = FIntPoint::ZeroValue;
	FIntPoint WindowMax = FIntPoint(-1, -1);
	TArray<float> Distances;
	float MaxDistance = 0.f;
};
