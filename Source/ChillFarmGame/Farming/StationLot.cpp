#include "StationLot.h"

#include "TileGrid.h"


namespace StationLot
{
	TArray<FIntPoint> GetTiles(const FIntPoint& InCorner, const FIntPoint& InSize)
	{
		TArray<FIntPoint> Tiles;
		Tiles.Reserve(InSize.X * InSize.Y);
		for (int32 Y = 0; Y < InSize.Y; ++Y) for (int32 X = 0; X < InSize.X; ++X) Tiles.Add(InCorner + FIntPoint(X, Y));
		return Tiles;
	}

	bool Fits(const FTileGrid& InGrid, const FIntPoint& InCorner, const FIntPoint& InSize, TFunctionRef<bool(const FIntPoint&)> InIsGood)
	{
		const auto* First = InGrid.FindTile(InCorner);
		if (!First) return false;
		for (const auto& Each : GetTiles(InCorner, InSize))
		{
			const auto* Tile = InGrid.FindTile(Each);
			if (!Tile || Tile->Height != First->Height || !InIsGood(Each)) return false;
		}
		return true;
	}

	FIntPoint Find(const FTileGrid& InGrid, const FIntPoint& InWanted, const FIntPoint& InSize, int32 InRadius, TFunctionRef<bool(const FIntPoint&)> InIsGood)
	{
		return FindNear(InWanted, InRadius, [&](const FIntPoint& InTile) { return Fits(InGrid, InTile, InSize, InIsGood); });
	}

	FIntPoint FindStandingTile(const FTileGrid& InGrid, const FIntPoint& InTile)
	{
		constexpr int32 SearchRadiusTiles = 8;
		const auto* Under = InGrid.FindTile(InTile);
		if (!Under) return FIntPoint::NoneValue;
		return FindNear(InTile, SearchRadiusTiles, [&InGrid, Under](const FIntPoint& InCandidate)
		{
			const auto* Tile = InGrid.FindTile(InCandidate);
			return Tile && Tile->IsGenerated() && !Tile->IsSlope() && !Tile->IsWater() && Tile->Height == Under->Height && !Tile->HasFlag(ETileFlags::Occupied);
		});
	}

	int32 GetDistance(const FIntPoint& InCorner, const FIntPoint& InSize, const FIntPoint& InTile)
	{
		const auto Last = InCorner + InSize - FIntPoint(1, 1);
		const auto X = FMath::Max3(InCorner.X - InTile.X, InTile.X - Last.X, 0);
		const auto Y = FMath::Max3(InCorner.Y - InTile.Y, InTile.Y - Last.Y, 0);
		return FMath::Max(X, Y);
	}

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
