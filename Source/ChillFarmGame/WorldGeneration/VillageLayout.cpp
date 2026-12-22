#include "VillageLayout.h"
#include "Math/RandomStream.h"

namespace VillageLayout
{
	namespace
	{
		// The noticeboard spots in the order they are tried: east of the centre first, then west,
		// south and north.
		const FIntPoint NoticeboardOffsetOrder[] =
		{
			{ NoticeboardOffset, 0 }, { -NoticeboardOffset, 0 },
			{ 0, NoticeboardOffset }, { 0, -NoticeboardOffset }
		};

		// The one table of kinds and their footprint sides, in placement order. A kind is added by
		// adding it to the enum and one line here.
		struct FKindSide
		{
			EVillageBuildingKind Kind;
			int32 Side;
		};
		constexpr FKindSide KindTable[] =
		{
			{ EVillageBuildingKind::Well,         WellSide },
			{ EVillageBuildingKind::Noticeboard,  NoticeboardSide },
			{ EVillageBuildingKind::GeneralStore, StoreSide },
			{ EVillageBuildingKind::Smithy,       StoreSide },
			{ EVillageBuildingKind::SeedStall,    SeedStallSide },
			{ EVillageBuildingKind::FeedStore,    StoreSide },
			{ EVillageBuildingKind::House,        HouseSide },
		};

		// The ground a building may stand on. Farmland and Road are not in it: the first is the
		// player's and the second is laid between places.
		constexpr ETileType BuildableTypes[] = { ETileType::Grass, ETileType::Dirt, ETileType::Sand };

		// A building of the given kind with its first tile at InNW, facing south for now; the caller
		// that knows the well sets the real facing.
		FVillageBuilding MakeBuilding(EVillageBuildingKind InKind, const FIntPoint& InNW, int32 InSide)
		{
			FVillageBuilding Building;
			Building.Kind = InKind;
			Building.NW = InNW;
			Building.Size = FIntPoint(InSide, InSide);
			Building.Facing = ETileDirection::South;
			return Building;
		}

		bool IsBuildableTerrain(const FTileData& InTile, uint8 InHeight)
		{
			if (InTile.IsSlope() || InTile.Height != InHeight) return false;
			for (const auto Type : BuildableTypes) if (InTile.Type == Type) return true;
			return false;
		}

		// A resource excuses only the Occupied flag. Earlier buildings still block the tile.
		bool StandsOnGround(const FTileGrid& InGrid, const FVillageBuilding& InBuilding, uint8 InCentreHeight,
			const TSet<FIntPoint>& InFreeGround, const TSet<FIntPoint>& InOccupied)
		{
			for (int32 Y = 0; Y < InBuilding.Size.Y; ++Y)
			{
				for (int32 X = 0; X < InBuilding.Size.X; ++X)
				{
					const auto Tile = InBuilding.NW + FIntPoint(X, Y);
					const auto* Data = InGrid.FindTile(Tile);
					if (!Data || !IsBuildableTerrain(*Data, InCentreHeight)) return false;
					if (InOccupied.Contains(Tile)) return false;
					if (Data->HasFlag(ETileFlags::Occupied) && !InFreeGround.Contains(Tile)) return false;
				}
			}
			return true;
		}

		// True when every tile of the footprint is at Chebyshev distance MinPlacementDistance to
		// MaxPlacementDistance tiles from the well.
		bool InPlacementBand(const FVillageBuilding& InBuilding, const FIntPoint& InCentre)
		{
			for (int32 Y = InBuilding.NW.Y; Y < InBuilding.NW.Y + InBuilding.Size.Y; ++Y)
			{
				for (int32 X = InBuilding.NW.X; X < InBuilding.NW.X + InBuilding.Size.X; ++X)
				{
					const int32 Distance = FMath::Max(FMath::Abs(X - InCentre.X), FMath::Abs(Y - InCentre.Y));
					if (Distance < MinPlacementDistance || Distance > MaxPlacementDistance) return false;
				}
			}
			return true;
		}

		// How far apart two footprints are in tiles: 0 when their spans overlap or touch on an axis.
		// Two buildings must leave at least one empty tile between them, so the gap must be >= 1.
		int32 FootprintGap(const FVillageBuilding& A, const FVillageBuilding& B)
		{
			const int32 X = FMath::Max(FMath::Max(A.NW.X - (B.NW.X + B.Size.X), B.NW.X - (A.NW.X + A.Size.X)), 0);
			const int32 Y = FMath::Max(FMath::Max(A.NW.Y - (B.NW.Y + B.Size.Y), B.NW.Y - (A.NW.Y + A.Size.Y)), 0);
			return FMath::Max(X, Y);
		}

		bool LeavesATileFromAll(const TArray<FVillageBuilding>& InPlaced, const FVillageBuilding& InBuilding)
		{
			for (const auto& Placed : InPlaced) if (FootprintGap(Placed, InBuilding) < 1) return false;
			return true;
		}

