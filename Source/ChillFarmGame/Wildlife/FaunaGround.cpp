#include "FaunaGround.h"

#include "TileGrid.h"
#include "TileReachability.h"

#include "Algo/Reverse.h"


namespace FaunaGround
{
	bool IsBlocked(const FFaunaGround& InGround, const FIntPoint& InTile)
	{
		const auto* Tile = InGround.Grid.FindTile(InTile);
		if (!Tile || !Tile->IsGenerated()) return true;
		if (Tile->Type == ETileType::Farmland || Tile->HasFlag(ETileFlags::Occupied)) return true;
		return InGround.IsManMade(InTile);
	}

	bool CanStand(const FFaunaGround& InGround, const FIntPoint& InTile, EFaunaFooting InFooting)
	{
		if (IsBlocked(InGround, InTile)) return false;
		const auto bWater = InGround.Grid.GetTile(InTile).IsWater();
		return InFooting == EFaunaFooting::Water ? bWater : !bWater;
	}

	bool CanStep(const FFaunaGround& InGround, const FIntPoint& InFrom, const FIntPoint& InTo, EFaunaFooting InFooting)
	{
		const auto Offset = InTo - InFrom;
		if (Offset == FIntPoint::ZeroValue || FMath::Abs(Offset.X) > 1 || FMath::Abs(Offset.Y) > 1) return false;
		if (Offset.X != 0 && Offset.Y != 0)
		{
			for (const auto& Beside : { InFrom + FIntPoint(Offset.X, 0), InFrom + FIntPoint(0, Offset.Y) })
			{
				if (!CanStep(InGround, InFrom, Beside, InFooting) || !CanStep(InGround, Beside, InTo, InFooting)) return false;
			}
			return true;
		}

		const auto* From = InGround.Grid.FindTile(InFrom);
		if (!From || !CanStand(InGround, InTo, InFooting)) return false;
		const auto& To = InGround.Grid.GetTile(InTo);
		if (InFooting == EFaunaFooting::Water) return From->IsWater() && From->Height == To.Height;
		return TileReachability::CanStep(*From, To, Offset);
	}

	bool IsClearOfPeople(const FFaunaGround& InGround, const FIntPoint& InTile, int32 InRadius)
	{
		for (int32 Y = -InRadius; Y <= InRadius; ++Y)
		{
			for (int32 X = -InRadius; X <= InRadius; ++X)
			{
				const auto Near = InTile + FIntPoint(X, Y);
				const auto* Tile = InGround.Grid.FindTile(Near);
				if (Tile && (Tile->Type == ETileType::Farmland || InGround.IsManMade(Near))) return false;
			}
		}
		return true;
	}

	bool HasWaterBeside(const FFaunaGround& InGround, const FIntPoint& InTile)
	{
		const auto* Bank = InGround.Grid.FindTile(InTile);
		if (!Bank) return false;
		for (const auto& Offset : FTileGrid::GetCardinalOffsets())
		{
			const auto* Tile = InGround.Grid.FindTile(InTile + Offset);
			// The top of a cliff over water is no shore.
			if (Tile && Tile->IsWater() && Bank->Height <= Tile->Height + 1) return true;
		}
		return false;
	}

	bool HasCover(const FFaunaGround& InGround, const FIntPoint& InTile)
	{
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const auto Near = InTile + FIntPoint(X, Y);
				const auto* Tile = InGround.Grid.FindTile(Near);
				if (Tile && Tile->HasFlag(ETileFlags::Occupied) && !InGround.IsManMade(Near)) return true;
			}
		}
		return false;
	}

	int32 CountWater(const FFaunaGround& InGround, const FIntPoint& InTile, int32 InRadius)
	{
		int32 Count = 0;
		for (int32 Y = -InRadius; Y <= InRadius; ++Y)
		{
			for (int32 X = -InRadius; X <= InRadius; ++X)
			{
				const auto* Tile = InGround.Grid.FindTile(InTile + FIntPoint(X, Y));
				if (Tile && Tile->IsWater()) ++Count;
			}
		}
		return Count;
	}
}


void FFaunaField::Build(const FFaunaGround& InGround, const FIntPoint& InFrom, int32 InRadius, EFaunaFooting InFooting)
{
	Build(InGround, InFrom, InRadius, InFooting, [](const FIntPoint&) { return false; });
}

void FFaunaField::Build(const FFaunaGround& InGround, const FIntPoint& InFrom, int32 InRadius, EFaunaFooting InFooting,
	TFunctionRef<bool(const FIntPoint&)> InIsShunned)
{
	Min = InFrom - FIntPoint(InRadius, InRadius);
	Side = InRadius * 2 + 1;
	Entered.Init(INDEX_NONE, Side * Side);
	Parents.Reset();
	Reached.Reset();
	if (!InGround.Grid.Contains(InFrom)) return;

	Entered[ToIndex(InFrom)] = 0;
	Parents.Add(INDEX_NONE);
	Reached.Add(InFrom);
	for (int32 Current = 0; Current < Reached.Num(); ++Current)
	{
		const auto From = Reached[Current];
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const auto Next = From + FIntPoint(X, Y);
				const int32 Index = ToIndex(Next);
				if (Index == INDEX_NONE || Entered[Index] != INDEX_NONE) continue;
				if (!FaunaGround::CanStep(InGround, From, Next, InFooting) || InIsShunned(Next)) continue;
				Entered[Index] = Reached.Add(Next);
				Parents.Add(Current);
			}
		}
	}
}

bool FFaunaField::Reaches(const FIntPoint& InTile) const
{
	const int32 Index = ToIndex(InTile);
	return Index != INDEX_NONE && Entered[Index] != INDEX_NONE;
}

TArray<FIntPoint> FFaunaField::PathTo(const FIntPoint& InTile) const
{
	TArray<FIntPoint> Path;
	if (!Reaches(InTile)) return Path;

	for (int32 Current = Entered[ToIndex(InTile)]; Current > 0; Current = Parents[Current]) Path.Add(Reached[Current]);
	Algo::Reverse(Path);
	return Path;
}

int32 FFaunaField::ToIndex(const FIntPoint& InTile) const
{
	const auto Local = InTile - Min;
	if (Local.X < 0 || Local.Y < 0 || Local.X >= Side || Local.Y >= Side) return INDEX_NONE;
	return Local.X + Local.Y * Side;
}
