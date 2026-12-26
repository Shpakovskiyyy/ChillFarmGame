#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "TileGrid.h"
#include "VillageLayout.generated.h"

// Which building stands on a village tile. The first ones are what VillageLayout places, in that order, and the order
// Build returns them in. The values match ETownBuildingKind and are saved, so new ones go at the end of both.
UENUM()
enum class EVillageBuildingKind : uint8
{
	Well,
	Noticeboard,
	GeneralStore,
	Smithy,
	SeedStall,
	FeedStore,
	House,

	// Only in the town (TownLayout).
	Inn,
	Bakery,
	TownHall,
	Chapel,
	Carpenter,
	Weaver,
	Clinic,
	MarketStall,
	Barn,
	Henhouse,
};

// One building the layout put on the map: what it is, where its first (north-west) tile is, how big
// its footprint is and which way it faces. A plain value like FTileData, not a UObject.
struct CHILLFARMGAME_API FVillageBuilding
{
	EVillageBuildingKind Kind = EVillageBuildingKind::Well;

	// First (north-west) tile of the footprint and its size in tiles.
	FIntPoint NW = FIntPoint::ZeroValue;
	FIntPoint Size = FIntPoint::ZeroValue;

	// A cardinal direction on the grid; north is -Y, like every direction in the game.
	ETileDirection Facing = ETileDirection::South;

	FIntPoint GetMax() const { return NW + Size - FIntPoint(1, 1); }
	FIntPoint GetCentre() const { return NW + Size / 2; }
	bool Contains(const FIntPoint& InTile) const
	{
		return InTile.X >= NW.X && InTile.X <= NW.X + Size.X - 1 && InTile.Y >= NW.Y && InTile.Y <= NW.Y + Size.Y - 1;
	}
};

// Which building goes on which village tiles: a pure rule over the tile grid. It reads the grid and
// changes nothing. The layout depends only on the map and the seed, like the weather.
namespace VillageLayout
{
	// The footprint sizes, in tiles, in one place so a kind's size is never written twice.
	inline constexpr int32 WellSide = 1;
	inline constexpr int32 NoticeboardSide = 1;
	// Wide enough for the models' doors to fit the farmer (see VillageModels).
	inline constexpr int32 GeneralStoreSide = 5;
	inline constexpr int32 SmithySide = 4;
	inline constexpr int32 SeedStallSide = 2;
	inline constexpr int32 FeedStoreSide = 4;

	// Every village mixes these sizes. A house shrinks as far as it must, at the worst to TightHouseSide.
	inline constexpr int32 TightHouseSide = 5;
	inline constexpr int32 MinHouseSide = 6;
	inline constexpr int32 MaxHouseSide = 8;

	// Where there is no room for a shop this wide, one a tile smaller is tried. Better than none.
	inline constexpr int32 MinShrinkSide = 4;

	// How often a layout is tried before the best one is taken. A village with enough room needs one.
	inline constexpr int32 PlacementTries = 12;

	// The noticeboard stands NoticeboardOffset tiles from the village centre tile: east, west, south or
	// north, else anywhere on the ring there, else on the next one, up to MaxNoticeboardOffset. It takes
	// the first tile that is ground and leaves a tile from the well, and faces the well.
	inline constexpr int32 NoticeboardOffset = 2;
	inline constexpr int32 MaxNoticeboardOffset = 4;

	// Every tile of a randomly placed building is at Chebyshev distance MinPlacementDistance to
	// MaxPlacementDistance tiles from the well tile.
	inline constexpr int32 MinPlacementDistance = 3;
	inline constexpr int32 MaxPlacementDistance = 14;

	// Houses per layout; the seed decides which.
	inline constexpr int32 MinHouses = 2;
	inline constexpr int32 MaxHouses = 3;

	// The layout's own seed space, mixed into the seed like every other random rule in the game.
	inline constexpr uint32 PlacementSalt = 0x564C4700u;

	// The kinds of a village in placement order: the enum order, the order Build returns them in.
	CHILLFARMGAME_API TArray<EVillageBuildingKind> KindOrder();

	// The full footprint of a village's kind as (X, Y) tile counts. For a house, the largest one.
	CHILLFARMGAME_API FIntPoint SizeOf(EVillageBuildingKind InKind);

	// IsBuildable whatever stands there: the ground itself would carry a building.
	CHILLFARMGAME_API bool IsBuildableGround(const FTileData& InTile, uint8 InHeight);

	// Buildable ground: inside the map, its type is buildable, it is flat, it is at the centre
	// tile's height and it carries no Occupied flag.
	CHILLFARMGAME_API bool IsBuildable(const FTileData& InTile, uint8 InHeight);

	// The whole layout, or empty when the centre tile is not buildable. Every result keeps the
	// layout rules: footprints stand on buildable ground, no two touch, and every building but
	// the well and the noticeboard has all of its tiles at placement distance from the well.
	//
	// InFreeGround are tiles that count as buildable ground even though they carry the Occupied flag.
	CHILLFARMGAME_API TArray<FVillageBuilding> Build(const FTileGrid& InGrid, const FIntPoint& InCentre, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround = {});

	// The planner reuses the resource set across villages. Earlier footprints take precedence.
	CHILLFARMGAME_API TArray<FVillageBuilding> Build(const FTileGrid& InGrid, const FIntPoint& InCentre, int32 InSeed,
		const TSet<FIntPoint>& InFreeGround, const TSet<FIntPoint>& InOccupied);
}
