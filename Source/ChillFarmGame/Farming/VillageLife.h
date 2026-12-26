#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "FarmInventory.h"
#include "Gifts.h"
#include "VillageFriends.h"
#include "VillageHappenings.h"
#include "VillageMemory.h"
#include "VillageSchedule.h"
#include "VillageStories.h"
#include "VillagerTalk.h"

#include "VillageLife.generated.h"


// Something a villager asks for on the noticeboard.
struct FVillageOrder
{
	// Its place on this week's board, which is also who asks.
	int32 Slot = 0;
	FItemKey Item;
	int32 Count = 0;
	int32 Reward = 0;
	// The last day it can be filled.
	int32 LastDay = 0;
};


// What was given to one of the seasons' collections so far (VillageCollections).
USTRUCT()
struct FVillageCollected
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Season = 0;

	// The crop's or item's id. Some crops are asked for in two seasons, so it takes both to name a part.
	UPROPERTY()
	FName Id;

	UPROPERTY()
	int32 Count = 0;
};


// What the farmer has done in the village they live near: friendships, orders filled, money given. Saved as it is.
//
// Only that village's people can be befriended, numbered as in VillageJobs.
// Everything else about the village follows from the seed and the day (VillageLife).
USTRUCT()
struct CHILLFARMGAME_API FVillageLife
{
	GENERATED_BODY()

	UPROPERTY()
	FVillageFriendsSave Friends;

	// What the villagers have said (VillagerTalk).
	UPROPERTY()
	TArray<FVillagerHeard> Heard;

	// What the farmer did and the villagers remember (VillageMemory).
	UPROPERTY()
	TArray<FVillageDeed> Deeds;

	// The stories so far, the one that is running last (VillageStories).
	UPROPERTY()
	TArray<FVillageStoryRecord> Stories;

	// The small scenes that are over, and what they left behind today (VillageHappenings).
	UPROPERTY()
	FVillageHappeningsSave Happenings;

	// For filled orders. Donations count on top (GetReputation).
	UPROPERTY()
	int32 OrderReputation = 0;

	UPROPERTY()
	int32 Donated = 0;

	// The week FilledSlots is about, one bit per slot.
	UPROPERTY()
	int32 FilledWeek = INDEX_NONE;

	UPROPERTY()
	int32 FilledSlots = 0;

	// The festival whose ticket was bought last.
	UPROPERTY()
	int32 TicketDay = 0;

	UPROPERTY()
	TArray<FVillageCollected> Collected;

	// The collections that are complete, one bit per season.
	UPROPERTY()
	int32 CollectionsDone = 0;

	// How many people live there. Not saved: it follows from the map (UVillageLifeSubsystem::SetResidents).
	int32 Residents = VillageSchedule::VillagerCount;

	FFriendState GetFriend(int32 InVillager) const;
	int32 GetHearts(int32 InVillager) const;
	bool HasTalked(int32 InVillager, int32 InDay) const;
	bool HasGiven(int32 InVillager, int32 InDay) const;

	// Each once a day per villager.
	FFriendEvent Talk(int32 InVillager, int32 InDay);
	FFriendEvent Gift(int32 InVillager, EGiftTaste InTaste, int32 InDay);
	// For what is neither a talk nor a gift. It uses up neither.
	void AddFriendPoints(int32 InVillager, int32 InPoints);

	int32 GetReputation() const;
	int32 GetRank() const;

	bool IsFilled(int32 InSlot, int32 InDay) const;
	// False when it was filled already.
	bool Fill(int32 InSlot, int32 InDay);

	int32 GetCollected(EFarmSeason InSeason, FName InId) const;
	void AddCollected(EFarmSeason InSeason, FName InId, int32 InCount);

	bool IsCollectionDone(EFarmSeason InSeason) const;
	// Everyone in the village likes the farmer better for it. It does not use up the day's gift.
	// False when it was done already.
	bool CompleteCollection(EFarmSeason InSeason);

	// The night that ends InDay: ignored friends drift away slowly.
	void RunNight(int32 InDay);
};


// What the village wants and offers on a day. Pure rules over the seed and the day.
namespace VillageLife
{
	inline constexpr int32 SeedSeller = 1;

	inline constexpr int32 DaysPerWeek = 7;
	inline constexpr int32 MaxOrders = 3;
	inline constexpr int32 OrderReputation = 20;

	// Reputation for each donation tier reached (CharityTier).
	inline constexpr int32 TierReputation = 50;
	inline constexpr int32 DonationSize = 100;

	// More than the draw pays back on average.
	inline constexpr int32 TicketPrice = 10;

	CHILLFARMGAME_API FText GetVillagerName(int32 InVillager);

	// How a villager takes a gift. Quality makes no difference.
	CHILLFARMGAME_API EGiftTaste GetTaste(int32 InVillager, const FItemKey& InItem);
	// Not seeds, and not things that stand on a tile.
	CHILLFARMGAME_API bool CanGive(const FItemKey& InItem);

	// This week's orders: one, and one more for every two village ranks. Only what can be grown in time or found
	// in this season. Weeks start with the season, so an order never outlives it.
	CHILLFARMGAME_API TArray<FVillageOrder> GetOrders(int32 InSeed, int32 InDay, int32 InRank);

	// How many of the ticket's four numbers were drawn on this festival. The same after a reload.
	CHILLFARMGAME_API int32 GetMatches(int32 InSeed, int32 InDay);

	// Letters and other news from the village for the morning. InResidents is how many live there.
	CHILLFARMGAME_API TArray<FText> GetNews(int32 InDay, int32 InResidents = VillageSchedule::VillagerCount);
}
