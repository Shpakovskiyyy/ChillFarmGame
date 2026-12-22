#include "VillageStation.h"

#include "DayCycleSubsystem.h"
#include "DeliveryRequest.h"
#include "FarmerComponent.h"
#include "Festivals.h"
#include "ItemRules.h"
#include "Lottery.h"
#include "VillageLifeSubsystem.h"
#include "VillageRank.h"
#include "WeatherSubsystem.h"

#include "Algo/StableSort.h"

#define LOCTEXT_NAMESPACE "VillageStation"


namespace VillageStationPrivate
{
	constexpr EHarvestQuality WorstFirst[] = { EHarvestQuality::Poor, EHarvestQuality::Normal, EHarvestQuality::Good };

	int32 GetDay(const FStationContext& InContext)
	{
		return InContext.DayCycle ? InContext.DayCycle->GetDay() : 1;
	}

	int32 GetSeed(const FStationContext& InContext)
	{
		return InContext.Weather && InContext.Weather->HasSeed() ? InContext.Weather->GetSeed() : 0;
	}

	// Of any quality.
	int32 CountCarried(const UFarmerComponent& InFarmer, const FItemKey& InItem)
	{
		int32 Count = 0;
		for (const auto Quality : WorstFirst) Count += InFarmer.GetInventory().Count(InItem.WithQuality(Quality));
		return Count;
	}

	bool TakeWorst(UFarmerComponent& InFarmer, const FItemKey& InItem, int32 InCount)
	{
		if (CountCarried(InFarmer, InItem) < InCount) return false;
		int32 Left = InCount;
		for (const auto Quality : WorstFirst)
		{
			const auto Item = InItem.WithQuality(Quality);
			const int32 Taken = FMath::Min(Left, InFarmer.GetInventory().Count(Item));
			if (Taken > 0 && InFarmer.RemoveItem(Item, Taken)) Left -= Taken;
		}
		return Left == 0;
	}

	FText Money(int32 InAmount)
	{
		return FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(InAmount));
	}

	// What a villager says. It changes by the day.
	FText GetSaying(int32 InVillager, int32 InDay)
	{
		static const FText Hints[] = {
			LOCTEXT("KeeperHint", "Honey in my tea, that is all I ask"),
			LOCTEXT("SellerHint", "I dry wild herbs over the stove"),
			LOCTEXT("SmithHint", "Nothing beats mushrooms after a day at the forge"),
		};
		const int32 ToFestival = Festivals::GetDaysUntilNext(InDay);
		if (ToFestival == 0) return LOCTEXT("FestivalSaying", "Have you bought your ticket yet?");
		if ((InDay + InVillager) % 3 == 0 && InVillager >= 0 && InVillager < UE_ARRAY_COUNT(Hints)) return Hints[InVillager];
		return (InDay + InVillager) % 3 == 1
			? FText::Format(LOCTEXT("FestivalAhead", "{0} days until the {1}"), FText::AsNumber(ToFestival), FText::FromString(Festivals::GetName(InDay + ToFestival)))
			: LOCTEXT("BoardSaying", "Take a look at the noticeboard: someone always needs something");
	}
}


namespace VillageStation
{
	using namespace VillageStationPrivate;

