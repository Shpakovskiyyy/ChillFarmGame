#pragma once

#include "CoreMinimal.h"

// Pure rules that turn a fence tile's neighbours into a joining shape. They read a set
// of fence tiles and say what one tile looks like; UPlaceableSubsystem has the fences.
enum class EFenceShape : uint8
{
	Post,     // no neighbours
	End,      // one neighbour
	Straight, // two opposite neighbours
	Corner,   // two neighbours at a right angle
	Tee,      // three neighbours
	Cross,    // four neighbours
};

namespace FenceShape
{
	// The four neighbour bits: 1 = Y-1, 2 = X+1, 4 = Y+1, 8 = X-1. Diagonals do not count.
	// Only the low 4 bits of a mask are ever looked at.
	inline constexpr uint8 MaskBitNorth = 1;
	inline constexpr uint8 MaskBitEast = 2;
	inline constexpr uint8 MaskBitSouth = 4;
	inline constexpr uint8 MaskBitWest = 8;

	// The neighbour mask of the tile at InTile, from the tiles that carry a fence.
	CHILLFARMGAME_API uint8 GetMask(const FIntPoint& InTile, const TSet<FIntPoint>& InFences);

	// The shape a mask describes. Bits above the low four do not change the answer.
	CHILLFARMGAME_API EFenceShape GetShape(uint8 InMask);

	// How far to turn the shape's mesh, in degrees of yaw: 0, 90, 180 or 270. At yaw 0 a mesh joins these
	// sides: End north; Straight north and south; Corner north and east; Tee north, east and south.
	CHILLFARMGAME_API int32 GetYaw(uint8 InMask);
}
