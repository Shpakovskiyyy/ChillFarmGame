#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "TileGrid.h"
#include "VillageLayout.h"

// What stands on a town plot. The values match EVillageBuildingKind.
enum class ETownBuildingKind : uint8
{
	Well,
	Noticeboard,
	GeneralStore,
	Smithy,
	SeedStall,
	FeedStore,
	House,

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

	Num
};

// A street's place in the town: how wide it is and in which order it was laid.
enum class ETownStreetKind : uint8
{
	Main,
	Side,
	Lane,
};

struct CHILLFARMGAME_API FTownBuilding
{
	ETownBuildingKind Kind = ETownBuildingKind::House;

	// First (north-west) tile of the footprint and its size in tiles, and the way the door looks.
	FIntPoint NW = FIntPoint::ZeroValue;
	FIntPoint Size = FIntPoint(1, 1);
	ETileDirection Facing = ETileDirection::South;

	// The tile in front of the door, where VillagePosts::GetDoorTile puts it. The well and the noticeboard
	// have none of their own: it is a tile they are used from.
	FIntPoint Door = FIntPoint::ZeroValue;

	// The same building for the code that knows villages.
	FVillageBuilding AsVillageBuilding() const;

	// Which of a kind's looks. For a house, how many tiles a side it is over the smallest one.
	uint8 Variant = 0;

	FIntPoint GetMax() const { return NW + Size - FIntPoint(1, 1); }
	bool Contains(const FIntPoint& InTile) const
	{
		return InTile.X >= NW.X && InTile.X < NW.X + Size.X && InTile.Y >= NW.Y && InTile.Y < NW.Y + Size.Y;
	}
};

struct CHILLFARMGAME_API FTownStreet
{
	ETownStreetKind Kind = ETownStreetKind::Side;

	// The middle line, from where it branches off (the main street: from the farm's side) to its end. Each
	// tile is a walkable step from the one before.
	TArray<FIntPoint> Path;
};

// A town as laid out on a map. A plain value, derived again from the map and the seed.
struct CHILLFARMGAME_API FTownPlan
{
	// The middle of the market square.
	FIntPoint Centre = FIntPoint::ZeroValue;

	// Where the farm road arrives: the main street's end on the farm's side.
	FIntPoint Entry = FIntPoint::NoneValue;

	// The middle of the second meeting place, a green. NoneValue when there was no room for one.
	FIntPoint Green = FIntPoint::NoneValue;

	TArray<FTownStreet> Streets;

	// Walkable ground the town makes its own. No two of these lists share a tile.
	TArray<FIntPoint> StreetTiles;
	TArray<FIntPoint> SquareTiles;
	TArray<FIntPoint> GreenTiles;
	TArray<FIntPoint> PathTiles;
	TArray<FIntPoint> GardenTiles;

	// Fence tiles nobody can walk through.
	TArray<FIntPoint> FenceTiles;

	// The well and the noticeboard first, then the rest in the order they were placed.
	TArray<FTownBuilding> Buildings;

	bool IsEmpty() const { return Buildings.IsEmpty(); }

	// Buildings with walls: all but the well and the noticeboard.
	int32 CountBuildings() const;
};

struct FTownSettings
{
	// Buildings with walls to aim for. Tight land gets fewer, the shops first and houses last.
	int32 BuildingCount = 48;

	// Nothing of the town is further than this from the middle of its square, in tiles.
	int32 Radius = 64;

	// A house's plot, tiles a side. Every house is placed at the smallest, which is big enough for a room inside,
	// and built bigger, up to the largest, where the ground round it has room.
	int32 MinHouseSide = 6;
	int32 MaxHouseSide = 8;
};

struct FTownInput
{
	// The middle the town is laid out around. The square may move a few tiles to flatter ground.
	FIntPoint Centre = FIntPoint::ZeroValue;

	// The main street leaves the square towards this tile. NoneValue gives it a direction from the seed.
	FIntPoint Farm = FIntPoint::NoneValue;

	int32 Seed = 0;

	// Tiles the town may not touch: the farm's plot.
	TSet<FIntPoint> Kept;

	// Tiles that count as free though they carry the Occupied flag: trees and rocks, cleared for the town.
	TSet<FIntPoint> FreeGround;
};

// Where the streets and buildings of a town go: a pure rule over the tile grid. It reads the grid and
// changes nothing, and gives the same town for the same grid and input. See Docs/Architecture.md D110.
namespace TownLayout
{
	inline constexpr uint32 LayoutSalt = 0x544F574Eu;

	// Width across the front and depth behind it, in tiles: the meshes in World/Structures scaled up to their
	// doors. InVariant and InHouseSide, the smallest house's side, matter
	// for houses only.
	CHILLFARMGAME_API FIntPoint FootprintOf(ETownBuildingKind InKind, int32 InVariant = 0, int32 InHouseSide = 6);

	// The lots to build with walls, in the order they are placed, for a town of InCount buildings.
	CHILLFARMGAME_API TArray<ETownBuildingKind> MakeShoppingList(int32 InCount);

	// An empty plan when there is no flat place for a square near the centre.
	CHILLFARMGAME_API FTownPlan Build(const FTileGrid& InGrid, const FTownInput& InInput, const FTownSettings& InSettings);
}
