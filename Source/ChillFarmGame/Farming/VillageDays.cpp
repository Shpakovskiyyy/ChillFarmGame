#include "VillageDays.h"

#include "Birthdays.h"
#include "Festivals.h"
#include "VillageSchedule.h"

#include "Math/RandomStream.h"


namespace VillageDaysPrivate
{
	struct FFreeHours
	{
		float From;
		float To;
	};

	constexpr float DarkHour = 18.f;

	bool IsFree(int32 InVillager, int32 InDay, const FFreeHours& InHours)
	{
		constexpr float JustBefore = 0.01f;
		const auto Shop = VillageSchedule::GetShopHours();
		for (const auto Hour : { InHours.From, InHours.To - JustBefore })
		{
			if (VillageSchedule::GetPlace(InVillager, InDay, Hour, false, Shop) != VillageSchedule::EVillagerLocation::Square) return false;
		}
		return true;
	}

	// The free hours of the day, the same for the whole village: only then can two do something together.
	TArray<FFreeHours> GetFreeHours(int32 InDay, const FRandomStream& InStream)
	{
		using namespace VillageSchedule;
		const auto Shop = GetShopHours();
		if (ShopHours::GetWeekday(InDay) == Shop.ClosedWeekday)
		{
			const auto Length = (ClosedDaySquareEnd - ClosedDaySquareStart) / 3.f;
			return { { ClosedDaySquareStart, ClosedDaySquareStart + Length }, { ClosedDaySquareStart + Length, ClosedDaySquareEnd - Length }, { ClosedDaySquareEnd - Length, ClosedDaySquareEnd } };
		}

		TArray<FFreeHours> Hours = { { LunchStart, LunchEnd } };
		// The evening is one long outing or two shorter ones.
		constexpr float Breaks[] = { 0.f, 18.f, 18.5f };
		const auto Break = Breaks[InStream.RandHelper(UE_ARRAY_COUNT(Breaks))];
		if (Break > 0.f)
		{
			Hours.Add({ Shop.Close, Break });
			Hours.Add({ Break, HomeFromHour });
		}
		else
		{
			Hours.Add({ Shop.Close, HomeFromHour });
		}
		return Hours;
	}

	EVillageActivity Choose(const FVillagerPerson& InPerson, const FFreeHours& InHours, const FRandomStream& InStream)
	{
		const auto Is = [&InPerson](EVillagerTrait InTrait) { return InPerson.Has(InTrait); };
		if (InHours.From == VillageSchedule::LunchStart && InHours.To == VillageSchedule::LunchEnd)
		{
			// Too short to go far.
			const auto AloneChance = Is(EVillagerTrait::Shy) ? 0.6f : Is(EVillagerTrait::Grumpy) ? 0.4f : 0.15f;
			return InStream.FRand() < AloneChance ? EVillageActivity::Work : EVillageActivity::Square;
		}

		const auto bDark = InHours.From >= DarkHour && InPerson.Secret == EVillagerSecret::FearsDark;
		if (bDark) return EVillageActivity::Home;

		TPair<EVillageActivity, int32> Weights[] = {
			{ EVillageActivity::Square, 4 }, { EVillageActivity::Water, 2 }, { EVillageActivity::Stroll, 2 }, { EVillageActivity::Home, 1 },
		};
		auto& [Square, Water, Stroll, Home] = Weights;
		if (Is(EVillagerTrait::Shy)) { Square.Value -= 3; Water.Value += 2; Home.Value += 1; }
		if (Is(EVillagerTrait::Gossip)) Square.Value += 4;
		if (Is(EVillagerTrait::Cheerful)) { Square.Value += 2; Stroll.Value += 1; }
		if (Is(EVillagerTrait::Grumpy)) { Square.Value -= 1; Stroll.Value += 1; Home.Value += 2; }
		if (InPerson.Past == EVillagerPast::Shepherd) Stroll.Value += 2;
		if (InPerson.Past == EVillagerPast::Sailor) Water.Value += 2;
		if (InPerson.Want == EVillagerWant::SeeSea) Water.Value += 2;
		// They will not say why.
		if (InPerson.Secret == EVillagerSecret::CannotSwim) Water.Value = 0;

		int32 Total = 0;
		for (const auto& Weight : Weights) Total += FMath::Max(0, Weight.Value);
		int32 Draw = InStream.RandHelper(Total);
		for (const auto& Weight : Weights)
		{
			Draw -= FMath::Max(0, Weight.Value);
			if (Draw < 0) return Weight.Key;
		}
		return EVillageActivity::Square;
	}

	template <typename ValueType>
	void Shuffle(TArray<ValueType>& InOutValues, const FRandomStream& InStream)
	{
		for (int32 Index = InOutValues.Num() - 1; Index > 0; --Index) InOutValues.Swap(Index, InStream.RandHelper(Index + 1));
	}

	// Everyone in turn, each next to whoever of the rest they like best.
	TArray<int32> MakeSeats(const FVillageCast& InCast, TArray<int32> InOrder)
	{
		const auto GetLiking = [&InCast](int32 InOne, int32 InOther)
		{
			switch (InCast.GetTie(InOne, InOther))
			{
				case EVillagerTie::OldFriends: return 3;
				case EVillagerTie::Cousins:    return 2;
				case EVillagerTie::Rivals:     return 0;
				default:                       return 1;
			}
		};

		TArray<int32> Seats;
		while (!InOrder.IsEmpty())
		{
			int32 Best = 0;
			for (int32 Index = 1; Index < InOrder.Num() && !Seats.IsEmpty(); ++Index)
			{
				if (GetLiking(Seats.Last(), InOrder[Index]) > GetLiking(Seats.Last(), InOrder[Best])) Best = Index;
			}
			Seats.Add(InOrder[Best]);
			InOrder.RemoveAt(Best);
		}
		return Seats;
	}

