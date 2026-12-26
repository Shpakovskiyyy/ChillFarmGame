#include "VillageMemory.h"

#include "CropType.h"
#include "ItemType.h"

#include "Algo/StableSort.h"


namespace VillageMemoryPrivate
{
	// How news reaches a villager: after how many days, and from whom.
	struct FNewsWay
	{
		int32 Days = MAX_int32;
		int32 Teller = INDEX_NONE;
	};

	// The quickest way from the one who knows first, also through others.
	FNewsWay FindWay(const FVillageCast& InCast, int32 InSource, int32 InListener)
	{
		TArray<FNewsWay> Ways;
		Ways.SetNum(InCast.People.Num());
		Ways[InSource].Days = 0;

		// Each round lets the news go one villager further, until nobody hears it any sooner.
		auto bSooner = true;
		while (bSooner)
		{
			bSooner = false;
			for (int32 Teller = 0; Teller < Ways.Num(); ++Teller)
			{
				if (Ways[Teller].Days == MAX_int32) continue;
				for (int32 Listener = 0; Listener < Ways.Num(); ++Listener)
				{
					if (Listener == Teller) continue;
					const int32 Days = Ways[Teller].Days + VillageMemory::GetDelay(InCast, Teller, Listener);
					if (Days >= Ways[Listener].Days) continue;
					Ways[Listener] = { Days, Teller };
					bSooner = true;
				}
			}
		}
		return Ways[InListener];
	}
}


namespace VillageMemory
{
	void Record(TArray<FVillageDeed>& InOutDeeds, EVillageDeed InKind, int32 InAbout, int32 InDay, const FItemKey& InThing)
	{
		InOutDeeds.RemoveAll([InDay](const FVillageDeed& InDeed) { return !InDeed.bFirst && InDay - InDeed.Day > RememberDays; });

		auto bFirst = true;
		for (const auto& Deed : InOutDeeds)
		{
			if (Deed.Kind != InKind || Deed.About != InAbout) continue;
			if (Deed.Day == InDay) return;
			bFirst = false;
		}

		auto& Added = InOutDeeds.AddDefaulted_GetRef();
		Added.Kind = InKind;
		Added.About = InAbout;
		Added.Day = InDay;
		Added.bFirst = bFirst;
		if (!InThing.IsValid()) return;
		Added.ThingKind = InThing.Kind;
		Added.Thing = InThing.Item ? FSoftObjectPath(InThing.Item) : FSoftObjectPath(InThing.Crop);
	}

	int32 GetDelay(const FVillageCast& InCast, int32 InTeller, int32 InListener)
	{
		int32 Days = 1;
		switch (InCast.GetTie(InTeller, InListener))
		{
			case EVillagerTie::OldFriends:
			case EVillagerTie::Cousins: Days = 1; break;
			case EVillagerTie::Rivals:  Days = 4; break;
			default:                    Days = 2; break;
		}
		if (!InCast.People.IsValidIndex(InTeller)) return Days;
		if (InCast.People[InTeller].Has(EVillagerTrait::Gossip)) --Days;
		if (InCast.People[InTeller].Has(EVillagerTrait::Shy)) ++Days;
		return FMath::Max(1, Days);
	}

	TArray<FVillagerMemory> GetMemories(TConstArrayView<FVillageDeed> InDeeds, const FVillageCast& InCast, int32 InVillager, int32 InDay)
	{
		TArray<FVillagerMemory> Memories;
		if (!InCast.People.IsValidIndex(InVillager)) return Memories;

		for (const auto& Deed : InDeeds)
		{
			// Below zero after the clock was set back.
			const int32 DaysAgo = InDay - Deed.Day;
			if (DaysAgo < 0) continue;

			FVillagerMemory Memory;
			Memory.Deed = Deed;
			if (Deed.About == InVillager)
			{
				if (DaysAgo < OwnMemoryDays || (DaysAgo > RememberDays && !Deed.bFirst)) continue;
				Memory.News = DaysAgo > RememberDays ? EVillagerNews::LongAgo : EVillagerNews::Own;
			}
			else
			{
				if (DaysAgo > GossipDays) continue;
				Memory.News = EVillagerNews::Told;
				if (InCast.People.IsValidIndex(Deed.About))
				{
					const auto Way = VillageMemoryPrivate::FindWay(InCast, Deed.About, InVillager);
					if (DaysAgo < Way.Days) continue;
					Memory.Teller = Way.Teller;
					if (Way.Teller != Deed.About) Memory.News = EVillagerNews::Relayed;
				}
				// The whole village has heard of it by the next morning.
				else if (DaysAgo < 1)
				{
					continue;
				}
			}
			Memories.Add(MoveTemp(Memory));
		}
		Algo::StableSortBy(Memories, [](const FVillagerMemory& InMemory) { return -InMemory.Deed.Day; });
		return Memories;
	}
}
