#pragma once

#include "CoreMinimal.h"

#include "VillageSchedule.h"

// New values go at the end: the people of a world follow from their order.
enum class EVillagerTrait : uint8
{
	Shy,
	Gossip,
	Grumpy,
	Cheerful,
	Proud,
	Superstitious,
	Count,
};

// What they did before they came to the village.
enum class EVillagerPast : uint8
{
	Sailor,
	Miner,
	Performer,
	Clockmaker,
	Shepherd,
	Cook,
	Count,
};

enum class EVillagerWant : uint8
{
	WinFair,
	SeeSea,
	WriteBook,
	PlantOrchard,
	LearnFiddle,
	Count,
};

enum class EVillagerSecret : uint8
{
	OwesMoney,
	WritesPoems,
	FearsDark,
	CannotSwim,
	BuriedBox,
	Count,
};

// What two villagers are to each other. The same from both sides.
enum class EVillagerTie : uint8
{
	OldFriends,
	Rivals,
	Cousins,
	// Last: the usual one, when nothing more is to be said (VillagePeople::Make).
	Neighbours,
	Count,
};

struct CHILLFARMGAME_API FVillagerPerson
{
	static inline constexpr int32 TraitCount = 2;

	FText Name;
	int32 Age = 0;
	EVillagerTrait Traits[TraitCount] = { EVillagerTrait::Shy, EVillagerTrait::Proud };
	EVillagerPast Past = EVillagerPast::Sailor;
	EVillagerWant Want = EVillagerWant::WinFair;
	EVillagerSecret Secret = EVillagerSecret::OwesMoney;

	bool Has(EVillagerTrait InTrait) const { return Traits[0] == InTrait || Traits[1] == InTrait; }
};

// Everyone in a village, and what they are to each other.
struct CHILLFARMGAME_API FVillageCast
{
	// In villager order: the jobs are the same in every world (VillageSchedule).
	TArray<FVillagerPerson> People;
	// One for each pair (GetTie).
	TArray<EVillagerTie> Ties;

	EVillagerTie GetTie(int32 InVillager, int32 InOther) const;
	void SetTie(int32 InVillager, int32 InOther, EVillagerTie InTie);
};

// Who lives in the village or town near the farm. A pure rule over the world seed, so nobody is saved.
namespace VillagePeople
{
	inline constexpr int32 YoungestAge = 24;
	inline constexpr int32 OldestAge = 68;

	// InCount is VillagerCount or TownsfolkCount of VillageSchedule. The first six are the same people in both.
	//
	// No two share a name. Pasts, wants and secrets are shared only once all are given out. Among three or more there
	// are always two rivals and two old friends.
	CHILLFARMGAME_API FVillageCast Make(int32 InSeed, int32 InCount = VillageSchedule::VillagerCount);

	// For the panel above the wheel.
	CHILLFARMGAME_API FText DescribeTraits(const FVillagerPerson& InPerson);
	CHILLFARMGAME_API FText DescribePast(const FVillagerPerson& InPerson);
}
