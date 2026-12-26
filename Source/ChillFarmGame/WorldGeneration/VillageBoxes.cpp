#include "VillageBoxes.h"

namespace VillageBoxes
{
	float HeightOf(EVillageBuildingKind InKind)
	{
		switch (InKind)
		{
		case EVillageBuildingKind::Well: return WellHeight;
		case EVillageBuildingKind::Noticeboard: return NoticeboardHeight;
		case EVillageBuildingKind::SeedStall: return SeedStallHeight;
		case EVillageBuildingKind::MarketStall: return SeedStallHeight;
		case EVillageBuildingKind::House: return HouseHeight;
		case EVillageBuildingKind::Inn: return InnHeight;
		case EVillageBuildingKind::TownHall: return TownHallHeight;
		case EVillageBuildingKind::Chapel: return ChapelHeight;
		case EVillageBuildingKind::Henhouse: return HenhouseHeight;
		default: return StoreHeight;
		}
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

		// Half extents of the footprint minus the margin on every side, before turning: how deep it is behind its
		// front, then how wide across it.
		const auto Front = TileData::GetDirectionOffset(InBuilding.Facing);
		const auto GetHalf = [&InLayout](int32 InTiles) { return (static_cast<double>(InTiles) * InLayout.TileSize - 2.f * FootprintMargin) * 0.5; };
		const int32 Depth = Front.X != 0 ? InBuilding.Size.X : InBuilding.Size.Y;
		const int32 Width = Front.X != 0 ? InBuilding.Size.Y : InBuilding.Size.X;
		FVillageBox Body;
		Body.HalfSize = FVector(GetHalf(Depth), GetHalf(Width), HeightOf(InBuilding.Kind) * 0.5);
		Body.Centre = FVector(Centre.X, Centre.Y, GroundZ + Body.HalfSize.Z);
		Body.Yaw = YawOf(InBuilding.Facing);

		FVillageBuildingBoxes Result;
		Result.Body = Body;
		if (!HasDoor(InBuilding.Kind)) return Result;

		// The door stands on the ground, centred on the plane of the body's front face: one body
		// half extent out along the facing, so half of its depth sticks out.
		FVillageBox Door;
		Door.HalfSize = FVector(DoorDepth * 0.5, DoorWidth * 0.5, DoorHeight * 0.5);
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
