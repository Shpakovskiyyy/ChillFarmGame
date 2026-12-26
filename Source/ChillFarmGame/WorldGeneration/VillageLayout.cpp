#include "VillageLayout.h"
#include "Math/RandomStream.h"

namespace VillageLayout
{
	namespace
	{
		// The noticeboard spots in the order they are tried.
		TArray<FIntPoint> GetNoticeboardOffsets()
		{
			TArray<FIntPoint> Offsets = { { NoticeboardOffset, 0 }, { -NoticeboardOffset, 0 }, { 0, NoticeboardOffset }, { 0, -NoticeboardOffset } };
			for (int32 Ring = NoticeboardOffset; Ring <= MaxNoticeboardOffset; ++Ring)
			{
				for (int32 Y = -Ring; Y <= Ring; ++Y)
				{
					for (int32 X = -Ring; X <= Ring; ++X)
					{
						if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) == Ring) Offsets.AddUnique(FIntPoint(X, Y));
					}
				}
			}
			return Offsets;
		}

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
			{ EVillageBuildingKind::GeneralStore, GeneralStoreSide },
			{ EVillageBuildingKind::Smithy,       SmithySide },
			{ EVillageBuildingKind::SeedStall,    SeedStallSide },
			{ EVillageBuildingKind::FeedStore,    FeedStoreSide },
			{ EVillageBuildingKind::House,        MaxHouseSide },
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
					if (!Data || !IsBuildableGround(*Data, InCentreHeight)) return false;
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
		// gathered in Y-then-X order, so the same stream always picks the same place. False with
		// no fitting place.
		bool PlaceRandomly(const FTileGrid& InGrid, TArray<FVillageBuilding>& InResult, EVillageBuildingKind InKind,
			int32 InSide, const FIntPoint& InCentre, uint8 InCentreHeight, FRandomStream& InStream,
			const TSet<FIntPoint>& InFreeGround, const TSet<FIntPoint>& InOccupied)
		{
			TArray<FIntPoint> Candidates;
			for (int32 Y = InCentre.Y - MaxPlacementDistance; Y <= InCentre.Y + MaxPlacementDistance; ++Y)
			{
				for (int32 X = InCentre.X - MaxPlacementDistance; X <= InCentre.X + MaxPlacementDistance; ++X)
				{
					const auto Candidate = MakeBuilding(InKind, FIntPoint(X, Y), InSide);
					if (!InPlacementBand(Candidate, InCentre)) continue;
					if (!LeavesATileFromAll(InResult, Candidate)) continue;
					if (!StandsOnGround(InGrid, Candidate, InCentreHeight, InFreeGround, InOccupied)) continue;
					Candidates.Add(Candidate.NW);
				}
			}
			if (Candidates.IsEmpty()) return false;

			auto Chosen = MakeBuilding(InKind, Candidates[InStream.RandRange(0, Candidates.Num() - 1)], InSide);
			Chosen.Facing = FaceTowards(Chosen.GetCentre(), InCentre);
			InResult.Add(Chosen);
			return true;
		}

		int32 CountKinds(const TArray<FVillageBuilding>& InBuildings)
		{
			TSet<EVillageBuildingKind> Kinds;
			for (const auto& Building : InBuildings) Kinds.Add(Building.Kind);
			return Kinds.Num();
		}

		int32 GetSmallestSide(const FKindSide& InWanted)
		{
			if (InWanted.Kind == EVillageBuildingKind::House) return TightHouseSide;
			return InWanted.Side >= MinShrinkSide ? InWanted.Side - 1 : InWanted.Side;
		}

		// One of every kind before the second house, so no shop goes missing for the sake of a home, and small houses.
		TArray<FKindSide> PutKindsFirst(TArray<FKindSide> InWanted)
		{
			for (auto& Entry : InWanted) if (Entry.Kind == EVillageBuildingKind::House) Entry.Side = MinHouseSide;

			TArray<FKindSide> Order;
			TArray<FKindSide> More;
			for (const auto& Entry : InWanted)
			{
				const auto bFirst = !Order.ContainsByPredicate([&Entry](const FKindSide& Other) { return Other.Kind == Entry.Kind; });
				(bFirst ? Order : More).Add(Entry);
			}
			Order.StableSort([](const FKindSide& A, const FKindSide& B) { return A.Side > B.Side; });
			Order.Append(More);
			return Order;
		}

		int32 CountTiles(const TArray<FVillageBuilding>& InBuildings)
		{
			int32 Tiles = 0;
			for (const auto& Building : InBuildings) Tiles += Building.Size.X * Building.Size.Y;
			return Tiles;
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
		check(static_cast<uint8>(InKind) < UE_ARRAY_COUNT(KindTable));
		const int32 Side = KindTable[static_cast<uint8>(InKind)].Side;
		return FIntPoint(Side, Side);
	}

	bool IsBuildableGround(const FTileData& InTile, uint8 InHeight)
	{
		if (InTile.IsSlope() || InTile.Height != InHeight) return false;
		for (const auto Type : BuildableTypes) if (InTile.Type == Type) return true;
		return false;
	}

	bool IsBuildable(const FTileData& InTile, uint8 InHeight)
	{
		return !InTile.HasFlag(ETileFlags::Occupied) && IsBuildableGround(InTile, InHeight);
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

		auto Board = MakeBuilding(EVillageBuildingKind::Noticeboard, InCentre, NoticeboardSide);
		for (const auto& Offset : GetNoticeboardOffsets())
		{
			Board.NW = InCentre + Offset;
			if (!StandsOnGround(InGrid, Board, CentreHeight, InFreeGround, InOccupied)) continue;
			if (!LeavesATileFromAll(Result, Board)) continue;

			Board.Facing = FaceTowards(Board.GetCentre(), InCentre);
			Result.Add(Board);
			break;
		}

		TArray<FKindSide> Wanted;
		int32 WantedTiles = 0;
		// The houses of a village take the sizes in turn from here, so neighbours differ.
		constexpr int32 HouseSizes = MaxHouseSide - MinHouseSide + 1;
		const int32 FirstSize = Stream.RandRange(0, HouseSizes - 1);
		for (const auto& Entry : KindTable)
		{
			if (Entry.Kind == EVillageBuildingKind::Well || Entry.Kind == EVillageBuildingKind::Noticeboard) continue;
			const int32 Count = Entry.Kind == EVillageBuildingKind::House ? HouseCount : 1;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				auto Building = Entry;
				if (Entry.Kind == EVillageBuildingKind::House) Building.Side = MinHouseSide + (FirstSize + Index) % HouseSizes;
				Wanted.Add(Building);
				WantedTiles += Building.Side * Building.Side;
			}
		}

		// On cramped land a poor random choice leaves no room for the rest. Try again, in turn with the widest
		// buildings first and with every kind first. Keep the try with the most kinds, then the most buildings,
		// then the largest ones.
		auto WidestFirst = Wanted;
		WidestFirst.StableSort([](const FKindSide& A, const FKindSide& B) { return A.Side > B.Side; });
		const auto KindsFirst = PutKindsFirst(Wanted);
		const auto Start = Result;
		const int32 FullTiles = CountTiles(Start) + WantedTiles;
		for (int32 Try = 0; Try < PlacementTries; ++Try)
		{
			auto Buildings = Start;
			for (const auto& Entry : Try == 0 ? Wanted : Try % 2 == 1 ? WidestFirst : KindsFirst)
			{
				for (int32 Side = Entry.Side; Side >= GetSmallestSide(Entry); --Side)
				{
					if (PlaceRandomly(InGrid, Buildings, Entry.Kind, Side, InCentre, CentreHeight, Stream, InFreeGround, InOccupied)) break;
				}
			}

			const int32 Tiles = CountTiles(Buildings);
			const auto Rate = [](const TArray<FVillageBuilding>& InBuildings) { return MakeTuple(CountKinds(InBuildings), InBuildings.Num(), CountTiles(InBuildings)); };
			if (Rate(Result) < Rate(Buildings)) Result = MoveTemp(Buildings);
			if (Tiles == FullTiles) break;
		}

		Result.StableSort([](const FVillageBuilding& A, const FVillageBuilding& B) { return A.Kind < B.Kind; });
		return Result;
	}
}
