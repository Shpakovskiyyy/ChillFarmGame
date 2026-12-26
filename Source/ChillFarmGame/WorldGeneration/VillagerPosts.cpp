#include "VillagerPosts.h"

#include "Birthdays.h"
#include "TileReachability.h"
#include "VillageJobs.h"
#include "VillageWalk.h"

namespace VillagePostsPrivate
{
	// The eight tiles around the village centre, in the order villagers take them on the square.
	const FIntPoint SquareOrder[] = {
		FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1),
		FIntPoint(1, 1), FIntPoint(-1, 1), FIntPoint(-1, -1), FIntPoint(1, -1),
	};

	// None for those who work at home, or whose workplace this village does not have.
	const FVillageBuilding* FindWorkplace(int32 InVillager, const FVillagePlan& InPlan)
	{
		const auto& Job = VillageJobs::Get(InVillager);
		if (!Job.Workplace.IsSet()) return nullptr;

		int32 Before = Job.Building;
		return InPlan.Buildings.FindByPredicate([&Job, &Before](const FVillageBuilding& InBuilding) { return InBuilding.Kind == Job.Workplace && Before-- == 0; });
	}

	// A tile someone can stand on: walkable, flat, at a height and free.
	bool IsStandable(const FTileGrid& InGrid, const FIntPoint& InTile, uint8 InHeight)
	{
		const auto* Tile = InGrid.FindTile(InTile);
		return Tile && TileReachability::IsWalkable(*Tile) && !Tile->IsSlope()
			&& Tile->Height == InHeight && !Tile->HasFlag(ETileFlags::Occupied);
	}

	TArray<const FVillageBuilding*> GetHouses(const FVillagePlan& InPlan)
	{
		TArray<const FVillageBuilding*> Houses;
		for (const auto& Building : InPlan.Buildings) if (Building.Kind == EVillageBuildingKind::House) Houses.Add(&Building);
		return Houses;
	}

	// The houses are shared out in building order. Null in a village without any.
	const FVillageBuilding* FindHouse(int32 InVillager, const FVillagePlan& InPlan)
	{
		const auto Houses = GetHouses(InPlan);
		return Houses.IsEmpty() ? nullptr : Houses[InVillager % Houses.Num()];
	}

	// Indoors, at the door of their house. Without houses it is the workplace, and without that the middle of the village.
	FVillagerPost GetHomePost(int32 InVillager, const FVillagePlan& InPlan)
	{
		const auto* House = FindHouse(InVillager, InPlan);
		const auto* Home = House ? House : FindWorkplace(InVillager, InPlan);
		return { true, Home ? VillagePosts::GetDoorTile(*Home) : InPlan.Centre };
	}

	// The tiles around a building that can be stood on, the nearest to its door first: the door tile itself unless
	// that is a slope, water or taken. On the building's own ground: a town stands on more than one level.
	TArray<FIntPoint> FindTilesAtDoor(const FVillageBuilding& InBuilding, const FTileGrid& InGrid)
	{
		const auto* Ground = InGrid.FindTile(InBuilding.NW);
		if (!Ground) return {};

		const auto Door = VillagePosts::GetDoorTile(InBuilding);
		const auto End = InBuilding.NW + InBuilding.Size;
		TArray<FIntPoint> Tiles;
		for (int32 Y = InBuilding.NW.Y - 1; Y <= End.Y; ++Y)
		{
			for (int32 X = InBuilding.NW.X - 1; X <= End.X; ++X)
			{
				const FIntPoint Tile(X, Y);
				if (!InBuilding.Contains(Tile) && IsStandable(InGrid, Tile, Ground->Height)) Tiles.Add(Tile);
			}
		}
		Tiles.StableSort([&Door](const FIntPoint& InOne, const FIntPoint& InOther) { return (InOne - Door).SizeSquared() < (InOther - Door).SizeSquared(); });
		return Tiles;
	}

	// How many rings of seats there are around the well.
	int32 GetSeatRings(const FVillagePlan& InPlan)
	{
		return InPlan.IsTown() ? 3 : 2;
	}

	int32 GetApart(const FIntPoint& InOne, const FIntPoint& InOther)
	{
		return FMath::Max(FMath::Abs(InOne.X - InOther.X), FMath::Abs(InOne.Y - InOther.Y));
	}

	// Beside a building, a corner included.
	bool IsBeside(const FVillageBuilding& InBuilding, const FIntPoint& InTile)
	{
		const auto End = InBuilding.NW + InBuilding.Size;
		return InTile.X >= InBuilding.NW.X - 1 && InTile.Y >= InBuilding.NW.Y - 1 && InTile.X <= End.X && InTile.Y <= End.Y;
	}

	// Somebody can stand there for the building next to it, but as well for another one or on a seat around the well.
	bool IsShared(const FVillageBuilding& InBuilding, const FIntPoint& InTile, const FVillagePlan& InPlan)
	{
		return GetApart(InTile, InPlan.Centre) <= GetSeatRings(InPlan)
			|| InPlan.Buildings.ContainsByPredicate([&InBuilding, &InTile](const FVillageBuilding& InOther) { return &InOther != &InBuilding && IsBeside(InOther, InTile); });
	}

	// One of those who work or wait before a building, 0 for whoever is there first. The others only take tiles that
	// nobody else can be on. Unset when there is no room.
	TOptional<FVillagerPost> GetDoorPost(const FVillageBuilding& InBuilding, int32 InPlace, const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		const auto Tiles = FindTilesAtDoor(InBuilding, InGrid);
		int32 Place = 0;
		for (int32 Index = 0; Index < Tiles.Num(); ++Index)
		{
			if (Index > 0 && IsShared(InBuilding, Tiles[Index], InPlan)) continue;
			if (Place++ == InPlace) return FVillagerPost{ false, Tiles[Index] };
		}
		return {};
	}

	// In front of their workplace, or of their house without one. Or at home when nobody can stand there.
	FVillagerPost GetWorkPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		TOptional<FVillagerPost> Post;
		if (const auto* Workplace = FindWorkplace(InVillager, InPlan))
		{
			Post = GetDoorPost(*Workplace, VillageJobs::Get(InVillager).Place, InPlan, InGrid);
		}
		else if (const auto* House = InVillager < VillageSchedule::ShopkeeperCount ? nullptr : FindHouse(InVillager, InPlan))
		{
			// In a town with fewer houses than people, those who share one do not work on the same tile.
			const int32 Place = InVillager < VillageSchedule::VillagerCount ? 0 : InVillager / GetHouses(InPlan).Num();
			Post = GetDoorPost(*House, Place, InPlan, InGrid);
		}
		return Post ? *Post : GetHomePost(InVillager, InPlan);
	}

	// Before the counter of whoever they visit, behind those who work there.
	TOptional<FVillagerPost> GetVisitPost(const FVillagerOuting& InOuting, const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		const auto* Workplace = FindWorkplace(InOuting.With, InPlan);
		if (!Workplace) return {};
		return GetDoorPost(*Workplace, VillageJobs::CountWorkers(InOuting.With) + InOuting.Slot, InPlan, InGrid);
	}

	// The free tiles of a ring around the well, along its four sides with a corner at the start of each. In a town the
	// last ring reaches the stalls, and nobody sits before those.
	TArray<FIntPoint> FindSeats(int32 InRing, const FVillagePlan& InPlan, const FTileGrid& InGrid, uint8 InCentreHeight)
	{
		constexpr int32 FirstTownRing = 3;
		TArray<FIntPoint> Tiles;
		for (int32 Step = 0; Step < InRing * 8; ++Step)
		{
			const int32 Along = Step % (InRing * 2) - InRing;
			const FIntPoint Sides[] = { FIntPoint(Along, -InRing), FIntPoint(InRing, Along), FIntPoint(-Along, InRing), FIntPoint(-InRing, -Along) };
			const auto Tile = InPlan.Centre + Sides[Step / (InRing * 2)];
			if (!IsStandable(InGrid, Tile, InCentreHeight)) continue;
			if (InRing >= FirstTownRing && InPlan.Buildings.ContainsByPredicate([&Tile](const FVillageBuilding& InBuilding) { return IsBeside(InBuilding, Tile); })) continue;
			Tiles.Add(Tile);
		}
		return Tiles;
	}

	// Each villager has their own free tile around the well. With too few of them, they stay home.
	FVillagerPost GetSquarePost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, uint8 InCentreHeight)
	{
		int32 Slot = 0;
		for (const auto& Offset : SquareOrder)
		{
			const auto Tile = InPlan.Centre + Offset;
			if (!IsStandable(InGrid, Tile, InCentreHeight)) continue;
			if (Slot == InVillager) return { false, Tile };
			++Slot;
		}
		for (int32 Ring = 2; InPlan.IsTown() && Ring <= GetSeatRings(InPlan); ++Ring)
		{
			const auto Tiles = FindSeats(Ring, InPlan, InGrid, InCentreHeight);
			if (Tiles.IsValidIndex(InVillager - Slot)) return { false, Tiles[InVillager - Slot] };
			Slot += Tiles.Num();
		}
		return GetHomePost(InVillager, InPlan);
	}

	// Seats go round the well in rings, so that neighbours in the list are neighbours on the square.
	FVillagerPost GetSeatPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, const FVillageDay& InDay, uint8 InCentreHeight)
	{
		const int32 Seat = InDay.GetSeat(InVillager);
		int32 First = 0;
		for (int32 Ring = 1; Ring <= GetSeatRings(InPlan) && Seat != INDEX_NONE; ++Ring)
		{
			const auto Tiles = FindSeats(Ring, InPlan, InGrid, InCentreHeight);
			if (Seat - First < Tiles.Num()) return { false, Tiles[(Seat - First + InDay.Turn) % Tiles.Num()] };
			First += Tiles.Num();
		}
		return GetHomePost(InVillager, InPlan);
	}

	// Near the host's door and close enough to talk, each pair with two tiles of its own. Unset when there is no room.
	TOptional<FVillagerPost> GetFriendPost(int32 InVillager, const FVillagerOuting& InOuting, const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		const auto* House = FindHouse(InOuting.bHost ? InVillager : InOuting.With, InPlan);
		if (!House) return {};

		auto Tiles = FindTilesAtDoor(*House, InGrid);
		const auto Door = VillagePosts::GetDoorTile(*House);
		// Another pair can be at the house next to this one, or around the well.
		Tiles.RemoveAll([&InPlan, House, &Door](const FIntPoint& InTile) { return InTile == Door || IsShared(*House, InTile, InPlan); });
		// Where every house has one owner, no two pairs meet at the same one.
		const int32 PairHere = GetHouses(InPlan).Num() >= VillagePosts::GetVillagerCount(InPlan) ? 0 : InOuting.Slot;
		constexpr int32 TalkTiles = 2;
		for (int32 Pair = 0; !Tiles.IsEmpty(); ++Pair)
		{
			const auto Host = Tiles[0];
			Tiles.RemoveAt(0);
			const int32 Guest = Tiles.IndexOfByPredicate([&Host](const FIntPoint& InTile) { return GetApart(Host, InTile) <= TalkTiles; });
			if (Guest == INDEX_NONE) return {};
			if (Pair == PairHere) return FVillagerPost{ false, InOuting.bHost ? Host : Tiles[Guest] };
			Tiles.RemoveAt(Guest);
		}
		return {};
	}

	// A spot nobody else has. Unset when there are too few, or something was built there.
	TOptional<FVillagerPost> GetSpotPost(TConstArrayView<FVillageSpot> InSpots, int32 InSlot, int32 InTurn, const FTileGrid& InGrid)
	{
		if (InSlot >= InSpots.Num()) return {};
		const auto& Tile = InSpots[(InSlot + InTurn) % InSpots.Num()].Tile;
		return VillageWalk::IsFree(InGrid, Tile) ? FVillagerPost{ false, Tile } : TOptional<FVillagerPost>();
	}
}