		// The direction from a building's centre towards the well: the axis the well lies further on
		// wins, ties go to X. The well stands on the well tile itself, so it is never asked.
		ETileDirection FaceTowards(const FIntPoint& InBuildingCentre, const FIntPoint& InWell)
		{
			const auto Offset = InWell - InBuildingCentre;
			if (FMath::Abs(Offset.X) >= FMath::Abs(Offset.Y))
			{
				return Offset.X > 0 ? ETileDirection::East : ETileDirection::West;
			}
			return Offset.Y > 0 ? ETileDirection::South : ETileDirection::North;
		}

		// Place one kind at one fitting place picked at random from the stream. Candidates are
		// gathered in Y-then-X order, so the same stream always picks the same place. With no
		// fitting place the kind is left out.
		void PlaceRandomly(const FTileGrid& InGrid, TArray<FVillageBuilding>& InResult, EVillageBuildingKind InKind,
			const FIntPoint& InCentre, uint8 InCentreHeight, FRandomStream& InStream,
			const TSet<FIntPoint>& InFreeGround, const TSet<FIntPoint>& InOccupied)
		{
			const int32 Side = SizeOf(InKind).X;
			TArray<FIntPoint> Candidates;
			for (int32 Y = InCentre.Y - MaxPlacementDistance; Y <= InCentre.Y + MaxPlacementDistance; ++Y)
			{
				for (int32 X = InCentre.X - MaxPlacementDistance; X <= InCentre.X + MaxPlacementDistance; ++X)
				{
					const auto Candidate = MakeBuilding(InKind, FIntPoint(X, Y), Side);
					if (!InPlacementBand(Candidate, InCentre)) continue;
					if (!StandsOnGround(InGrid, Candidate, InCentreHeight, InFreeGround, InOccupied)) continue;
					if (!LeavesATileFromAll(InResult, Candidate)) continue;
					Candidates.Add(Candidate.NW);
				}
			}
			if (Candidates.IsEmpty()) return;

			auto Chosen = MakeBuilding(InKind, Candidates[InStream.RandRange(0, Candidates.Num() - 1)], Side);
			Chosen.Facing = FaceTowards(Chosen.GetCentre(), InCentre);
			InResult.Add(Chosen);
		}
	}

	TArray<EVillageBuildingKind> KindOrder()
	{
		TArray<EVillageBuildingKind> Result;
		for (const auto& Entry : KindTable) Result.Add(Entry.Kind);
		return Result;
	}

	FIntPoint SizeOf(EVillageBuildingKind InKind)
	{
		const int32 Side = KindTable[static_cast<uint8>(InKind)].Side;
		return FIntPoint(Side, Side);
	}

	bool IsBuildable(const FTileData& InTile, uint8 InHeight)
	{
		return !InTile.HasFlag(ETileFlags::Occupied) && IsBuildableTerrain(InTile, InHeight);
	}

	TArray<FVillageBuilding> Build(const FTileGrid& InGrid, const FIntPoint& InCentre, int32 InSeed,
		TConstArrayView<FIntPoint> InFreeGround)
	{
		return Build(InGrid, InCentre, InSeed, TSet<FIntPoint>(InFreeGround), {});
	}

	TArray<FVillageBuilding> Build(const FTileGrid& InGrid, const FIntPoint& InCentre, int32 InSeed,
		const TSet<FIntPoint>& InFreeGround, const TSet<FIntPoint>& InOccupied)
	{
		TArray<FVillageBuilding> Result;
		const auto* CentreData = InGrid.FindTile(InCentre);
		if (!CentreData) return Result;

		const uint8 CentreHeight = CentreData->Height;
		const auto Well = MakeBuilding(EVillageBuildingKind::Well, InCentre, WellSide);
		if (!StandsOnGround(InGrid, Well, CentreHeight, InFreeGround, InOccupied)) return Result;
		Result.Add(Well);

		FRandomStream Stream(static_cast<int32>(PlacementSalt ^ static_cast<uint32>(InSeed)));
		const int32 HouseCount = Stream.RandRange(MinHouses, MaxHouses);

		// The noticeboard: the first spot of NoticeboardOffsetOrder that stands on ground and
		// leaves a tile from the placed buildings; none free, no board.
		auto Board = MakeBuilding(EVillageBuildingKind::Noticeboard, InCentre, NoticeboardSide);
		for (const auto& Offset : NoticeboardOffsetOrder)
		{
			Board.NW = InCentre + Offset;
			if (!StandsOnGround(InGrid, Board, CentreHeight, InFreeGround, InOccupied)) continue;
			if (!LeavesATileFromAll(Result, Board)) continue;

			Board.Facing = FaceTowards(Board.GetCentre(), InCentre);
			Result.Add(Board);
			break;
		}

		for (const auto& Entry : KindTable)
		{
			if (Entry.Kind == EVillageBuildingKind::Well || Entry.Kind == EVillageBuildingKind::Noticeboard) continue;
			const int32 Count = Entry.Kind == EVillageBuildingKind::House ? HouseCount : 1;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				PlaceRandomly(InGrid, Result, Entry.Kind, InCentre, CentreHeight, Stream, InFreeGround, InOccupied);
			}
		}

		return Result;
	}
}
