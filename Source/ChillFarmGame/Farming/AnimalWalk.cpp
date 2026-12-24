#include "AnimalWalk.h"

#include "StationLot.h"
#include "TileGrid.h"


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

	FIntPoint FindDoor(const FTileGrid& InGrid, const FIntPoint& InFront, TFunctionRef<bool(const FIntPoint&)> InIsFree)
	{
		const auto* House = InGrid.FindTile(InFront);
		if (!House) return FIntPoint::NoneValue;

		// One tile less than the yard: the search is centred a tile in front of the house.
		return StationLot::FindNear(InFront + FIntPoint(0, 1), YardRadius - 1, [&](const FIntPoint& InTile)
		{
			const auto* Tile = InGrid.FindTile(InTile);
			return Tile && Tile->Height == House->Height && InIsFree(InTile);
		});
	}
}