namespace VillagePosts
{
	int32 GetVillagerCount(const FVillagePlan& InPlan)
	{
		return InPlan.IsTown() ? VillageSchedule::TownsfolkCount : VillageSchedule::VillagerCount;
	}

	FIntPoint GetDoorTile(const FVillageBuilding& InBuilding)
	{
		const auto& NW = InBuilding.NW;
		const auto& Size = InBuilding.Size;
		// The store's door is right of its middle, as seen by who stands before it: this much of its width.
		constexpr double StoreDoor = 0.14;
		const auto Aside = InBuilding.Kind == EVillageBuildingKind::GeneralStore ? StoreDoor : 0.0;
		const auto Along = [Aside](int32 InSize, double InSide) { return FMath::FloorToInt32(InSize * (0.5 + Aside * InSide)); };
		switch (InBuilding.Facing)
		{
			case ETileDirection::North: return FIntPoint(NW.X + Along(Size.X, -1.0), NW.Y - 1);
			case ETileDirection::South: return FIntPoint(NW.X + Along(Size.X, 1.0), NW.Y + Size.Y);
			case ETileDirection::West:  return FIntPoint(NW.X - 1, NW.Y + Along(Size.Y, 1.0));
			default:                    return FIntPoint(NW.X + Size.X, NW.Y + Along(Size.Y, -1.0));
		}
	}