	// Those without a shop can start late and stop early.
	void PlanWorkday(int32 InVillager, int32 InDay, const FRandomStream& InStream, TArray<FVillagerOuting>& InOutOutings)
	{
		constexpr float LateChance = 0.3f;
		constexpr float LateUntil = 10.5f;
		constexpr float OffChance = 0.4f;
		constexpr float OffFrom = 15.f;
		const auto bLate = InStream.FRand() < LateChance;
		const auto bOff = InStream.FRand() < OffChance;
		const auto Shop = VillageSchedule::GetShopHours();
		if (InVillager < VillageSchedule::ShopkeeperCount || !ShopHours::IsOpen(InDay, Shop.Open, Shop)) return;

		if (bLate) InOutOutings.Add({ .From = Shop.Open, .To = LateUntil, .Activity = EVillageActivity::Home });
		if (bOff) InOutOutings.Add({ .From = OffFrom, .To = Shop.Close, .Activity = EVillageActivity::Stroll });
	}
}


const FVillagerOuting* FVillageDay::Find(int32 InVillager, float InClockHour) const
{
	if (!Outings.IsValidIndex(InVillager)) return nullptr;
	return Outings[InVillager].FindByPredicate([InClockHour](const FVillagerOuting& InOuting) { return InClockHour >= InOuting.From && InClockHour < InOuting.To; });
}

bool VillageDays::AreClose(const FVillageCast& InCast, int32 InVillager, int32 InOther)
{
	const auto Tie = InCast.GetTie(InVillager, InOther);
	return Tie == EVillagerTie::OldFriends || Tie == EVillagerTie::Cousins;
}

FVillageDay VillageDays::Make(const FVillageCast& InCast, int32 InSeed, int32 InDay)
{
	using namespace VillageDaysPrivate;
	constexpr int32 DaysSalt = 0xDA15;
	const FRandomStream Stream(static_cast<int32>(HashCombine(HashCombine(GetTypeHash(InSeed), GetTypeHash(DaysSalt)), GetTypeHash(InDay))));

	FVillageDay Day;
	Day.Day = InDay;
	Day.Turn = Stream.RandHelper(MAX_uint8);
	Day.Outings.SetNum(InCast.People.Num());
	TArray<int32> Everyone;
	auto bParty = !Festivals::GetName(InDay).IsEmpty();
	for (int32 Villager = 0; Villager < InCast.People.Num(); ++Villager)
	{
		Everyone.Add(Villager);
		bParty |= Birthdays::IsBirthday(Villager, InDay);
		if (!Birthdays::IsBirthday(Villager, InDay)) PlanWorkday(Villager, InDay, Stream, Day.Outings[Villager]);
	}
	Shuffle(Everyone, Stream);
	Day.Seats = MakeSeats(InCast, Everyone);

	for (const auto& Hours : GetFreeHours(InDay, Stream))
	{
		// On a festival or a birthday everybody is on the square in the evening.
		if (bParty && Hours.To > VillageSchedule::BirthdayPartyStart) continue;

		TArray<int32> Free = Everyone.FilterByPredicate([InDay, &Hours](int32 InVillager)
		{
			return !Birthdays::IsBirthday(InVillager, InDay) && IsFree(InVillager, InDay, Hours);
		});
		Shuffle(Free, Stream);

		const auto bLunch = Hours.From == VillageSchedule::LunchStart && Hours.To == VillageSchedule::LunchEnd;
		int32 Pairs = 0;
		int32 ByWater = 0;
		int32 OnStroll = 0;
		while (!Free.IsEmpty())
		{
			const int32 Villager = Free.Pop();
			auto Outing = FVillagerOuting{ .From = Hours.From, .To = Hours.To };

			constexpr float FriendChance = 0.45f;
			const int32 Friend = Free.IndexOfByPredicate([&InCast, Villager](int32 InOther) { return AreClose(InCast, Villager, InOther); });
			if (!bLunch && Friend != INDEX_NONE && Stream.FRand() < FriendChance)
			{
				const int32 Guest = Free[Friend];
				Free.RemoveAt(Friend);
				Outing.Activity = EVillageActivity::Friend;
				Outing.Slot = Pairs++;
				Outing.With = Villager;
				Day.Outings[Guest].Add(Outing);
				Outing.With = Guest;
				Outing.bHost = true;
				Day.Outings[Villager].Add(Outing);
				continue;
			}

			Outing.Activity = Choose(InCast.People[Villager], Hours, Stream);
			if (Outing.Activity == EVillageActivity::Water) Outing.Slot = ByWater++;
			if (Outing.Activity == EVillageActivity::Stroll) Outing.Slot = OnStroll++;
			Day.Outings[Villager].Add(Outing);
		}
	}

	// Two who take the same afternoon off go different ways.
	int32 Off = 0;
	for (auto& Outings : Day.Outings)
	{
		for (auto& Outing : Outings)
		{
			if (Outing.Activity == EVillageActivity::Stroll && Outing.To == VillageSchedule::GetShopHours().Close) Outing.Slot = Off++;
		}
		Outings.Sort([](const FVillagerOuting& InOne, const FVillagerOuting& InOther) { return InOne.From < InOther.From; });
	}
	return Day;
}
