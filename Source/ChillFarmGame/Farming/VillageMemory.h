#pragma once

#include "CoreMinimal.h"

#include "FarmInventory.h"
#include "VillagePeople.h"

#include "VillageMemory.generated.h"


// What the farmer did that villagers remember and talk about. Saved by name.
UENUM()
enum class EVillageDeed : uint8
{
	GoodGift,     // liked or loved
	BadGift,      // disliked
	BirthdayGift, // on the day itself, unless disliked
	Order,
	Donation,     // about nobody: the whole village sees it
	Prize,        // the same
};

USTRUCT()
struct FVillageDeed
{
	GENERATED_BODY()

	UPROPERTY()
	EVillageDeed Kind = EVillageDeed::GoodGift;

	// Whom it was done for, INDEX_NONE for the whole village.
	UPROPERTY()
	int32 About = INDEX_NONE;

	UPROPERTY()
	int32 Day = 0;

	// The first of its kind for this villager. It is never forgotten.
	UPROPERTY()
	bool bFirst = false;

	// What was given or brought: the crop, or the item type of goods. Empty for money.
	UPROPERTY()
	EItemKind ThingKind = EItemKind::Goods;

	UPROPERTY()
	FSoftObjectPath Thing;
};

// How a villager knows of a deed.
enum class EVillagerNews : uint8
{
	Own,     // it was done for them, some days ago
	LongAgo, // the same, but it was the first and more than a season ago
	Told,    // somebody told them, or the whole village knows
	Relayed, // told, and not by the one it was done for
};

struct CHILLFARMGAME_API FVillagerMemory
{
	FVillageDeed Deed;
	EVillagerNews News = EVillagerNews::Own;
	// Who told them. INDEX_NONE for their own memories and for what everybody knows.
	int32 Teller = INDEX_NONE;
	// The name of the thing, for the text. Whoever can load it fills it in.
	FText Thing;
};

// What villagers remember, and how it goes round. Pure rules: only the deeds are saved, and who has heard of them
// follows from the people and the days gone by.
namespace VillageMemory
{
	// Forgotten after this, apart from first deeds.
	inline constexpr int32 RememberDays = 28;
	// What was done for others is news for so long.
	inline constexpr int32 GossipDays = 14;
	// Until then a gift is not a memory yet (EVillagerEvent::GiftLately).
	inline constexpr int32 OwnMemoryDays = 2;

	// Adds a deed and drops the forgotten ones. The same kind for the same villager counts once a day.
	CHILLFARMGAME_API void Record(TArray<FVillageDeed>& InOutDeeds, EVillageDeed InKind, int32 InAbout, int32 InDay, const FItemKey& InThing = {});

	// How many days news takes from one villager to another. Friends talk soon, rivals hardly; gossips are quick, the shy slow.
	CHILLFARMGAME_API int32 GetDelay(const FVillageCast& InCast, int32 InTeller, int32 InListener);

	// What a villager knows on a day, the newest first.
	CHILLFARMGAME_API TArray<FVillagerMemory> GetMemories(TConstArrayView<FVillageDeed> InDeeds, const FVillageCast& InCast, int32 InVillager, int32 InDay);
}
