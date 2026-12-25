#include "TownSite.h"

#include "TileReachability.h"

namespace TownSite
{
	namespace
	{
		// The flat patch the middle needs for a square: half its sides.
		constexpr int32 SquareHalfSide = 4;

		// The part of the map within reach of a candidate town.
		struct FSurvey
		{
			FIntPoint Origin = FIntPoint::ZeroValue;
			int32 Side = 0;
			// Walkable from the farm without leaving the window.
			TArray<bool> Reached;
			// By a lot's north-west tile: it is flat, bare, on one level, free and reached.
			TArray<bool> Lot;

			int32 Index(const FIntPoint& InTile) const { return InTile.X - Origin.X + (InTile.Y - Origin.Y) * Side; }
			bool Has(const FIntPoint& InTile) const
			{
				const auto Local = InTile - Origin;
				return Local.X >= 0 && Local.Y >= 0 && Local.X < Side && Local.Y < Side;
			}
		};

		bool IsBare(const FTileGrid& InGrid, const FTownInput& InInput, const FIntPoint& InTile)
		{
			const auto* Data = InGrid.FindTile(InTile);
			if (!Data || Data->IsSlope()) return false;
			if (Data->Type != ETileType::Grass && Data->Type != ETileType::Dirt && Data->Type != ETileType::Sand) return false;
			if (InInput.Kept.Contains(InTile)) return false;
			return !Data->HasFlag(ETileFlags::Occupied) || InInput.FreeGround.Contains(InTile);
		}

		bool IsFlatPatch(const FTileGrid& InGrid, const FTownInput& InInput, const FIntPoint& InMin, const FIntPoint& InSize)
		{
			const auto* First = InGrid.FindTile(InMin);
			if (!First) return false;
			for (int32 Y = 0; Y < InSize.Y; ++Y)
			{
				for (int32 X = 0; X < InSize.X; ++X)
				{
					const auto Tile = InMin + FIntPoint(X, Y);
					if (!IsBare(InGrid, InInput, Tile) || InGrid.GetTile(Tile).Height != First->Height) return false;
				}
			}
			return true;
		}

		FSurvey Survey(const FTileGrid& InGrid, const FTownInput& InInput, int32 InReach)
		{
			FSurvey Result;
			Result.Origin = InInput.Farm - FIntPoint(InReach, InReach);
			Result.Side = 2 * InReach + 1;
			Result.Reached.Init(false, Result.Side * Result.Side);
			Result.Lot.Init(false, Result.Side * Result.Side);
			if (!InGrid.FindTile(InInput.Farm)) return Result;

			TArray<FIntPoint> Queue = { InInput.Farm };
			Result.Reached[Result.Index(InInput.Farm)] = true;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const auto Tile = Queue[Head];
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (!Result.Has(Next) || Result.Reached[Result.Index(Next)]) continue;
					const auto* Data = InGrid.FindTile(Next);
					if (!Data || !TileReachability::CanStep(InGrid.GetTile(Tile), *Data, Offset)) continue;
					Result.Reached[Result.Index(Next)] = true;
					Queue.Add(Next);
				}
			}
			for (const auto& Tile : Queue)
			{
				Result.Lot[Result.Index(Tile)] = IsFlatPatch(InGrid, InInput, Tile, FIntPoint(LotSide, LotSide));
			}
			return Result;
		}

		// Lots that fit side by side in the disk, taken greedily row by row.
		int32 CountLots(const FSurvey& InSurvey, const FIntPoint& InCentre, int32 InRadius, TArray<bool>& Used)
		{
			const int32 Side = 2 * InRadius + 1;
			const auto Min = InCentre - FIntPoint(InRadius, InRadius);
			Used.Init(false, Side * Side);
			int32 Count = 0;
			constexpr int32 Far = LotSide - 1;
			for (int32 V = 0; V + LotSide <= Side; ++V)
			{
				for (int32 U = 0; U + LotSide <= Side; ++U)
				{
					const int32 DX = FMath::Max(FMath::Abs(U - InRadius), FMath::Abs(U + Far - InRadius));
					const int32 DY = FMath::Max(FMath::Abs(V - InRadius), FMath::Abs(V + Far - InRadius));
					if (DX * DX + DY * DY > InRadius * InRadius) continue;
					const auto Tile = Min + FIntPoint(U, V);
					if (!InSurvey.Has(Tile) || !InSurvey.Lot[InSurvey.Index(Tile)]) continue;
					// Two squares of one size overlap only when a corner of one lies in the other.
					if (Used[U + V * Side] || Used[U + Far + V * Side] || Used[U + (V + Far) * Side]
						|| Used[U + Far + (V + Far) * Side]) continue;
					for (int32 Y = 0; Y < LotSide; ++Y)
					{
						for (int32 X = 0; X < LotSide; ++X) Used[U + X + (V + Y) * Side] = true;
					}
					++Count;
				}
			}
			return Count;
		}
	}

	FIntPoint Pick(const FTileGrid& InGrid, const FTownInput& InInput, const FTownSiteSettings& InSettings)
	{
		const int32 Near = FMath::Max(0, InSettings.Near);
		const int32 Far = FMath::Max(Near, InSettings.Far);
		const int32 Step = FMath::Max(1, InSettings.Step);
		const int32 Radius = FMath::Max(LotSide, InSettings.Radius);
		const auto Ground = Survey(InGrid, InInput, Far + Radius);

		auto Best = FIntPoint::NoneValue;
		int32 BestLots = LeastLots - 1;
		int64 BestDistance = MAX_int64;
		TArray<bool> Used;
		for (int32 Y = -Far; Y <= Far; Y += Step)
		{
			for (int32 X = -Far; X <= Far; X += Step)
			{
				const int64 Distance = static_cast<int64>(X) * X + static_cast<int64>(Y) * Y;
				if (Distance < static_cast<int64>(Near) * Near || Distance > static_cast<int64>(Far) * Far) continue;
				const auto Centre = InInput.Farm + FIntPoint(X, Y);
				if (!Ground.Has(Centre) || !Ground.Reached[Ground.Index(Centre)]) continue;
				const auto Patch = FIntPoint(2 * SquareHalfSide + 1, 2 * SquareHalfSide + 1);
				if (!IsFlatPatch(InGrid, InInput, Centre - FIntPoint(SquareHalfSide, SquareHalfSide), Patch)) continue;

				const int32 Lots = FMath::Min(CountLots(Ground, Centre, Radius, Used), InSettings.EnoughLots);
				if (Lots < BestLots || (Lots == BestLots && Distance >= BestDistance)) continue;
				Best = Centre;
				BestLots = Lots;
				BestDistance = Distance;
			}
		}
		return Best;
	}
}