	FVillagerPost GetPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours)
	{
		using namespace VillagePostsPrivate;
		const auto* Centre = InGrid.FindTile(InPlan.Centre);
		const uint8 CentreHeight = Centre ? Centre->Height : 0;

		switch (VillageSchedule::GetPlace(InVillager, InDay, InClockHour, bRaining, InHours))
		{
			case VillageSchedule::EVillagerLocation::Work:   return GetWorkPost(InVillager, InPlan, InGrid);
			case VillageSchedule::EVillagerLocation::Square: return GetSquarePost(InVillager, InPlan, InGrid, CentreHeight);
			default:                                         return GetHomePost(InVillager, InPlan);
		}
	}

	TArray<FVillagerPost> GetPosts(const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours)
	{
		TArray<FVillagerPost> Posts;
		const int32 Count = GetVillagerCount(InPlan);
		Posts.Reserve(Count);
		for (int32 Villager = 0; Villager < Count; ++Villager)
		{
			Posts.Add(GetPost(Villager, InPlan, InGrid, InDay, InClockHour, bRaining, InHours));
		}
		return Posts;
	}

	TSet<FIntPoint> GetHousesInUse(const FVillagePlan& InPlan, TConstArrayView<FVillagerPost> InPosts)
	{
		TSet<FIntPoint> Houses;
		for (const auto& Building : InPlan.Buildings)
		{
			if (Building.Kind != EVillageBuildingKind::House) continue;
			if (InPosts.Contains(FVillagerPost{ true, GetDoorTile(Building) })) Houses.Add(Building.NW);
		}
		return Houses;
	}

	FVillageSpots FindSpots(const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		using namespace VillagePostsPrivate;
		FVillageSpots Spots;
		const auto* Centre = InGrid.FindTile(InPlan.Centre);
		if (!Centre) return Spots;

		// How many steps every tile is from the well, over ground that can be walked. The well itself is taken.
		TMap<FIntPoint, int32> Steps;
		TArray<FIntPoint> Queue = { InPlan.Centre };
		Steps.Add(InPlan.Centre, 0);
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const auto Tile = Queue[Head];
			const int32 Walked = Steps[Tile];
			if (Walked >= MaxSpotSteps) continue;
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto Next = Tile + Offset;
				if (Steps.Contains(Next) || !VillageWalk::IsFree(InGrid, Next) || !TileReachability::CanStep(InGrid.GetTile(Tile), InGrid.GetTile(Next), Offset)) continue;
				Steps.Add(Next, Walked + 1);
				Queue.Add(Next);
			}
		}

		// The nearest first, well apart from each other.
		constexpr int32 MaxSpots = 12;
		constexpr int32 WaterGap = 2;
		constexpr int32 StrollGap = 6;
		constexpr int32 MinStrollSteps = 7;
		const auto AddSpot = [](TArray<FVillageSpot>& InOutSpots, const FIntPoint& InTile, const FIntPoint& InLook, int32 InGap)
		{
			const auto bNear = InOutSpots.ContainsByPredicate([&InTile, InGap](const FVillageSpot& InSpot)
			{
				return (InSpot.Tile - InTile).SizeSquared() < InGap * InGap;
			});
			if (InOutSpots.Num() < MaxSpots && !bNear) InOutSpots.Add({ InTile, InLook });
		};
		const TSet<FIntPoint> Gardens(InPlan.Gardens);
		for (const auto& Tile : Queue)
		{
			if (Tile == InPlan.Centre || InGrid.GetTile(Tile).IsSlope() || InGrid.GetTile(Tile).Type == ETileType::Farmland) continue;
			// Nor in somebody's garden.
			if (Gardens.Contains(Tile)) continue;
			// Not where others work, meet a friend or sit around the well.
			if (GetApart(Tile, InPlan.Centre) <= GetSeatRings(InPlan) || InPlan.Buildings.ContainsByPredicate([&Tile](const FVillageBuilding& InBuilding) { return IsBeside(InBuilding, Tile); })) continue;

			auto bByWater = false;
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				const auto* Next = InGrid.FindTile(Tile + Offset);
				if (!Next || Next->Type != ETileType::Water) continue;
				AddSpot(Spots.Water, Tile, Offset, WaterGap);
				bByWater = true;
				break;
			}
			// One tile is never in both lists: two would stand on it.
			if (bByWater) continue;
			const auto Out = Tile - InPlan.Centre;
			if (Steps[Tile] >= MinStrollSteps && InGrid.GetTile(Tile).Type != ETileType::Road) AddSpot(Spots.Stroll, Tile, Out, StrollGap);
		}

		for (int32 Villager = 0; Villager < GetVillagerCount(InPlan); ++Villager) Spots.bFarFromSquare.Add(!Steps.Contains(GetWorkPost(Villager, InPlan, InGrid).Tile));
		return Spots;
	}

	FVillagerPost GetPlannedPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, const FVillageDay& InDay,
		const FVillageSpots& InSpots, float InClockHour, bool bRaining, const FShopHours& InHours)
	{
		using namespace VillagePostsPrivate;
		const auto* Centre = InGrid.FindTile(InPlan.Centre);
		const uint8 CentreHeight = Centre ? Centre->Height : 0;
		const auto Place = VillageSchedule::GetPlace(InVillager, InDay.Day, InClockHour, bRaining, InHours);
		const auto* Outing = bRaining || Birthdays::IsBirthday(InVillager, InDay.Day) ? nullptr : InDay.Find(InVillager, InClockHour);

		if (Outing)
		{
			TOptional<FVillagerPost> Post;
			switch (Outing->Activity)
			{
				case EVillageActivity::Home:   return GetHomePost(InVillager, InPlan);
				case EVillageActivity::Work:   return GetWorkPost(InVillager, InPlan, InGrid);
				case EVillageActivity::Friend: Post = GetFriendPost(InVillager, *Outing, InPlan, InGrid); break;
				case EVillageActivity::Visit:  Post = GetVisitPost(*Outing, InPlan, InGrid); break;
				case EVillageActivity::Water:  Post = GetSpotPost(InSpots.Water, Outing->Slot, InDay.Turn, InGrid); break;
				case EVillageActivity::Stroll:
				{
					const int32 Step = FMath::FloorToInt32((InClockHour - Outing->From) / VillageDays::StrollStepHours);
					Post = GetSpotPost(InSpots.Stroll, Outing->Slot, InDay.Turn + Step, InGrid);
					break;
				}
				default: break;
			}
			if (Post) return *Post;
		}

		// Without a way over in time, lunch is at the shop.
		const auto bLunch = InClockHour >= VillageSchedule::LunchStart && InClockHour < VillageSchedule::LunchEnd && ShopHours::IsOpen(InDay.Day, InClockHour, InHours);
		const auto bStays = bLunch && InSpots.bFarFromSquare.IsValidIndex(InVillager) && InSpots.bFarFromSquare[InVillager];
		if (Place == VillageSchedule::EVillagerLocation::Square && !bStays) return GetSeatPost(InVillager, InPlan, InGrid, InDay, CentreHeight);
		if (Place == VillageSchedule::EVillagerLocation::Home) return GetHomePost(InVillager, InPlan);
		return GetWorkPost(InVillager, InPlan, InGrid);
	}
}