	TArray<FStationOption> GetBoardOptions(const FStationContext& InContext)
	{
		if (!InContext.Farmer || !InContext.Village) return {};
		const auto& Farmer = *InContext.Farmer;
		const auto& Life = InContext.Village->GetLife();
		const int32 Day = GetDay(InContext);

		TArray<FStationOption> Options;
		for (const auto& Order : VillageLife::GetOrders(GetSeed(InContext), Day, Life.GetRank()))
		{
			auto& Option = Options.AddDefaulted_GetRef();
			Option.Verb = EStationVerb::FillOrder;
			Option.Slot = Order.Slot;
			Option.Item = Order.Item;
			Option.Count = Order.Count;
			Option.Money = Order.Reward;
			Option.Label = FText::Format(LOCTEXT("Order", "{0} x{1}"), ItemRules::GetName(Order.Item), FText::AsNumber(Order.Count));
			Option.Detail = Money(Order.Reward);

			const int32 Carried = CountCarried(Farmer, Order.Item);
			const auto bFilled = Life.IsFilled(Order.Slot, Day);
			Option.bEnabled = !bFilled && DeliveryRequest::CanDeliver(Carried, Order.Count);
			Option.Description = bFilled ? LOCTEXT("OrderFilled", "Order filled: new ones next week")
				: FText::Format(LOCTEXT("OrderDesc", "{0} wants {1} x{2} until day {3}. You carry {4}"), VillageLife::GetVillagerName(Order.Slot),
					ItemRules::GetName(Order.Item), FText::AsNumber(Order.Count), FText::AsNumber(Order.LastDay), FText::AsNumber(Carried));
		}
		// A tap does the first: what can be filled now, then what is still wanted.
		Algo::StableSortBy(Options, [&Life, Day](const FStationOption& InOption) { return InOption.bEnabled ? 0 : Life.IsFilled(InOption.Slot, Day) ? 2 : 1; });

		auto& Donate = Options.AddDefaulted_GetRef();
		Donate.Verb = EStationVerb::Donate;
		Donate.Money = VillageLife::DonationSize;
		Donate.Label = LOCTEXT("Donate", "Donate");
		Donate.Detail = Money(Donate.Money);
		Donate.bEnabled = Farmer.GetMoney() >= Donate.Money;
		Donate.Description = Donate.bEnabled ? LOCTEXT("DonateDesc", "For the village. It remembers 100g, 500g and 2,000g in all") : LOCTEXT("TooPoor", "Not enough money");

		if (Festivals::GetName(Day).IsEmpty()) return Options;
		auto& Ticket = Options.AddDefaulted_GetRef();
		Ticket.Verb = EStationVerb::BuyTicket;
		Ticket.Money = VillageLife::TicketPrice;
		Ticket.Label = LOCTEXT("Ticket", "Festival ticket");
		Ticket.Detail = Money(Ticket.Money);
		const auto bHasTicket = Life.TicketDay == Day;
		Ticket.bEnabled = !bHasTicket && Farmer.GetMoney() >= Ticket.Money;
		Ticket.Description = bHasTicket ? LOCTEXT("OneTicket", "One ticket each: come back at the next festival")
			: Ticket.bEnabled ? LOCTEXT("TicketDesc", "Four numbers: two or more right win a prize") : LOCTEXT("TooPoor", "Not enough money");
		return Options;
	}

	TArray<FStationOption> GetVillagerOptions(const FStationContext& InContext)
	{
		if (!InContext.Farmer || !InContext.Village) return {};
		const auto& Life = InContext.Village->GetLife();
		const int32 Day = GetDay(InContext);

		TArray<FStationOption> Options;
		auto& Talk = Options.AddDefaulted_GetRef();
		Talk.Verb = EStationVerb::Talk;
		Talk.Label = LOCTEXT("Talk", "Talk");
		// Always possible: only the first talk of a day counts.
		Talk.Description = Life.HasTalked(InContext.Villager, Day) ? LOCTEXT("TalkedDesc", "You have talked today") : LOCTEXT("TalkDesc", "A chat a day makes a friend");

		const auto bGiven = Life.HasGiven(InContext.Villager, Day);
		for (const auto& Stack : InContext.Farmer->GetInventory().GetStacks())
		{
			const auto Item = Stack.GetKey().WithQuality(EHarvestQuality::Normal);
			if (!VillageLife::CanGive(Item) || Options.ContainsByPredicate([&Item](const FStationOption& InOption) { return InOption.Item == Item; })) continue;

			auto& Gift = Options.AddDefaulted_GetRef();
			Gift.Verb = EStationVerb::Give;
			Gift.Item = Item;
			Gift.Count = 1;
			Gift.Label = FText::Format(LOCTEXT("Give", "Give {0}"), ItemRules::GetName(Item));
			Gift.Detail = FText::Format(LOCTEXT("Carried", "x{0}"), FText::AsNumber(CountCarried(*InContext.Farmer, Item)));
			Gift.bEnabled = !bGiven;
			Gift.Description = bGiven ? LOCTEXT("GivenDesc", "One gift a day is enough") : LOCTEXT("GiveDesc", "Give one as a gift");
		}
		return Options;
	}

	void DescribeBoard(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Village) return;
		const auto& Life = InContext.Village->GetLife();
		const int32 Day = GetDay(InContext);
		const int32 Missing = VillageRank::ToNext(Life.GetReputation());
		InOutDescription.Lines.Add(Missing > 0
			? FText::Format(LOCTEXT("Rank", "Village rank {0}, {1} reputation to the next"), FText::AsNumber(Life.GetRank()), FText::AsNumber(Missing))
			: FText::Format(LOCTEXT("TopRank", "Village rank {0}"), FText::AsNumber(Life.GetRank())));
		if (Life.Donated > 0) InOutDescription.Lines.Add(FText::Format(LOCTEXT("Donated", "Donated: {0}"), Money(Life.Donated)));

