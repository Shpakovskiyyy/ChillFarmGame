#include "VillagerPosts.h"

#include "Birthdays.h"
#include "TileReachability.h"
#include "VillageWalk.h"

namespace VillagePostsPrivate
{
	// The eight tiles around the village centre, in the order villagers take them on the square.
	const FIntPoint SquareOrder[] = {
		FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1),
		FIntPoint(1, 1), FIntPoint(-1, 1), FIntPoint(-1, -1), FIntPoint(1, -1),
	};

	// The workplace of each shopkeeper, in villager order.
	constexpr EVillageBuildingKind WorkplaceKinds[] = {
		EVillageBuildingKind::GeneralStore,
		EVillageBuildingKind::SeedStall,
		EVillageBuildingKind::Smithy,
		EVillageBuildingKind::FeedStore,
	};
	static_assert(UE_ARRAY_COUNT(WorkplaceKinds) == VillageSchedule::ShopkeeperCount);

	// None for those without a shop.
	const FVillageBuilding* FindWorkplace(int32 InVillager, const FVillagePlan& InPlan)
	{
		if (InVillager >= VillageSchedule::ShopkeeperCount) return nullptr;

		const auto Kind = WorkplaceKinds[InVillager];
		return InPlan.Buildings.FindByPredicate([Kind](const FVillageBuilding& Building) { return Building.Kind == Kind; });
	}

	// A tile someone can stand on: walkable, flat, at a height and free.
	bool IsStandable(const FTileGrid& InGrid, const FIntPoint& InTile, uint8 InHeight)
	{
		const auto* Tile = InGrid.FindTile(InTile);
		return Tile && TileReachability::IsWalkable(*Tile) && !Tile->IsSlope()
			&& Tile->Height == InHeight && !Tile->HasFlag(ETileFlags::Occupied);
	}

	// The houses are shared out in building order. Null in a village without any.
	const FVillageBuilding* FindHouse(int32 InVillager, const FVillagePlan& InPlan)
	{
		TArray<const FVillageBuilding*> Houses;
		for (const auto& Building : InPlan.Buildings) if (Building.Kind == EVillageBuildingKind::House) Houses.Add(&Building);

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

	// In front of their shop, or of their house without one. Or at home when nobody can stand there.
	FVillagerPost GetWorkPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid)
	{
		const auto bShopkeeper = InVillager < VillageSchedule::ShopkeeperCount;
		const auto* Workplace = bShopkeeper ? FindWorkplace(InVillager, InPlan) : FindHouse(InVillager, InPlan);
		if (!Workplace) return GetHomePost(InVillager, InPlan);

		const auto Tiles = FindTilesAtDoor(*Workplace, InGrid);
		return Tiles.IsEmpty() ? GetHomePost(InVillager, InPlan) : FVillagerPost{ false, Tiles[0] };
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
		return GetHomePost(InVillager, InPlan);
	}

	// How many rings of seats there are around the well.
	constexpr int32 SeatRings = 2;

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

	// Seats go round the well in rings, so that neighbours in the list are neighbours on the square.
	FVillagerPost GetSeatPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, const FVillageDay& InDay, uint8 InCentreHeight)
	{
		const int32 Seat = InDay.GetSeat(InVillager);
		int32 First = 0;
		for (int32 Ring = 1; Ring <= SeatRings && Seat != INDEX_NONE; ++Ring)
		{
			// Along the four sides of the ring, a corner at the start of each.
			TArray<FIntPoint> Tiles;
			for (int32 Step = 0; Step < Ring * 8; ++Step)
			{
				const int32 Along = Step % (Ring * 2) - Ring;
				const FIntPoint Sides[] = { FIntPoint(Along, -Ring), FIntPoint(Ring, Along), FIntPoint(-Along, Ring), FIntPoint(-Ring, -Along) };
				const auto Tile = InPlan.Centre + Sides[Step / (Ring * 2)];
				if (IsStandable(InGrid, Tile, InCentreHeight)) Tiles.Add(Tile);
			}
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
		Tiles.RemoveAll([&InPlan, House, &Door](const FIntPoint& InTile)
		{
			const auto bElsewhere = InPlan.Buildings.ContainsByPredicate([House, &InTile](const FVillageBuilding& InBuilding) { return &InBuilding != House && IsBeside(InBuilding, InTile); });
			return InTile == Door || bElsewhere || GetApart(InTile, InPlan.Centre) <= SeatRings;
		});
		constexpr int32 TalkTiles = 2;
		for (int32 Pair = 0; !Tiles.IsEmpty(); ++Pair)
		{
			const auto Host = Tiles[0];
			Tiles.RemoveAt(0);
			const int32 Guest = Tiles.IndexOfByPredicate([&Host](const FIntPoint& InTile) { return GetApart(Host, InTile) <= TalkTiles; });
			if (Guest == INDEX_NONE) return {};
			if (Pair == InOuting.Slot) return FVillagerPost{ false, InOuting.bHost ? Host : Tiles[Guest] };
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
		Posts.Reserve(VillagerCount);
		for (int32 Villager = 0; Villager < VillagerCount; ++Villager)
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
			if (GetApart(Tile, InPlan.Centre) <= SeatRings || InPlan.Buildings.ContainsByPredicate([&Tile](const FVillageBuilding& InBuilding) { return IsBeside(InBuilding, Tile); })) continue;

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

		for (int32 Villager = 0; Villager < VillagerCount; ++Villager) Spots.bFarFromSquare.Add(!Steps.Contains(GetWorkPost(Villager, InPlan, InGrid).Tile));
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
