#include "VillagerPosts.h"

#include "TileReachability.h"

namespace VillagePostsPrivate
{
	// The eight tiles around the village centre, in the order villagers take them on the square.
	const FIntPoint SquareOrder[] = {
		FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1),
		FIntPoint(1, 1), FIntPoint(-1, 1), FIntPoint(-1, -1), FIntPoint(1, -1),
	};

	// The workplace of each villager, in villager order.
	constexpr EVillageBuildingKind WorkplaceKinds[] = {
		EVillageBuildingKind::GeneralStore,
		EVillageBuildingKind::SeedStall,
		EVillageBuildingKind::Smithy,
	};
	static_assert(UE_ARRAY_COUNT(WorkplaceKinds) == VillagePosts::VillagerCount);

	const FVillageBuilding* FindWorkplace(int32 InVillager, const FVillagePlan& InPlan)
	{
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

	// Indoors, at the door of their house. The houses are shared out in building order. Without houses it
	// is the workplace, and without that the middle of the village.
	FVillagerPost GetHomePost(int32 InVillager, const FVillagePlan& InPlan)
	{
		TArray<const FVillageBuilding*> Houses;
		for (const auto& Building : InPlan.Buildings) if (Building.Kind == EVillageBuildingKind::House) Houses.Add(&Building);

		const auto* Home = Houses.IsEmpty() ? FindWorkplace(InVillager, InPlan) : Houses[InVillager % Houses.Num()];
		return { true, Home ? VillagePosts::GetDoorTile(*Home) : InPlan.Centre };
	}

	// In front of their workplace, or at home when nobody can stand there.
	FVillagerPost GetWorkPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, uint8 InCentreHeight)
	{
		const auto* Workplace = FindWorkplace(InVillager, InPlan);
		if (!Workplace) return GetHomePost(InVillager, InPlan);

		const auto Door = VillagePosts::GetDoorTile(*Workplace);
		if (!IsStandable(InGrid, Door, InCentreHeight)) return GetHomePost(InVillager, InPlan);
		return { false, Door };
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
