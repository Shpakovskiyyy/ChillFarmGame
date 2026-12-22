#include "AnimalWalk.h"

#include "TileGrid.h"


namespace AnimalWalkPrivate
{
	// The first tile that passes, ring by ring around the middle.
	FIntPoint FindNear(const FIntPoint& InMiddle, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InPasses)
	{
		for (int32 Ring = 0; Ring <= InRadius; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring; ++Y)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
					const auto Tile = InMiddle + FIntPoint(X, Y);
					if (InPasses(Tile)) return Tile;
				}
			}
		}
		return FIntPoint::NoneValue;
	}
}


namespace AnimalWalk
{
	bool IsFree(const FTileData& InTile)
	{
		if (!InTile.IsGenerated() || InTile.IsSlope() || InTile.HasFlag(ETileFlags::Occupied)) return false;
		return InTile.Type == ETileType::Grass || InTile.Type == ETileType::Dirt || InTile.Type == ETileType::Sand;
	}

	FIntPoint Wander(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InHome, float InRoll01, TFunctionRef<bool(const FIntPoint&)> InIsFree)
	{
		const auto* From = InGrid.FindTile(InFrom);
		if (!From) return InFrom;

		TArray<FIntPoint> Choices;
		for (const auto& Step : { FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1) })
		{
			const auto Next = InFrom + Step;
			const auto* Tile = InGrid.FindTile(Next);
			const auto Away = Next - InHome;
			if (!Tile || Tile->Height != From->Height || FMath::Max(FMath::Abs(Away.X), FMath::Abs(Away.Y)) > YardRadius) continue;
			if (InIsFree(Next)) Choices.Add(Next);
		}
		if (Choices.IsEmpty()) return InFrom;
		return Choices[FMath::Clamp(FMath::FloorToInt32(InRoll01 * Choices.Num()), 0, Choices.Num() - 1)];
	}

	FIntPoint FindDoor(const FTileGrid& InGrid, const FIntPoint& InHouse, TFunctionRef<bool(const FIntPoint&)> InIsFree)
	{
		const auto Front = InHouse + HenhouseLot::GetFrontOffset();
		const auto* House = InGrid.FindTile(Front);
		if (!House) return FIntPoint::NoneValue;

		// One tile less than the yard: the search is centred a tile in front of the house.
		return AnimalWalkPrivate::FindNear(Front + FIntPoint(0, 1), YardRadius - 1, [&](const FIntPoint& InTile)
		{
			const auto* Tile = InGrid.FindTile(InTile);
			return Tile && Tile->Height == House->Height && InIsFree(InTile);
		});
	}
}


namespace HenhouseLot
{
	TArray<FIntPoint> GetTiles(const FIntPoint& InCorner)
	{
		TArray<FIntPoint> Tiles;
		for (int32 Y = 0; Y < Depth; ++Y) for (int32 X = 0; X < Width; ++X) Tiles.Add(InCorner + FIntPoint(X, Y));
		return Tiles;
	}

	bool Fits(const FTileGrid& InGrid, const FIntPoint& InCorner, TFunctionRef<bool(const FIntPoint&)> InIsGood)
	{
		const auto* First = InGrid.FindTile(InCorner);
		if (!First) return false;
		for (const auto& Each : GetTiles(InCorner))
		{
			const auto* Tile = InGrid.FindTile(Each);
			if (!Tile || Tile->Height != First->Height || !InIsGood(Each)) return false;
		}
		return true;
	}

	FIntPoint Find(const FTileGrid& InGrid, const FIntPoint& InWanted, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InIsGood)
	{
		return AnimalWalkPrivate::FindNear(InWanted, InRadius, [&](const FIntPoint& InTile) { return Fits(InGrid, InTile, InIsGood); });
	}
}
