#include "VillageStation.h"

#include "Birthdays.h"
#include "CountdownText.h"
#include "CraftBook.h"
#include "CropType.h"
#include "DateText.h"
#include "DayCycleSubsystem.h"
#include "DeliveryRequest.h"
#include "FarmSaveGame.h"
#include "FarmerComponent.h"
#include "Festivals.h"
#include "ItemRules.h"
#include "ListText.h"
#include "Lottery.h"
#include "TimeAgoText.h"
#include "VillageCollections.h"
#include "VillageLifeSubsystem.h"
#include "VillageMemory.h"
#include "VillagePeople.h"
#include "VillageStories.h"
#include "VillagerTalk.h"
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

	FVillageCollection GetCollection(const FStationContext& InContext)
	{
		return VillageCollections::Get(FarmCalendar::GetSeason(GetDay(InContext)));
	}

	FText Money(int32 InAmount)
	{
		return FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(InAmount));
	}

	// The people of this world, after their stories.
	FVillageCast GetFolk(const FStationContext& InContext)
	{
		const auto& Life = InContext.Village->GetLife();
		return VillageStories::GetPeople(GetSeed(InContext), Life.Stories, Life.Residents);
	}

	// What the running story lets the farmer do with this villager.
	void AddStoryOptions(const FStationContext& InContext, TArray<FStationOption>& InOutOptions)
	{
		const auto& Records = InContext.Village->GetLife().Stories;
		const auto bBring = VillageStories::IsAt(Records, EVillageStoryGoal::Bring, InContext.Villager);
		if (!bBring && !VillageStories::IsAt(Records, EVillageStoryGoal::Choose, InContext.Villager)) return;

		const auto Folk = GetFolk(InContext);
		const auto* Step = VillageStories::GetStep(Records);
		for (int32 Answer = 0; Answer < Step->Answers.Num(); ++Answer)
		{
			auto& Option = InOutOptions.AddDefaulted_GetRef();
			Option.Verb = EStationVerb::Story;
			Option.Slot = Answer;
			Option.Label = VillageStories::FormatNames(Step->Answers[Answer].Label, Records.Last(), Folk);
			Option.Description = VillageStories::DescribeStep(Records, Folk);
			if (!bBring) continue;

			Option.Item = FItemKey::OfGoods(UCraftBook::Get().FindItem(Step->Item));
			Option.Count = Step->Count;
			const int32 Carried = Option.Item.IsValid() ? CountCarried(*InContext.Farmer, Option.Item) : 0;
			Option.Detail = FText::Format(LOCTEXT("StoryCarried", "{0} / {1}"), FText::AsNumber(Carried), FText::AsNumber(Step->Count));
			Option.bEnabled = Carried >= Step->Count;
		}
	}

	EVillagerSky FindSky(const FStationContext& InContext)
	{
		if (!InContext.Weather || !InContext.Weather->HasSeed()) return EVillagerSky::Dry;
		const auto Type = InContext.Weather->GetToday().Type;
		if (Type == EWeatherType::Snow) return EVillagerSky::Snow;
		// A wet day is dry until the rain begins.
		if (!InContext.Weather->GetNow().bRaining) return EVillagerSky::Dry;
		return Type == EWeatherType::Storm ? EVillagerSky::Storm : EVillagerSky::Rain;
	}

	// The crop that brought the most last night, null when none was sold.
	const UCropType* FindBestCrop(const UFarmerComponent& InFarmer)
	{
		const FSoldItem* Best = nullptr;
		for (const auto& Sold : InFarmer.GetLastNight().Payout.Sold)
		{
			if (Sold.Item.Kind == EItemKind::Produce && Sold.Item.Crop && (!Best || Sold.Gold > Best->Gold)) Best = &Sold;
		}
		return Best ? Best->Item.Crop : nullptr;
	}

	// What a villager knows of the farmer's deeds, with the names of the things.
	TArray<FVillagerMemory> GetNamedMemories(const FStationContext& InContext, const FVillageCast& InCast)
	{
		auto Memories = VillageMemory::GetMemories(InContext.Village->GetLife().Deeds, InCast, InContext.Villager, GetDay(InContext));
		for (auto& Memory : Memories)
		{
			const auto& Deed = Memory.Deed;
			if (Deed.Thing.IsNull()) continue;
			const auto bGoods = Deed.ThingKind == EItemKind::Goods;
			Memory.Thing = ItemRules::GetName(bGoods ? FItemKey::OfGoods(FarmSave::ResolveItem(Deed.Thing)) : FItemKey::OfCrop(Deed.ThingKind, FarmSave::ResolveCrop(Deed.Thing)));
		}
		// The thing may be gone from the game since.
		Memories.RemoveAll([](const FVillagerMemory& InMemory) { return !InMemory.Deed.Thing.IsNull() && InMemory.Thing.IsEmpty(); });
		return Memories;
	}

	// Gifts nobody cares about are not remembered.
	void RememberGift(FVillageLife& InOutLife, int32 InVillager, const FItemKey& InItem, int32 InDay)
	{
		const auto Taste = VillageLife::GetTaste(InVillager, InItem);
		if (Taste == EGiftTaste::Disliked)
		{
			VillageMemory::Record(InOutLife.Deeds, EVillageDeed::BadGift, InVillager, InDay, InItem);
		}
		else if (Birthdays::IsBirthday(InVillager, InDay))
		{
			VillageMemory::Record(InOutLife.Deeds, EVillageDeed::BirthdayGift, InVillager, InDay, InItem);
		}
		else if (Taste != EGiftTaste::Neutral)
		{
			VillageMemory::Record(InOutLife.Deeds, EVillageDeed::GoodGift, InVillager, InDay, InItem);
		}
	}

	// What there is to talk about with a villager now.
	FVillagerMoment MakeMoment(const FStationContext& InContext, const FVillageCast& InCast)
	{
		constexpr int32 LongAwayDays = 7;
		constexpr int32 FestivalSoonDays = 3;
		constexpr float MorningEndHour = 10.f;
		constexpr float EveningStartHour = 17.f;
		constexpr float TiredShare = 0.2f;

		const auto& Life = InContext.Village->GetLife();
		FVillageFriends Friends;
		Life.Friends.Load(Friends);
		const auto Friend = InContext.Villager >= 0 && InContext.Villager < VillageFriends::VillagerCount ? Friends.GetState(InContext.Villager) : FFriendState();

		FVillagerMoment Moment;
		Moment.Villager = InContext.Villager;
		Moment.Day = GetDay(InContext);
		Moment.Hearts = Life.GetHearts(InContext.Villager);
		Moment.Season = FarmCalendar::GetSeason(Moment.Day);
		Moment.Sky = FindSky(InContext);
		Moment.Memories = GetNamedMemories(InContext, InCast);
		Moment.Stories = VillageStories::GetParts(Life.Stories, Moment.Villager);
		Moment.Happenings = VillageHappenings::GetMemories(Life.Happenings, Moment.Villager, Moment.Day);
		const auto AddIf = [&Moment](bool bInTrue, EVillagerEvent InEvent) { if (bInTrue) Moment.Events.Add(InEvent); };

		AddIf(Friend.LastTalkDay <= 0, EVillagerEvent::FirstMeeting);
		AddIf(Friend.LastTalkDay > 0 && Moment.Day - Friend.LastTalkDay >= LongAwayDays, EVillagerEvent::LongAway);
		// Nobody gives thanks for a gift they did not like.
		const auto bBadGift = Life.Deeds.ContainsByPredicate([&Moment, &Friend](const FVillageDeed& InDeed)
		{
			return InDeed.Kind == EVillageDeed::BadGift && InDeed.About == Moment.Villager && InDeed.Day == Friend.LastGiftDay;
		});
		AddIf(Friend.LastGiftDay > 0 && Moment.Day - Friend.LastGiftDay <= 1 && !bBadGift, EVillagerEvent::GiftLately);
		AddIf(Life.Donated > 0, EVillagerEvent::Donated);

		Moment.DaysToFestival = Festivals::GetDaysUntilNext(Moment.Day);
		Moment.Festival = FText::FromString(Festivals::GetName(Moment.Day + Moment.DaysToFestival));
		AddIf(Moment.DaysToFestival == 0, EVillagerEvent::FestivalToday);
		AddIf(Moment.DaysToFestival > 0 && Moment.DaysToFestival <= FestivalSoonDays, EVillagerEvent::FestivalSoon);

		for (int32 Villager = 0; Villager < InCast.People.Num(); ++Villager)
		{
			if (!Birthdays::IsBirthday(Villager, Moment.Day)) continue;
			AddIf(true, Villager == Moment.Villager ? EVillagerEvent::OwnBirthday : EVillagerEvent::OtherBirthday);
			if (Villager != Moment.Villager) Moment.Birthday = InCast.People[Villager].Name;
		}

		// The place on the board is who asks.
		const auto Orders = VillageLife::GetOrders(GetSeed(InContext), Moment.Day, Life.GetRank());
		if (const auto* Order = Orders.FindByPredicate([&Moment](const FVillageOrder& InOrder) { return InOrder.Slot == Moment.Villager; }))
		{
			Moment.Wanted = ItemRules::GetName(Order->Item);
			AddIf(true, Life.IsFilled(Order->Slot, Moment.Day) ? EVillagerEvent::OrderFilled : EVillagerEvent::OrderOpen);
		}

		if (InContext.Farmer)
		{
			if (const auto* Crop = FindBestCrop(*InContext.Farmer))
			{
				Moment.Crop = Crop->DisplayName;
				AddIf(true, EVillagerEvent::SoldCrop);
			}
			AddIf(InContext.Farmer->GetEnergy() < InContext.Farmer->GetMaxEnergy() * TiredShare, EVillagerEvent::FarmerTired);
		}

		if (InContext.DayCycle)
		{
			const auto Hour = FarmCalendar::ToClockHour(InContext.DayCycle->GetTimeOfDay01());
			AddIf(Hour < MorningEndHour, EVillagerEvent::Morning);
			AddIf(Hour >= EveningStartHour, EVillagerEvent::Evening);
		}
		return Moment;
	}

	// What the villager has just said, with their name.
	FText GetSaying(const FStationContext& InContext)
	{
		if (!InContext.Village) return FText::GetEmpty();
		const auto Folk = GetFolk(InContext);
		const auto* Line = VillagerTalk::FindLast(VillagerTalk::GetLines(), InContext.Village->GetLife().Heard, InContext.Villager);
		if (!Line || !Folk.People.IsValidIndex(InContext.Villager)) return FText::GetEmpty();
		return FText::Format(LOCTEXT("Says", "{0}: {1}"), Folk.People[InContext.Villager].Name, VillagerTalk::Format(*Line, Folk, MakeMoment(InContext, Folk)));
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
				: FText::Format(LOCTEXT("OrderDesc", "{0} wants {1} x{2} until {3}. You carry {4}"), VillageLife::GetVillagerName(Order.Slot),
					ItemRules::GetName(Order.Item), FText::AsNumber(Order.Count), FText::FromString(DateText::Format(Order.LastDay)), FText::AsNumber(Carried));
		}
		// A tap does the first: what can be filled now, then what is still wanted.
		Algo::StableSortBy(Options, [&Life, Day](const FStationOption& InOption) { return InOption.bEnabled ? 0 : Life.IsFilled(InOption.Slot, Day) ? 2 : 1; });

		// After the orders, so a tap never gives to it by surprise.
		if (const auto Collection = GetCollection(InContext); !Life.IsCollectionDone(Collection.Season))
		{
			const auto Bundle = VillageCollections::MakeBundle(Collection, Life);
			auto& Collect = Options.AddDefaulted_GetRef();
			Collect.Verb = EStationVerb::Collect;
			Collect.Slot = static_cast<int32>(Collection.Season);
			Collect.Money = Collection.Reward;
			Collect.Label = Collection.Name;
			Collect.Detail = Money(Collection.Reward);
			TArray<FString> Missing;
			for (int32 Index = 0; Index < Collection.Parts.Num(); ++Index)
			{
				const int32 Wanted = Bundle.Missing(Index);
				if (Wanted <= 0) continue;
				const auto& Item = Collection.Parts[Index].Item;
				Collect.Count += FMath::Min(Wanted, CountCarried(Farmer, Item));
				Missing.Add(FText::Format(LOCTEXT("CollectPart", "{0} x{1}"), ItemRules::GetName(Item), FText::AsNumber(Wanted)).ToString());
			}
			// Nothing missing and not done: what was still wanted is no longer asked for.
			const auto bComplete = Bundle.IsComplete();
			Collect.bEnabled = Collect.Count > 0 || bComplete;
			Collect.Description = bComplete ? LOCTEXT("CollectReady", "Everything is there") : FText::Format(Collect.bEnabled ? LOCTEXT("CollectDesc", "Gives what you carry of it. Still wanted: {0}")
				: LOCTEXT("CollectNone", "You carry nothing it needs. Still wanted: {0}"), FText::FromString(ListText::Join(Missing)));
		}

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

		const auto Offers = InContext.Village->GetOffers();
		for (int32 Offer = 0; Offer < Offers.Num(); ++Offer)
		{
			if (Offers[Offer].Villager != InContext.Villager) continue;
			auto& Option = Options.AddDefaulted_GetRef();
			Option.Verb = EStationVerb::Happening;
			Option.Slot = Offer;
			Option.Label = Offers[Offer].Label;
			Option.Description = Offers[Offer].Description;
			Option.bEnabled = Offers[Offer].bEnabled;
		}

		// Before the gifts, so that what a story asks for is not given away by mistake.
		AddStoryOptions(InContext, Options);

		const auto bGiven = Life.HasGiven(InContext.Villager, Day);
		for (const auto& Stack : InContext.Farmer->GetInventory().GetStacks())
		{
			const auto Item = Stack.GetKey().WithQuality(EHarvestQuality::Normal);
			if (!VillageLife::CanGive(Item) || Options.ContainsByPredicate([&Item](const FStationOption& InOption) { return InOption.Verb == EStationVerb::Give && InOption.Item == Item; })) continue;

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
		if (const auto Story = VillageStories::DescribeStep(Life.Stories, GetFolk(InContext)); !Story.IsEmpty()) InOutDescription.Lines.Add(Story);
		const int32 Missing = VillageRank::ToNext(Life.GetReputation());
		InOutDescription.Lines.Add(Missing > 0
			? FText::Format(LOCTEXT("Rank", "Village rank {0}, {1} reputation to the next"), FText::AsNumber(Life.GetRank()), FText::AsNumber(Missing))
			: FText::Format(LOCTEXT("TopRank", "Village rank {0}"), FText::AsNumber(Life.GetRank())));
		if (Life.Donated > 0) InOutDescription.Lines.Add(FText::Format(LOCTEXT("Donated", "Donated: {0}"), Money(Life.Donated)));

		const auto Collection = GetCollection(InContext);
		int32 Given = 0;
		for (const auto& Part : Collection.Parts) Given += FMath::Min(Part.Count, Life.GetCollected(Collection.Season, Part.Id));
		InOutDescription.Lines.Add(Life.IsCollectionDone(Collection.Season) ? FText::Format(LOCTEXT("CollectionDone", "{0}: complete"), Collection.Name)
			: FText::Format(LOCTEXT("CollectionGiven", "{0}: {1} of {2} given"), Collection.Name, FText::AsNumber(Given), FText::AsNumber(Collection.GetTotal())));

		const int32 ToFestival = Festivals::GetDaysUntilNext(Day);
		const auto Festival = FText::FromString(Festivals::GetName(Day + ToFestival));
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("FestivalIn", "{0}: {1}"), Festival, FText::FromString(CountdownText::Make(ToFestival).ToLower())));
	}

	void DescribeVillager(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Village) return;
		const auto Folk = GetFolk(InContext);
		if (!Folk.People.IsValidIndex(InContext.Villager)) return;

		// What a farmer knows about them grows with the friendship.
		constexpr int32 TraitHearts = 1;
		constexpr int32 PastHearts = 2;
		const auto& Person = Folk.People[InContext.Villager];
		const int32 Known = InContext.Village->GetLife().GetHearts(InContext.Villager);
		InOutDescription.Title = FText::Format(LOCTEXT("NameAndJob", "{0}, {1}"), Person.Name, VillageLife::GetVillagerName(InContext.Villager));
		if (Known >= TraitHearts) InOutDescription.Lines.Add(VillagePeople::DescribeTraits(Person));
		if (Known >= PastHearts) InOutDescription.Lines.Add(VillagePeople::DescribePast(Person));
		// Only when the story is waiting for this villager.
		const auto& Stories = InContext.Village->GetLife().Stories;
		const auto* Step = VillageStories::GetStep(Stories);
		if (Step && VillageStories::IsAt(Stories, Step->Goal, InContext.Villager)) InOutDescription.Lines.Add(VillageStories::DescribeStep(Stories, Folk));
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("Hearts", "Hearts {0} / {1}"), FText::AsNumber(InContext.Village->GetLife().GetHearts(InContext.Villager)),
			FText::AsNumber(static_cast<int32>(Friendship::MaxHearts))));
		// 0 until the first talk.
		const int32 LastTalk = InContext.Village->GetLife().GetFriend(InContext.Villager).LastTalkDay;
		InOutDescription.Lines.Add(LastTalk > 0 ? FText::Format(LOCTEXT("LastTalk", "Last talk: {0}"), FText::FromString(TimeAgoText::Format(GetDay(InContext) - LastTalk)))
			: LOCTEXT("NeverTalked", "You have not talked yet"));
	}

	bool IsVillageVerb(EStationVerb InVerb)
	{
		switch (InVerb)
		{
			case EStationVerb::Talk:
			case EStationVerb::Give:
			case EStationVerb::Story:
			case EStationVerb::Happening:
			case EStationVerb::FillOrder:
			case EStationVerb::Donate:
			case EStationVerb::BuyTicket:
			case EStationVerb::Collect:   return true;
			default:                      return false;
		}
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		if (!InContext.Farmer || !InContext.Village) return false;
		auto& Farmer = *InContext.Farmer;
		auto& Life = InContext.Village->Change();
		const int32 Day = GetDay(InContext);
		VillageStories::Update(Life, Day);
		switch (InOption.Verb)
		{
			case EStationVerb::Talk:
			{
				// Before the talk counts: afterwards nobody is a stranger.
				const int32 Seed = GetSeed(InContext);
				VillageStories::TryStart(Life, GetFolk(InContext), Seed, Day);
				const auto Folk = GetFolk(InContext);
				const auto* Line = VillagerTalk::Pick(VillagerTalk::GetLines(), Folk, MakeMoment(InContext, Folk), Life.Heard, Seed);
				if (Line)
				{
					VillagerTalk::Remember(Life.Heard, InContext.Villager, *Line, Day);
					// Heard what this step of the story was about.
					if (Line->Story && VillageStories::IsAt(Life.Stories, EVillageStoryGoal::Talk, InContext.Villager)
						&& Life.Stories.Last().Story == FName(Line->Story) && Life.Stories.Last().Step == Line->StoryStep) VillageStories::Advance(Life, Day);
				}
				Life.Talk(InContext.Villager, Day);
				return true;
			}

			case EStationVerb::Give:
				if (Life.HasGiven(InContext.Villager, Day) || !VillageLife::CanGive(InOption.Item) || !TakeWorst(Farmer, InOption.Item, 1)) return false;
				if (!Life.Gift(InContext.Villager, VillageLife::GetTaste(InContext.Villager, InOption.Item), Day).bApplied) return false;
				RememberGift(Life, InContext.Villager, InOption.Item, Day);
				if (const auto Taste = VillageLife::GetTaste(InContext.Villager, InOption.Item); (Taste == EGiftTaste::Loved || Taste == EGiftTaste::Liked)
					&& VillageStories::IsAt(Life.Stories, EVillageStoryGoal::Gift, InContext.Villager)) VillageStories::Advance(Life, Day);
				return true;

			case EStationVerb::Story:
			{
				// Asked again: the wheel may have been open for a while.
				TArray<FStationOption> Now;
				AddStoryOptions(InContext, Now);
				if (!Now.IsValidIndex(InOption.Slot) || !Now[InOption.Slot].bEnabled) return false;
				const auto& Option = Now[InOption.Slot];
				if (Option.Count > 0 && !TakeWorst(Farmer, Option.Item, Option.Count)) return false;
				VillageStories::Advance(Life, Day, InOption.Slot);
				return true;
			}

			case EStationVerb::Happening:
			{
				// Asked again: it may be over by now.
				const auto Offers = InContext.Village->GetOffers();
				if (!Offers.IsValidIndex(InOption.Slot) || !Offers[InOption.Slot].bEnabled || !Offers[InOption.Slot].Label.EqualTo(InOption.Label)) return false;
				return InContext.Village->TakeOffer(InOption.Slot);
			}

			case EStationVerb::FillOrder:
			{
				// Asked again: the wheel may have been open while the week ended.
				const auto Orders = VillageLife::GetOrders(GetSeed(InContext), Day, Life.GetRank());
				const auto* Order = Orders.FindByPredicate([&InOption](const FVillageOrder& InOrder) { return InOrder.Slot == InOption.Slot; });
				if (!Order || Order->Item != InOption.Item || Life.IsFilled(Order->Slot, Day) || !TakeWorst(Farmer, Order->Item, Order->Count)) return false;
				Life.Fill(Order->Slot, Day);
				VillageMemory::Record(Life.Deeds, EVillageDeed::Order, Order->Slot, Day, Order->Item);
				Farmer.AddMoney(Order->Reward);
				return true;
			}

			case EStationVerb::Donate:
				if (!Farmer.TrySpend(VillageLife::DonationSize)) return false;
				Life.Donated += VillageLife::DonationSize;
				VillageMemory::Record(Life.Deeds, EVillageDeed::Donation, INDEX_NONE, Day);
				return true;

			case EStationVerb::BuyTicket:
				if (Festivals::GetName(Day).IsEmpty() || Life.TicketDay == Day || !Farmer.TrySpend(VillageLife::TicketPrice)) return false;
				Life.TicketDay = Day;
				if (Lottery::Prize(VillageLife::GetMatches(GetSeed(InContext), Day)) > 0) VillageMemory::Record(Life.Deeds, EVillageDeed::Prize, INDEX_NONE, Day);
				Farmer.AddMoney(Lottery::Prize(VillageLife::GetMatches(GetSeed(InContext), Day)));
				return true;

			case EStationVerb::Collect:
			{
				// The wheel may have been open while the season ended.
				const auto Collection = GetCollection(InContext);
				if (InOption.Slot != static_cast<int32>(Collection.Season) || Life.IsCollectionDone(Collection.Season)) return false;

				auto Bundle = VillageCollections::MakeBundle(Collection, Life);
				int32 Given = 0;
				for (int32 Index = 0; Index < Collection.Parts.Num(); ++Index)
				{
					const auto& Part = Collection.Parts[Index];
					const int32 Count = FMath::Min(Bundle.Missing(Index), CountCarried(Farmer, Part.Item));
					if (Count <= 0 || !TakeWorst(Farmer, Part.Item, Count)) continue;
					Bundle.Deposit(Index, Count);
					Life.AddCollected(Collection.Season, Part.Id, Count);
					Given += Count;
				}
				if (Given == 0 && !Bundle.IsComplete()) return false;
				if (Bundle.IsComplete() && Life.CompleteCollection(Collection.Season)) Farmer.AddMoney(Collection.Reward);
				return true;
			}

			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext)
	{
		const int32 Day = GetDay(InContext);
		switch (InOption.Verb)
		{
			case EStationVerb::Talk:  return GetSaying(InContext);
			case EStationVerb::Story: return InContext.Village ? VillageStories::GetReply(InContext.Village->GetLife().Stories, GetFolk(InContext), InOption.Slot) : FText::GetEmpty();
			case EStationVerb::Give:
				switch (VillageLife::GetTaste(InContext.Villager, InOption.Item))
				{
					case EGiftTaste::Loved:    return LOCTEXT("Loved", "They love it!");
					case EGiftTaste::Liked:    return LOCTEXT("Liked", "They like it");
					case EGiftTaste::Disliked: return LOCTEXT("Disliked", "They do not care for it");
					default:                   return LOCTEXT("Neutral", "They say thank you");
				}
			case EStationVerb::FillOrder: return FText::Format(LOCTEXT("Filled", "Order filled: +{0}g"), FText::AsNumber(InOption.Money));
			case EStationVerb::Collect:
				// Asked after Do. A complete collection is not offered, so this gift completed it.
				return InContext.Village && InContext.Village->GetLife().IsCollectionDone(static_cast<EFarmSeason>(InOption.Slot))
					? FText::Format(LOCTEXT("Collected", "{0} complete: +{1}g, and the village loves you for it"), InOption.Label, FText::AsNumber(InOption.Money))
					: FText::Format(LOCTEXT("CollectedSome", "{0} given to the {1}"), FText::AsNumber(InOption.Count), InOption.Label);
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

	FVillageCast GetPeople(const FStationContext& InContext)
	{
		return GetFolk(InContext);
	}

	FVillagerMoment GetMoment(const FStationContext& InContext)
	{
		return MakeMoment(InContext, GetFolk(InContext));
	}

	EVillagerSky GetSky(const FStationContext& InContext)
	{
		return FindSky(InContext);
	}
}

#undef LOCTEXT_NAMESPACE
