#pragma once

#include "CoreMinimal.h"
#include "TileData.h"
#include "TileGridLayout.h"
#include "VillageLayout.h"

// A plain box: where it stands in the world, its half extents and how far it is turned. In the
// box's own axes +X is the front (depth), +Y is sideways (width) and +Z is up; HalfSize is
// measured before turning and Yaw turns the whole box about Z. A plain value like FVillageBuilding.
struct CHILLFARMGAME_API FVillageBox
{
	FVector Centre = FVector::ZeroVector;
	FVector HalfSize = FVector::ZeroVector;
	float Yaw = 0.f;
};

// The body of a village building and, when the kind has one, its door.
struct CHILLFARMGAME_API FVillageBuildingBoxes
{
	FVillageBox Body;
	TOptional<FVillageBox> Door;

	// On the roof of a house.
	TOptional<FVillageBox> Chimney;
};

// The placeholder boxes of the village buildings: a pure rule that reads a building and the tile
// grid and changes nothing. A later task spawns actors from these numbers.
namespace VillageBoxes
{
	// The body is the footprint pulled in by FootprintMargin on every side, in world units.
	inline constexpr float FootprintMargin = 10.f;

	// Body heights in world units. Kinds not named here share StoreHeight.
	inline constexpr float WellHeight = 100.f;
	inline constexpr float NoticeboardHeight = 150.f;
	inline constexpr float SeedStallHeight = 250.f;
	inline constexpr float StoreHeight = 400.f;
	inline constexpr float HouseHeight = 350.f;
	inline constexpr float InnHeight = 550.f;
	inline constexpr float TownHallHeight = 600.f;
	inline constexpr float ChapelHeight = 650.f;
	inline constexpr float HenhouseHeight = 200.f;

	// The door box, before turning: DoorDepth along the front axis, DoorWidth sideways, DoorHeight
	// up. It stands on the ground and its centre sits on the plane of the body's front face, so
	// half of its depth sticks out.
	inline constexpr float DoorDepth = 10.f;
	inline constexpr float DoorWidth = 60.f;
	inline constexpr float DoorHeight = 180.f;

	// The chimney stands on the roof, towards the back and to one side.
	inline constexpr float ChimneyWidth = 45.f;
	inline constexpr float ChimneyHeight = 90.f;

	// The body height of a kind, in world units.
	CHILLFARMGAME_API float HeightOf(EVillageBuildingKind InKind);

	// Yaw in degrees for a facing: East 0, South 90, West 180, North 270.
	CHILLFARMGAME_API float YawOf(ETileDirection InFacing);

	// Where a building's boxes are. The ground level is an input, so this never touches the world.
	CHILLFARMGAME_API FVillageBuildingBoxes Place(const FVillageBuilding& InBuilding,
		const FTileGridLayout& InLayout, uint8 InGroundLevel);
}
