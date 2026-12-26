#pragma once

#include "CoreMinimal.h"
#include "Friendship.h"
#include "Gifts.h"
#include "VillageSchedule.h"
#include "VillageFriends.generated.h"

// Tunables for the village friendships. The villagers are numbered as in VillageSchedule, the people of a town included.
namespace VillageFriends
{
	inline constexpr int32 VillagerCount = VillageSchedule::TownsfolkCount;
	// The most friendship one villager can hold: all hearts full.
	inline constexpr int32 MaxPoints = Friendship::PointsPerHeart * Friendship::MaxHearts;
	// A villager drifts when its last contact is this many days or more ago.
	inline constexpr int32 DriftAfterDays = 14;
	// Points lost per night once a villager drifts.
	inline constexpr int32 DriftPointsPerNight = 2;
}

// What one contact did: whether it applied, and the villager's whole hearts before and after.
// Out-of-range villagers and same-day repeats apply nothing.
struct FFriendEvent
{
	bool bApplied = false;
	int32 HeartsBefore = 0;
	int32 HeartsAfter = 0;
};

// The villagers' friendships: talks and gifts once a day per villager, and a slow drift when a
// villager is ignored. Plain state, no world.
class CHILLFARMGAME_API FVillageFriends
{
public:
	// A fresh object is all zeros.
	FVillageFriends() { States.SetNumZeroed(VillageFriends::VillagerCount); }

	// Talks once a day per villager (Friendship::Talk's own check), points clamped to 0..MaxPoints.
	FFriendEvent Talk(int32 InVillager, int32 InDay);

	// Gifts once a day per villager (the same LastGiftDay check); points are
	// Gifts::GetPoints(taste, Birthdays::IsBirthday(villager, day)), clamped to 0..MaxPoints.
	FFriendEvent Gift(int32 InVillager, EGiftTaste InTaste, int32 InDay);

	// One night: a villager whose last contact is DriftAfterDays or more days ago loses
	// DriftPointsPerNight points, never below the hearts they had before the night.
	// A villager never contacted does not drift.
	void Night(int32 InDay);

	// The sum of all villagers' whole hearts.
	int32 TotalHearts() const;

	// The villager with the most points; ties go to the lower index, and -1 when every villager
	// has 0 points.
	int32 Favourite() const;

	// Read-only view of one villager's state, for tests and debug.
	const FFriendState& GetState(int32 InVillager) const;

	// Replaces all states. Extra entries are ignored; missing ones become the default.
	void SetStates(const TArray<FFriendState>& InStates);

private:
	bool IsValidVillager(int32 InVillager) const;

	TArray<FFriendState> States;   // exactly VillageFriends::VillagerCount entries
};

// One villager's saved friendship. FFriendState is not reflected, so the entry stores its fields
// as plain ints; the Villager index lets an older save with fewer entries still load.
USTRUCT()
struct FVillageFriendSaveEntry
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Villager = 0;

	UPROPERTY()
	int32 Points = 0;

	UPROPERTY()
	int32 LastTalkDay = 0;

	UPROPERTY()
	int32 LastGiftDay = 0;
};

// The six friendships for saving. Part of FVillageLife, which the farm save holds.
USTRUCT()
struct FVillageFriendsSave
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVillageFriendSaveEntry> Entries;

	// Writes the six entries, in index order.
	void Save(const FVillageFriends& InFriends);

	// Replaces all six states with the entries, placed by their Villager index. Entries outside
	// 0..5 are ignored; indices with no entry load as the default.
	void Load(FVillageFriends& OutFriends) const;
};
