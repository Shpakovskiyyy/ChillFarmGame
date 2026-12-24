#pragma once

#include "CoreMinimal.h"

#include "MineRun.h"

#include "MineFloor.generated.h"


// The mine as saved: the rocks of the last day someone was down there. Where they lie follows from the seed and that day.
USTRUCT()
struct FSavedMine
{
	GENERATED_BODY()

	// 0: never visited.
	UPROPERTY()
	int32 Day = 0;

	UPROPERTY()
	FMineRunSave Run;

	// Where the entrance is, so it does not move when a tree falls. None: not chosen yet.
	UPROPERTY()
	FIntPoint Entrance = FIntPoint::NoneValue;
};


// What lies in the mine on a day. A pure rule over the seed and the day: new rocks every morning.
//
// Tiles count from the ladder, which is at (0, 0) and right below the entrance.
namespace MineFloor
{
	inline constexpr int32 NumRocks = 14;

	// Tiles from the ladder to the walls.
	inline constexpr int32 HalfWidth = 6;
	inline constexpr int32 HalfDepth = 4;

	// Down here one rock in this many holds a gem (on the map it is GemRocks::OneIn).
	inline constexpr int32 GemOneIn = 6;

	// The bed of clay, in a corner of the room. No rock lies on it.
	inline const FIntPoint ClayTile = FIntPoint(HalfWidth, -HalfDepth);

	// One tile per rock, no two the same and none next to the ladder, so the way out is always free.
	CHILLFARMGAME_API TArray<FIntPoint> GetRockTiles(int32 InSeed, int32 InDay);

	// Unbroken rocks in the order of GetRockTiles.
	CHILLFARMGAME_API FMineRun MakeRun(int32 InSeed, int32 InDay);
}