		const int32 ToFestival = Festivals::GetDaysUntilNext(Day);
		const auto Festival = FText::FromString(Festivals::GetName(Day + ToFestival));
		InOutDescription.Lines.Add(ToFestival == 0 ? FText::Format(LOCTEXT("FestivalNow", "{0} today"), Festival)
			: FText::Format(LOCTEXT("FestivalIn", "{0} in {1} {1}|plural(one=day,other=days)"), Festival, ToFestival));
	}

	void DescribeVillager(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Village) return;
		InOutDescription.Title = VillageLife::GetVillagerName(InContext.Villager);
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("Hearts", "Hearts {0} / {1}"), FText::AsNumber(InContext.Village->GetLife().GetHearts(InContext.Villager)),
			FText::AsNumber(static_cast<int32>(Friendship::MaxHearts))));
	}

	bool IsVillageVerb(EStationVerb InVerb)
	{
		switch (InVerb)
		{
			case EStationVerb::Talk:
			case EStationVerb::Give:
			case EStationVerb::FillOrder:
			case EStationVerb::Donate:
			case EStationVerb::BuyTicket: return true;
			default:                      return false;
		}
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		if (!InContext.Farmer || !InContext.Village) return false;
		auto& Farmer = *InContext.Farmer;
		auto& Life = InContext.Village->Change();
		const int32 Day = GetDay(InContext);
		switch (InOption.Verb)
		{
			case EStationVerb::Talk:
				Life.Talk(InContext.Villager, Day);
				return true;

			case EStationVerb::Give:
				if (Life.HasGiven(InContext.Villager, Day) || !VillageLife::CanGive(InOption.Item) || !TakeWorst(Farmer, InOption.Item, 1)) return false;
				return Life.Gift(InContext.Villager, VillageLife::GetTaste(InContext.Villager, InOption.Item), Day).bApplied;

			case EStationVerb::FillOrder:
			{
				// Asked again: the wheel may have been open while the week ended.
				const auto Orders = VillageLife::GetOrders(GetSeed(InContext), Day, Life.GetRank());
				const auto* Order = Orders.FindByPredicate([&InOption](const FVillageOrder& InOrder) { return InOrder.Slot == InOption.Slot; });
				if (!Order || Order->Item != InOption.Item || Life.IsFilled(Order->Slot, Day) || !TakeWorst(Farmer, Order->Item, Order->Count)) return false;
				Life.Fill(Order->Slot, Day);
				Farmer.AddMoney(Order->Reward);
				return true;
			}

			case EStationVerb::Donate:
				if (!Farmer.TrySpend(VillageLife::DonationSize)) return false;
				Life.Donated += VillageLife::DonationSize;
				return true;

			case EStationVerb::BuyTicket:
				if (Festivals::GetName(Day).IsEmpty() || Life.TicketDay == Day || !Farmer.TrySpend(VillageLife::TicketPrice)) return false;
				Life.TicketDay = Day;
				Farmer.AddMoney(Lottery::Prize(VillageLife::GetMatches(GetSeed(InContext), Day)));
				return true;

			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext)
	{
		const int32 Day = GetDay(InContext);
		switch (InOption.Verb)
		{
			case EStationVerb::Talk: return FText::Format(LOCTEXT("Says", "{0}: {1}"), VillageLife::GetVillagerName(InContext.Villager), GetSaying(InContext.Villager, Day));
			case EStationVerb::Give:
				switch (VillageLife::GetTaste(InContext.Villager, InOption.Item))
				{
					case EGiftTaste::Loved:    return LOCTEXT("Loved", "They love it!");
					case EGiftTaste::Liked:    return LOCTEXT("Liked", "They like it");
					case EGiftTaste::Disliked: return LOCTEXT("Disliked", "They do not care for it");
					default:                   return LOCTEXT("Neutral", "They say thank you");
				}
			case EStationVerb::FillOrder: return FText::Format(LOCTEXT("Filled", "Order filled: +{0}g"), FText::AsNumber(InOption.Money));
			case EStationVerb::Donate:    return LOCTEXT("DonatedNow", "The village thanks you");
			case EStationVerb::BuyTicket:
			{
				const int32 Matches = VillageLife::GetMatches(GetSeed(InContext), Day);
				const int32 Prize = Lottery::Prize(Matches);
				return Prize > 0 ? FText::Format(LOCTEXT("Won", "{0} numbers right: you win {1}g!"), FText::AsNumber(Matches), FText::AsNumber(Prize))
					: FText::Format(LOCTEXT("Lost", "{0} right this time: no prize"), FText::AsNumber(Matches));
			}
			default: return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE
