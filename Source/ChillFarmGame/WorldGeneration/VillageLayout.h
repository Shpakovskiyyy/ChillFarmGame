#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "TileGrid.h"
#include "VillageLayout.generated.h"

// Which building stands on a village tile. The order of the values is the order the buildings are
// placed in, and the order VillageLayout::Build returns them in.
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
	inline constexpr int32 StoreSide = 3;
	inline constexpr int32 SeedStallSide = 2;
	inline constexpr int32 HouseSide = 3;

	// The noticeboard stands NoticeboardOffset tiles from the village centre tile, at the first
	// offset of NoticeboardOffsetOrder whose tile is ground and leaves a tile from the placed
	// buildings. It faces the well; with none of the offsets free there is no noticeboard.
	inline constexpr int32 NoticeboardOffset = 2;

	// Every tile of a randomly placed building is at Chebyshev distance MinPlacementDistance to
	// MaxPlacementDistance tiles from the well tile.
	inline constexpr int32 MinPlacementDistance = 3;
	inline constexpr int32 MaxPlacementDistance = 12;

	// Houses per layout; the seed decides which.
	inline constexpr int32 MinHouses = 2;
	inline constexpr int32 MaxHouses = 3;

	// The layout's own seed space, mixed into the seed like every other random rule in the game.
	inline constexpr uint32 PlacementSalt = 0x564C4700u;

	// The kinds in placement order: the enum order, the order Build returns them in.
	CHILLFARMGAME_API TArray<EVillageBuildingKind> KindOrder();

	// The footprint of a kind as (X, Y) tile counts.
	CHILLFARMGAME_API FIntPoint SizeOf(EVillageBuildingKind InKind);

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
