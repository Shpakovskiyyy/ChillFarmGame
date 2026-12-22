#pragma once

#include "CoreMinimal.h"
#include "ShopHours.h"
#include "TileGrid.h"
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

// Which tile each villager stands on for a day and clock hour: a pure rule over the tile grid and
// one FVillagePlan. It reads the grid and changes nothing; AVillage puts the villagers there.
namespace VillagePosts
{
	// How many villagers there are: 0 Keeper, 1 SeedSeller, 2 Blacksmith, as in VillageSchedule.
	inline constexpr int32 VillagerCount = VillageSchedule::VillagerCount;

	// The tile just outside the middle of the side of InBuilding that it faces.
	CHILLFARMGAME_API FIntPoint GetDoorTile(const FVillageBuilding& InBuilding);

	// Where one villager stands at InDay / InClockHour. InHours are the hours of the shop they work in.
	CHILLFARMGAME_API FVillagerPost GetPost(int32 InVillager, const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours = FShopHours());

	// All villagers, in villager order.
	CHILLFARMGAME_API TArray<FVillagerPost> GetPosts(const FVillagePlan& InPlan, const FTileGrid& InGrid,
		int32 InDay, float InClockHour, bool bRaining, const FShopHours& InHours = FShopHours());
}
