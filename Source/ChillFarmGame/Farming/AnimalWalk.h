#pragma once

#include "CoreMinimal.h"

class FTileGrid;
struct FTileData;


// Where an animal steps next, tile by tile. Pure: the caller says which tiles are free and brings the roll.
namespace AnimalWalk
{
	// How far from the henhouse the hens go, in tiles.
	inline constexpr int32 YardRadius = 5;

	// The clock hour the hens go inside.
	inline constexpr float GoInHour = 20.f;

	// Flat ground a hen may walk on: not water, not farmland, nothing standing on it.
	CHILLFARMGAME_API bool IsFree(const FTileData& InTile);

	// One of the four tiles around InFrom that is free, on the same level and within YardRadius of InHome,
	// chosen by a roll of 0..1. InFrom itself when there is none.
	CHILLFARMGAME_API FIntPoint Wander(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InHome, float InRoll01,
		TFunctionRef<bool(const FIntPoint&)> InIsFree);

	// The free tile nearest to the front of a henhouse or barn, where its animals come out: InFront is the middle of its
	// front row. NoneValue when there is none.
	CHILLFARMGAME_API FIntPoint FindDoor(const FTileGrid& InGrid, const FIntPoint& InFront, TFunctionRef<bool(const FIntPoint&)> InIsFree);
}
