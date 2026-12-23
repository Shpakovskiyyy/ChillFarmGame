#include "VillagerPosts.h"

#include "TileReachability.h"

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

	// A tile someone can stand on: walkable, flat, at the centre tile's height and free.
	bool IsStandable(const FTileGrid& InGrid, const FIntPoint& InTile, uint8 InCentreHeight)
	{
		const auto* Tile = InGrid.FindTile(InTile);
		return Tile && TileReachability::IsWalkable(*Tile) && !Tile->IsSlope()
			&& Tile->Height == InCentreHeight && !Tile->HasFlag(ETileFlags::Occupied);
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

	// The tile around a building that is nearest to its door and can be stood on: the door tile itself
	// unless that is a slope, water or taken.
	TOptional<FIntPoint> FindTileAtDoor(const FVillageBuilding& InBuilding, const FTileGrid& InGrid, uint8 InCentreHeight)
	{
		const auto Door = VillagePosts::GetDoorTile(InBuilding);
		const auto End = InBuilding.NW + InBuilding.Size;
		TOptional<FIntPoint> Best;
		int32 BestDistance = MAX_int32;
		for (int32 Y = InBuilding.NW.Y - 1; Y <= End.Y; ++Y)
		{
			for (int32 X = InBuilding.NW.X - 1; X <= End.X; ++X)
			{
				const FIntPoint Tile(X, Y);
				const auto bInside = X >= InBuilding.NW.X && Y >= InBuilding.NW.Y && X < End.X && Y < End.Y;
				const int32 Distance = (Tile - Door).SizeSquared();
				if (bInside || Distance >= BestDistance || !IsStandable(InGrid, Tile, InCentreHeight)) continue;

				Best = Tile;
				BestDistance = Distance;
			}
		}
		return Best;
	}

	// In front of their shop, or of their house without one. Or at home when nobody can stand there.
	FVillagerPost GetWorkPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, uint8 InCentreHeight)
	{
		const auto bShopkeeper = InVillager < VillageSchedule::ShopkeeperCount;
		const auto* Workplace = bShopkeeper ? FindWorkplace(InVillager, InPlan) : FindHouse(InVillager, InPlan);
		if (!Workplace) return GetHomePost(InVillager, InPlan);

		const auto Tile = FindTileAtDoor(*Workplace, InGrid, InCentreHeight);
		return Tile ? FVillagerPost{ false, *Tile } : GetHomePost(InVillager, InPlan);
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
}

namespace VillagePosts
{
	FIntPoint GetDoorTile(const FVillageBuilding& InBuilding)
	{
		const auto& NW = InBuilding.NW;
		const auto& Size = InBuilding.Size;
		switch (InBuilding.Facing)
		{
			case ETileDirection::North: return FIntPoint(NW.X + Size.X / 2, NW.Y - 1);
			case ETileDirection::South: return FIntPoint(NW.X + Size.X / 2, NW.Y + Size.Y);
			case ETileDirection::West:  return FIntPoint(NW.X - 1, NW.Y + Size.Y / 2);
			default:                    return FIntPoint(NW.X + Size.X, NW.Y + Size.Y / 2);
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
			case VillageSchedule::EVillagerLocation::Work:   return GetWorkPost(InVillager, InPlan, InGrid, CentreHeight);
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
}
