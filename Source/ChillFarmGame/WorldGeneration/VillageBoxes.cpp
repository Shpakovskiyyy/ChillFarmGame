#include "VillageBoxes.h"

namespace VillageBoxes
{
	// The enum order of EVillageBuildingKind, so the table below is indexed by the value.
	// The heights: Well 100, Noticeboard 150, SeedStall 250, GeneralStore 400, Smithy 400,
	// FeedStore 400, House 350.
	float HeightOf(EVillageBuildingKind InKind)
	{
		switch (InKind)
		{
		case EVillageBuildingKind::Well: return WellHeight;
		case EVillageBuildingKind::Noticeboard: return NoticeboardHeight;
		case EVillageBuildingKind::SeedStall: return SeedStallHeight;
		case EVillageBuildingKind::GeneralStore: return StoreHeight;
		case EVillageBuildingKind::Smithy: return StoreHeight;
		case EVillageBuildingKind::FeedStore: return StoreHeight;
		case EVillageBuildingKind::House: return HouseHeight;
		}
		return StoreHeight;
	}

	// The enum order of ETileDirection: North, East, South, West. +X is the front in the box's own
	// axes, so East needs no turning; turning is positive (counterclockwise seen from above).
	float YawOf(ETileDirection InFacing)
	{
		switch (InFacing)
		{
		case ETileDirection::North: return 270.f;
		case ETileDirection::East: return 0.f;
		case ETileDirection::South: return 90.f;
		case ETileDirection::West: return 180.f;
		}
		return 0.f;
	}

	static bool HasDoor(EVillageBuildingKind InKind)
	{
		return InKind != EVillageBuildingKind::Well && InKind != EVillageBuildingKind::Noticeboard;
	}

	FVillageBuildingBoxes Place(const FVillageBuilding& InBuilding, const FTileGridLayout& InLayout, uint8 InGroundLevel)
	{
		// The middle of the first and last tile of the footprint, through the grid's one tile to
		// world convention: (TileCenter(NW) + TileCenter(NW + Size - 1)) / 2 per axis.
		const auto First = InLayout.TileCenter(InBuilding.NW);
		const auto Last = InLayout.TileCenter(InBuilding.GetMax());
		const auto Centre = (First + Last) * 0.5;

		const auto GroundZ = InLayout.LevelToZ(InGroundLevel);

		// Half extents of the footprint minus the margin on every side. Every footprint the layout
		// makes is square, so both horizontal halves are equal and a yaw of 0, 90, 180 or 270 only
		// swaps them: turning never changes the ground the box covers.
		FVillageBox Body;
		const FVector XYHalf((static_cast<double>(InBuilding.Size.X) * InLayout.TileSize - 2.f * FootprintMargin) * 0.5,
			(static_cast<double>(InBuilding.Size.Y) * InLayout.TileSize - 2.f * FootprintMargin) * 0.5, 0.f);
		Body.HalfSize = FVector(XYHalf.X, XYHalf.Y, HeightOf(InBuilding.Kind) * 0.5);
		Body.Centre = FVector(Centre.X, Centre.Y, GroundZ + Body.HalfSize.Z);
		Body.Yaw = YawOf(InBuilding.Facing);

		FVillageBuildingBoxes Result;
		Result.Body = Body;
		if (!HasDoor(InBuilding.Kind)) return Result;

		// The door stands on the ground, centred on the plane of the body's front face: one body
		// half extent out along the facing, so half of its depth sticks out.
		FVillageBox Door;
		Door.HalfSize = FVector(DoorDepth * 0.5, DoorWidth * 0.5, DoorHeight * 0.5);
		const auto Front = TileData::GetDirectionOffset(InBuilding.Facing);
		Door.Centre = Body.Centre + FVector(Front.X, Front.Y, 0.0) * Body.HalfSize.X;
		Door.Centre.Z = GroundZ + Door.HalfSize.Z;
		Door.Yaw = Body.Yaw;

		Result.Door = Door;

		if (InBuilding.Kind != EVillageBuildingKind::House) return Result;
		FVillageBox Chimney;
		Chimney.HalfSize = FVector(ChimneyWidth * 0.5, ChimneyWidth * 0.5, ChimneyHeight * 0.5);
		const FVector OnRoof(-0.5 * Body.HalfSize.X, 0.5 * Body.HalfSize.Y, Body.HalfSize.Z + Chimney.HalfSize.Z);
		Chimney.Centre = Body.Centre + FRotator(0.0, Body.Yaw, 0.0).RotateVector(OnRoof);
		Chimney.Yaw = Body.Yaw;
		Result.Chimney = Chimney;
		return Result;
	}
}
