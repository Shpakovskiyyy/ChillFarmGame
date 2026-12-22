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

	// The free tile nearest to the front of a henhouse, where its hens come out. NoneValue when there is none.
	CHILLFARMGAME_API FIntPoint FindDoor(const FTileGrid& InGrid, const FIntPoint& InHouse, TFunctionRef<bool(const FIntPoint&)> InIsFree);
}


// The ground a henhouse takes, reserved before it is built. Named by its north-west tile.
namespace HenhouseLot
{
	inline constexpr int32 Width = 3;
	inline constexpr int32 Depth = 2;

	// From the corner to the tile the player uses it at: the middle of the front row.
	inline FIntPoint GetFrontOffset() { return FIntPoint(Width / 2, Depth - 1); }

	CHILLFARMGAME_API TArray<FIntPoint> GetTiles(const FIntPoint& InCorner);

	// Whether the whole lot is good ground on one level.
	CHILLFARMGAME_API bool Fits(const FTileGrid& InGrid, const FIntPoint& InCorner, TFunctionRef<bool(const FIntPoint&)> InIsGood);

	// The nearest corner to InWanted the lot fits at, ring by ring. NoneValue when there is none.
	CHILLFARMGAME_API FIntPoint Find(const FTileGrid& InGrid, const FIntPoint& InWanted, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InIsGood);
}
