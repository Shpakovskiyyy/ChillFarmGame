#include "VillageGround.h"

#include "VillagerPosts.h"

namespace VillageGround
{
	namespace
	{
		// The one tile outside the footprint on each side.
		const FIntPoint RingOffsets[] =
		{
			{ -1, -1 }, { 0, -1 }, { 1, -1 },
			{ -1,  0 },          { 1,  0 },
			{ -1,  1 }, { 0,  1 }, { 1,  1 },
		};

		// Adds the tile when it is on the map.
		void KeepTile(TSet<FIntPoint>& OutTiles, const FIntPoint& InTile, const FIntPoint& InMapSize)
		{
			if (InTile.X < 0 || InTile.Y < 0 || InTile.X >= InMapSize.X || InTile.Y >= InMapSize.Y) return;
			OutTiles.Add(InTile);
		}
	}

	TSet<FIntPoint> GetTiles(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize)
	{
		TSet<FIntPoint> Result;
		for (const auto& Building : InBuildings)
		{
			for (int32 Y = 0; Y < Building.Size.Y; ++Y)
			{
				for (int32 X = 0; X < Building.Size.X; ++X)
				{
					KeepTile(Result, Building.NW + FIntPoint(X, Y), InMapSize);
				}
			}

			if (Building.Kind == EVillageBuildingKind::Well)
			{
				for (int32 Y = -1; Y <= Building.Size.Y; ++Y)
				{
					for (int32 X = -1; X <= Building.Size.X; ++X) KeepTile(Result, Building.NW + FIntPoint(X, Y), InMapSize);
				}
				continue;
			}

			// The row just outside the facing side: one tile past the footprint edge on that side,
			// stepped along the edge, one tile per footprint tile of that side.
			const auto Step = TileData::GetDirectionOffset(Building.Facing);
			const auto bStepsX = Step.X != 0;
			const auto RowTile = bStepsX
				? FIntPoint(Step.X > 0 ? Building.NW.X + Building.Size.X : Building.NW.X - 1, Building.NW.Y)
				: FIntPoint(Building.NW.X, Step.Y > 0 ? Building.NW.Y + Building.Size.Y : Building.NW.Y - 1);
			const auto RowStep = bStepsX ? FIntPoint(0, 1) : FIntPoint(1, 0);
			const int32 RowLength = bStepsX ? Building.Size.Y : Building.Size.X;
			for (int32 Index = 0; Index < RowLength; ++Index) KeepTile(Result, RowTile + RowStep * Index, InMapSize);
		}
		return Result;
	}

	TSet<FIntPoint> GetDoorways(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize)
	{
		TSet<FIntPoint> Result;
		for (const auto& Building : InBuildings)
		{
			if (Building.Kind == EVillageBuildingKind::Well) continue;

			const auto Door = VillagePosts::GetDoorTile(Building);
			KeepTile(Result, Door, InMapSize);
			for (const auto& Offset : RingOffsets) KeepTile(Result, Door + Offset, InMapSize);
		}
		return Result;
	}

	TSet<FIntPoint> GetClearing(TConstArrayView<FVillageBuilding> InBuildings, const FIntPoint& InMapSize, int32 InTiles)
	{
		TSet<FIntPoint> Result;
		for (const auto& Building : InBuildings)
		{
			for (int32 Y = -InTiles; Y < Building.Size.Y + InTiles; ++Y)
			{
				for (int32 X = -InTiles; X < Building.Size.X + InTiles; ++X) KeepTile(Result, Building.NW + FIntPoint(X, Y), InMapSize);
			}
		}
		return Result;
	}
}
