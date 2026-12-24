#pragma once

#include "CoreMinimal.h"

#include "Bundle.h"
#include "FarmCalendar.h"
#include "FarmInventory.h"

struct FVillageLife;


// One kind of thing a collection asks for.
struct FCollectionPart
{
	// Names it in the save.
	FName Id;
	FItemKey Item;
	int32 Count = 0;
};


// A set of a season's crops, fish and finds that the village gathers.
struct FVillageCollection
{
	EFarmSeason Season = EFarmSeason::Spring;
	FText Name;
	TArray<FCollectionPart> Parts;
	// Gold for the whole set, paid once it is complete.
	int32 Reward = 0;

	int32 GetTotal() const;
};


// The village's collections: one for each season, asked for in that season and completed once. What has been
// given is in FVillageLife and stays from year to year.
namespace VillageCollections
{
	// Friendship every villager of the village gains for a complete set: one heart.
	inline constexpr int32 FriendPoints = 50;

	// Everything in it can be grown or found in its season. Leaves out goods whose asset is missing.
	CHILLFARMGAME_API FVillageCollection Get(EFarmSeason InSeason);

	// What it needs and what was given, by index into the parts.
	CHILLFARMGAME_API FBundle MakeBundle(const FVillageCollection& InCollection, const FVillageLife& InLife);
}
