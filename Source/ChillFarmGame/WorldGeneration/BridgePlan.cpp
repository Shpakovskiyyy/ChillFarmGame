#include "BridgePlan.h"

#include "TileGrid.h"
#include "TileReachability.h"


TArray<FIntPoint> FBridgeSite::GetWaterTiles() const
{
	TArray<FIntPoint> Tiles;
	for (int32 Step = 1; Step <= Length; ++Step)
	{
		Tiles.Add(First + Along * Step);
		Tiles.Add(First + Along * Step + GetSide());
	}
	return Tiles;
}

TArray<FIntPoint> FBridgeSite::GetBankTiles() const
{
	return { First, First + GetSide(), GetFarBank(), GetFarBank() + GetSide() };
}


namespace BridgePlan
{
	namespace
	{
		constexpr uint32 BridgeSalt = 0x42524447;

		// At most one crossing is tried per square of this many tiles, so a long river does not take long to plan.
		constexpr int32 CellTiles = 16;

		const FTileData* FindBank(const FTileGrid& InGrid, const FIntPoint& InTile)
		{
			const auto* Tile = InGrid.FindTile(InTile);
			return Tile && TileReachability::IsWalkable(*Tile) && !Tile->IsSlope() ? Tile : nullptr;
		}
	}

	TOptional<FBridgeSite> FindCrossing(const FTileGrid& InGrid, const FIntPoint& InFirst, const FIntPoint& InAlong)
	{
		FBridgeSite Site;
		Site.First = InFirst;
		Site.Along = InAlong;
		const auto Side = Site.GetSide();
		const auto* Bank = FindBank(InGrid, InFirst);
		const auto* OtherLane = FindBank(InGrid, InFirst + Side);
		if (!Bank || !OtherLane || Bank->Height != OtherLane->Height) return {};

		for (int32 Step = 1; Step <= MaxLength + 1; ++Step)
		{
			const auto Coordinates = InFirst + InAlong * Step;
			const auto* Tile = InGrid.FindTile(Coordinates);
			const auto* Next = InGrid.FindTile(Coordinates + Side);
			if (!Tile || !Next || Tile->IsWater() != Next->IsWater()) return {};
			if (Tile->IsWater())
			{
				if (Tile->Height > Bank->Height || Next->Height > Bank->Height) return {};
				continue;
			}

			// The first land: the other bank, or no place for a bridge.
			const auto bLevel = FindBank(InGrid, Coordinates) && FindBank(InGrid, Coordinates + Side)
				&& Tile->Height == Bank->Height && Next->Height == Bank->Height;
			Site.Length = Step - 1;
			return bLevel && Site.Length > 0 ? TOptional<FBridgeSite>(Site) : TOptional<FBridgeSite>();
		}
		return {};
	}

	bool CanWalk(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InTo, int32 InMaxSteps)
	{
		if (!InGrid.Contains(InFrom) || !InGrid.Contains(InTo)) return false;

		// Nothing further than the steps reach can be on the way.
		const int32 Span = 2 * InMaxSteps + 1;
		const auto Corner = InFrom - FIntPoint(InMaxSteps, InMaxSteps);
		TBitArray<> Seen(false, Span * Span);
		auto Visit = [&Seen, &Corner, Span](const FIntPoint& InTile)
		{
			const auto Local = InTile - Corner;
			auto Bit = Seen[Local.Y * Span + Local.X];
			if (Bit) return false;
			Bit = true;
			return true;
		};

		TArray<FIntPoint> Edge = { InFrom };
		Visit(InFrom);
		for (int32 Step = 0; Step <= InMaxSteps && !Edge.IsEmpty(); ++Step)
		{
			TArray<FIntPoint> Next;
			for (const auto& Tile : Edge)
			{
				if (Tile == InTo) return true;
				if (Step == InMaxSteps) continue;
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto* Neighbor = InGrid.FindTile(Tile + Offset);
					if (Neighbor && TileReachability::CanStep(InGrid.GetTile(Tile), *Neighbor, Offset) && Visit(Tile + Offset)) Next.Add(Tile + Offset);
				}
			}
			Edge = MoveTemp(Next);
		}
		return false;
	}

	TArray<FBridgeSite> Plan(const FTileGrid& InGrid, int32 InSeed, const TSet<FIntPoint>& InBlocked)
	{
		TArray<FBridgeSite> Candidates;
		const auto Size = InGrid.GetSize();
		auto FindInCell = [&InGrid, &InBlocked, &Size](const FIntPoint& InCell) -> TOptional<FBridgeSite>
		{
			const auto Begin = InCell * CellTiles;
			const auto End = (Begin + FIntPoint(CellTiles, CellTiles)).ComponentMin(Size);
			for (int32 Y = Begin.Y; Y < End.Y; ++Y)
			{
				for (int32 X = Begin.X; X < End.X; ++X)
				{
					if (InGrid.GetTile(FIntPoint(X, Y)).IsWater()) continue;
					for (const auto& Along : { FIntPoint(1, 0), FIntPoint(0, 1) })
					{
						const auto Site = FindCrossing(InGrid, FIntPoint(X, Y), Along);
						if (Site && !Site->GetBankTiles().ContainsByPredicate([&InBlocked](const FIntPoint& InTile) { return InBlocked.Contains(InTile); })) return Site;
					}
				}
			}
			return {};
		};
		for (int32 Y = 0; Y * CellTiles < Size.Y; ++Y)
		{
			for (int32 X = 0; X * CellTiles < Size.X; ++X) if (const auto Site = FindInCell(FIntPoint(X, Y))) Candidates.Add(*Site);
		}

		// In an order of the seed's own, so the bridges spread over the map and not over its first rows.
		FRandomStream Random(static_cast<int32>(MurmurFinalize32(static_cast<uint32>(InSeed) ^ BridgeSalt)));
		for (int32 Index = Candidates.Num() - 1; Index > 0; --Index) Candidates.Swap(Index, Random.RandRange(0, Index));

		constexpr int32 FullDamage = 100;
		TArray<FBridgeSite> Sites;
		for (auto& Site : Candidates)
		{
			if (Sites.Num() >= MaxBridges) break;
			const auto bCrowded = Sites.ContainsByPredicate([&Site](const FBridgeSite& InOther)
			{
				const auto Away = Site.First - InOther.First;
				return FMath::Max(FMath::Abs(Away.X), FMath::Abs(Away.Y)) < MinSpacing;
			});
			if (bCrowded || CanWalk(InGrid, Site.First, Site.GetFarBank(), MinDetour)) continue;

			Site.Damage = Random.RandRange(MinDamage, FullDamage);
			Sites.Add(Site);
		}
		return Sites;
	}
}
