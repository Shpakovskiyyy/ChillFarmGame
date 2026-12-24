#pragma once

#include "CoreMinimal.h"

#include "VillagePeople.h"


// What a villager does with a free hour. The schedule (VillageSchedule) says when they are free.
enum class EVillageActivity : uint8
{
	Home,
	// Stays at the shop, or on the doorstep of whoever has none.
	Work,
	Square,
	// Out on the doorstep of one of the two, together.
	Friend,
	Water,
	// From one spot around the village to the next.
	Stroll,
};

struct CHILLFARMGAME_API FVillagerOuting
{
	float From = 0.f;
	float To = 0.f;
	EVillageActivity Activity = EVillageActivity::Square;
	// Friend: who else is there, and at whose house.
	int32 With = INDEX_NONE;
	bool bHost = false;
	// The number of the pair, or of the one by the water or on a stroll, so that no two take the same place.
	int32 Slot = 0;
};

// The plans of a whole village for one day.
struct CHILLFARMGAME_API FVillageDay
{
	int32 Day = INDEX_NONE;
	// In villager order, by the hour. Hours without an outing go by the schedule.
	TArray<TArray<FVillagerOuting>> Outings;
	// Who sits next to whom around the well: friends side by side, rivals apart.
	TArray<int32> Seats;
	// Where the ring around the well and the round of spots begin today.
	int32 Turn = 0;

	const FVillagerOuting* Find(int32 InVillager, float InClockHour) const;
	int32 GetSeat(int32 InVillager) const { return Seats.IndexOfByKey(InVillager); }
};

// How villagers spend their free hours. A pure rule over the people, the seed and the day, so nothing is saved.
//
// Shops keep their hours: a shopkeeper only plans lunch, the evening and the closed day. Rain and birthdays are not
// in the plan. They come first when it is carried out (VillagePosts::GetPlannedPost).
namespace VillageDays
{
	// A stroll goes on to the next spot after so many clock hours.
	inline constexpr float StrollStepHours = 1.f;

	CHILLFARMGAME_API FVillageDay Make(const FVillageCast& InCast, int32 InSeed, int32 InDay);

	// Friends and cousins, who seek each other's company.
	CHILLFARMGAME_API bool AreClose(const FVillageCast& InCast, int32 InVillager, int32 InOther);
}
