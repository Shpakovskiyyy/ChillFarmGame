#pragma once

#include "CoreMinimal.h"
#include "ShopHours.h"
#include "TileGrid.h"
#include "VillageDays.h"
#include "VillagePlan.h"
#include "VillageSchedule.h"

// Where one villager stands: indoors or not, and on which tile. The tile is always a point,
// even indoors, and even the centre of a village with no buildings.
struct CHILLFARMGAME_API FVillagerPost
{
	bool bIndoors = true;
	FIntPoint Tile = FIntPoint::ZeroValue;

	bool operator==(const FVillagerPost& Other) const { return bIndoors == Other.bIndoors && Tile == Other.Tile; }
};

// A place outside a village worth going to, and which way to look there.
struct CHILLFARMGAME_API FVillageSpot
{
	FIntPoint Tile = FIntPoint::ZeroValue;
	FIntPoint Look = FIntPoint(0, 1);
};

// The places villagers go to in their free hours, found once per village.
struct CHILLFARMGAME_API FVillageSpots
{
	TArray<FVillageSpot> Water;
	TArray<FVillageSpot> Stroll;
	// In villager order: whose shop is too far from the square to come over for lunch.
	TArray<bool> bFarFromSquare;
};

// Which tile each villager stands on for a day and clock hour: a pure rule over the tile grid and
// one FVillagePlan. It reads the grid and changes nothing; AVillage puts the villagers there.
namespace VillagePosts
{
	// How many villagers there are, numbered as in VillageSchedule.
	inline constexpr int32 VillagerCount = VillageSchedule::VillagerCount;

	// The tile just outside the middle of the side of InBuilding that it faces.
	CHILLFARMGAME_API FIntPoint GetDoorTile(const FVillageBuilding& InBuilding);

	// Where one villager stands at InDay / InClockHour. InHours are the hours of the shop they work in.
	CHILLFARMGAME_API FVillagerPost GetPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours = FShopHours());

	// All villagers, in villager order.
	CHILLFARMGAME_API TArray<FVillagerPost> GetPosts(const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours = FShopHours());

	// The houses somebody is in, by their NW tile. InPosts is where the villagers are (AVillage::GetPosts).
	CHILLFARMGAME_API TSet<FIntPoint> GetHousesInUse(const FVillagePlan& InPlan, TConstArrayView<FVillagerPost> InPosts);

	// At most so many steps from the well, so that nobody spends a free hour on the way.
	inline constexpr int32 MaxSpotSteps = 26;
	CHILLFARMGAME_API FVillageSpots FindSpots(const FVillagePlan& InPlan, const FTileGrid& InGrid);

	// The same as GetPost, with the plans of the day for the free hours. In the rain and on their birthday villagers
	// drop them. A place that is missing or taken by a building since is swapped for the square.
	CHILLFARMGAME_API FVillagerPost GetPlannedPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid, const FVillageDay& InDay,
		const FVillageSpots& InSpots, float InClockHour, bool bRaining, const FShopHours& InHours = FShopHours());
}
