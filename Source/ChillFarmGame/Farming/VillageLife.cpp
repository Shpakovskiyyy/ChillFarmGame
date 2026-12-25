#include "VillageLife.h"

#include "Birthdays.h"
#include "CharityTier.h"
#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "DeliveryRequest.h"
#include "FarmCalendar.h"
#include "Festivals.h"
#include "ItemRules.h"
#include "PlaceableType.h"
#include "VillageCollections.h"
#include "VillageLetters.h"
#include "VillageRank.h"
#include "VillageSchedule.h"

#include "Math/RandomStream.h"

#define LOCTEXT_NAMESPACE "VillageLife"


namespace VillageLifePrivate
{
	constexpr int32 OrderSalt = 0x0DE2;
	constexpr int32 TicketSalt = 0x71C7;

	int32 GetWeek(int32 InDay)
	{
		return (FMath::Max(1, InDay) - 1) / VillageLife::DaysPerWeek;
	}

	FRandomStream MakeStream(int32 InSeed, int32 InNumber, int32 InSalt)
	{
		return FRandomStream(static_cast<int32>(HashCombine(HashCombine(GetTypeHash(InSeed), GetTypeHash(InNumber)), GetTypeHash(InSalt))));
	}

	struct FWanted
	{
		FItemKey Item;
		int32 Least = 0;
		int32 Most = 0;
	};

	// What can be asked for in the week that starts on this day.
	TArray<FWanted> GetWanted(int32 InFirstDay)
	{
		TArray<FWanted> Wanted;
		const auto Season = FarmCalendar::GetSeason(InFirstDay);
		for (const UCropType* Crop : UCropBook::Get().Crops)
		{
			// Planted on the first day, it is ripe before the last.
			if (Crop->GrowsIn(Season) && Crop->GetDaysToRipe() < VillageLife::DaysPerWeek) Wanted.Add({ FItemKey::OfCrop(EItemKind::Produce, Crop), 3, 6 });
		}

		const auto& Book = UCraftBook::Get();
		const auto AddGoods = [&Wanted, &Book](FName InId, int32 InLeast, int32 InMost)
		{
			if (const auto* Item = Book.FindItem(InId)) Wanted.Add({ FItemKey::OfGoods(Item), InLeast, InMost });
		};
		AddGoods(UCraftBook::WoodId, 10, 20);
		AddGoods(UCraftBook::StoneId, 10, 20);
		if (Season != EFarmSeason::Winter) AddGoods(UCraftBook::BerriesId, 6, 12);
		return Wanted;
	}
}


/* FVillageLife */

FFriendState FVillageLife::GetFriend(int32 InVillager) const
{
	FVillageFriends All;
	Friends.Load(All);
	return InVillager >= 0 && InVillager < VillageFriends::VillagerCount ? All.GetState(InVillager) : FFriendState();
}

int32 FVillageLife::GetHearts(int32 InVillager) const
{
	return Friendship::GetHearts(GetFriend(InVillager).Points);
}

bool FVillageLife::HasTalked(int32 InVillager, int32 InDay) const
{
	return GetFriend(InVillager).LastTalkDay == InDay;
}

bool FVillageLife::HasGiven(int32 InVillager, int32 InDay) const
{
	return GetFriend(InVillager).LastGiftDay == InDay;
}

FFriendEvent FVillageLife::Talk(int32 InVillager, int32 InDay)
{
	FVillageFriends All;
	Friends.Load(All);
	const auto Event = All.Talk(InVillager, InDay);
	Friends.Save(All);
	return Event;
}

FFriendEvent FVillageLife::Gift(int32 InVillager, EGiftTaste InTaste, int32 InDay)
{
	FVillageFriends All;
	Friends.Load(All);
	const auto Event = All.Gift(InVillager, InTaste, InDay);
	Friends.Save(All);
	return Event;
}

void FVillageLife::AddFriendPoints(int32 InVillager, int32 InPoints)
{
	FVillageFriends All;
	Friends.Load(All);
	TArray<FFriendState> States;
	for (int32 Villager = 0; Villager < VillageFriends::VillagerCount; ++Villager)
	{
		auto& State = States.Add_GetRef(All.GetState(Villager));
		if (Villager == InVillager) State.Points = FMath::Clamp(State.Points + InPoints, 0, VillageFriends::MaxPoints);
	}
	All.SetStates(States);
	Friends.Save(All);
}

int32 FVillageLife::GetReputation() const
{
	return OrderReputation + CharityTier::Tier(Donated) * VillageLife::TierReputation;
}

int32 FVillageLife::GetRank() const
{
	return VillageRank::Rank(GetReputation());
}

bool FVillageLife::IsFilled(int32 InSlot, int32 InDay) const
{
	return FilledWeek == VillageLifePrivate::GetWeek(InDay) && (FilledSlots & (1 << InSlot)) != 0;
}

bool FVillageLife::Fill(int32 InSlot, int32 InDay)
{
	if (InSlot < 0 || InSlot >= VillageLife::MaxOrders || IsFilled(InSlot, InDay)) return false;

	const int32 Week = VillageLifePrivate::GetWeek(InDay);
	if (FilledWeek != Week) FilledSlots = 0;
	FilledWeek = Week;
	FilledSlots |= 1 << InSlot;
	OrderReputation += VillageLife::OrderReputation;
	return true;
}

int32 FVillageLife::GetCollected(EFarmSeason InSeason, FName InId) const
{
	for (const auto& Entry : Collected) if (Entry.Season == static_cast<uint8>(InSeason) && Entry.Id == InId) return Entry.Count;
	return 0;
}

void FVillageLife::AddCollected(EFarmSeason InSeason, FName InId, int32 InCount)
{
	for (auto& Entry : Collected)
	{
		if (Entry.Season != static_cast<uint8>(InSeason) || Entry.Id != InId) continue;
		Entry.Count += InCount;
		return;
	}
	auto& Entry = Collected.AddDefaulted_GetRef();
	Entry.Season = static_cast<uint8>(InSeason);
	Entry.Id = InId;
	Entry.Count = InCount;
}

bool FVillageLife::IsCollectionDone(EFarmSeason InSeason) const
{
	return (CollectionsDone & (1 << static_cast<int32>(InSeason))) != 0;
}

bool FVillageLife::CompleteCollection(EFarmSeason InSeason)
{
	if (IsCollectionDone(InSeason)) return false;
	CollectionsDone |= 1 << static_cast<int32>(InSeason);

	FVillageFriends All;
	Friends.Load(All);
	TArray<FFriendState> States;
	for (int32 Villager = 0; Villager < VillageFriends::VillagerCount; ++Villager)
	{
		auto& State = States.Add_GetRef(All.GetState(Villager));
		if (Villager < VillageSchedule::VillagerCount) State.Points = FMath::Min(State.Points + VillageCollections::FriendPoints, VillageFriends::MaxPoints);
	}
	All.SetStates(States);
	Friends.Save(All);
	return true;
}

void FVillageLife::RunNight(int32 InDay)
{
	FVillageFriends All;
	Friends.Load(All);
	All.Night(InDay);
	Friends.Save(All);
	Happenings.RunNight();
	VillageStories::Update(*this, InDay + 1);
}


/* VillageLife */

namespace VillageLife
{
	FText GetVillagerName(int32 InVillager)
	{
		switch (InVillager)
		{
			case 0:  return LOCTEXT("Keeper", "Storekeeper");
			case 1:  return LOCTEXT("SeedSeller", "Seed seller");
			case 2:  return LOCTEXT("Blacksmith", "Blacksmith");
			case 3:  return LOCTEXT("FeedSeller", "Feed seller");
			case 4:  return LOCTEXT("Weaver", "Weaver");
			default: return LOCTEXT("Gardener", "Gardener");
		}
	}

	EGiftTaste GetTaste(int32 InVillager, const FItemKey& InItem)
	{
		struct FTastes
		{
			TArray<FName> Loved;
			TArray<FName> Liked;
			TArray<FName> Disliked;
		};
		static const FTastes Tastes[] = {
			{ { UCraftBook::HoneyId, TEXT("Apple") }, { TEXT("Pear"), TEXT("Carrot"), TEXT("Pumpkin"), UCraftBook::BerriesId }, { UCraftBook::StoneId, UCraftBook::CrabId } },
			{ { UCraftBook::HerbsId, TEXT("Pear") }, { UCraftBook::MushroomId, TEXT("Tomato"), TEXT("Pea"), UCraftBook::HoneyId }, { UCraftBook::WoodId, UCraftBook::StoneId } },
			{ { UCraftBook::MushroomId, UCraftBook::CrabId }, { TEXT("Potato"), TEXT("Leek"), TEXT("Corn"), UCraftBook::StoneId }, { UCraftBook::HerbsId } },
			{ { UCraftBook::BreadId, TEXT("Corn") }, { TEXT("Wheat"), TEXT("Kale"), UCraftBook::FlourId, UCraftBook::AppleId }, { UCraftBook::MushroomId, UCraftBook::CrabId } },
			// Berries and cabbage make good dyes.
			{ { UCraftBook::BerriesId, TEXT("Cabbage") }, { TEXT("Tomato"), TEXT("Bean"), UCraftBook::HerbsId, UCraftBook::HoneyId }, { UCraftBook::ClayId, UCraftBook::StoneId } },
			{ { UCraftBook::CompostId, TEXT("Pumpkin") }, { TEXT("Carrot"), TEXT("Pea"), UCraftBook::ClayId, UCraftBook::HerbsId }, { UCraftBook::SapId, UCraftBook::CrabId } },
		};
		static_assert(UE_ARRAY_COUNT(Tastes) == VillageSchedule::VillagerCount);
		if (InVillager < 0 || InVillager >= UE_ARRAY_COUNT(Tastes)) return EGiftTaste::Neutral;

		const auto Id = InItem.Item ? InItem.Item->GetItemId() : InItem.Crop ? InItem.Crop->GetCropId() : NAME_None;
		// Nobody wants what has gone off.
		if (Id == UCraftBook::RottenCropId) return EGiftTaste::Disliked;
		const auto& Own = Tastes[InVillager];
		return Own.Loved.Contains(Id) ? EGiftTaste::Loved : Own.Liked.Contains(Id) ? EGiftTaste::Liked
			: Own.Disliked.Contains(Id) ? EGiftTaste::Disliked : EGiftTaste::Neutral;
	}

	bool CanGive(const FItemKey& InItem)
	{
		return InItem.IsValid() && InItem.Kind != EItemKind::Seed && !Cast<UPlaceableType>(InItem.Item);
	}

	TArray<FVillageOrder> GetOrders(int32 InSeed, int32 InDay, int32 InRank)
	{
		const int32 Week = VillageLifePrivate::GetWeek(InDay);
		const int32 FirstDay = Week * DaysPerWeek + 1;
		auto Wanted = VillageLifePrivate::GetWanted(FirstDay);
		auto Stream = VillageLifePrivate::MakeStream(InSeed, Week, VillageLifePrivate::OrderSalt);

		// Slot by slot, so a rank reached in the middle of the week adds an order and changes none.
		TArray<FVillageOrder> Orders;
		const int32 Count = FMath::Min(1 + InRank / 2, MaxOrders);
		for (int32 Slot = 0; Slot < Count && !Wanted.IsEmpty(); ++Slot)
		{
			const int32 Index = Stream.RandHelper(Wanted.Num());
			auto& Order = Orders.AddDefaulted_GetRef();
			Order.Slot = Slot;
			Order.Item = Wanted[Index].Item;
			Order.Count = Stream.RandRange(Wanted[Index].Least, Wanted[Index].Most);
			Order.Reward = DeliveryRequest::GetReward(ItemRules::GetSellPrice(Order.Item), Order.Count);
			Order.LastDay = FirstDay + DaysPerWeek - 1;
			Wanted.RemoveAt(Index);
		}
		return Orders;
	}

	int32 GetMatches(int32 InSeed, int32 InDay)
	{
		constexpr int32 Numbers = 4;
		constexpr int32 OneIn = 6;
		auto Stream = VillageLifePrivate::MakeStream(InSeed, InDay, VillageLifePrivate::TicketSalt);
		int32 Matches = 0;
		for (int32 Number = 0; Number < Numbers; ++Number) if (Stream.RandHelper(OneIn) == 0) ++Matches;
		return Matches;
	}

	TArray<FText> GetNews(int32 InDay)
	{
		TArray<FText> News;
		if (const auto Today = Festivals::GetName(InDay); !Today.IsEmpty())
		{
			News.Add(FText::Format(LOCTEXT("FestivalToday", "{0} today: tickets at the noticeboard"), FText::FromString(Today)));
		}
		for (int32 Villager = 0; Villager < VillageSchedule::VillagerCount; ++Villager)
		{
			if (Birthdays::IsBirthday(Villager, InDay)) News.Add(FText::Format(LOCTEXT("BirthdayToday", "{0}: birthday today, out from the afternoon"), GetVillagerName(Villager)));
		}

		// The post is read as it comes, so the box is empty again.
		TArray<FMailLetter> Box;
		VillageLetters::Post(Box, InDay);
		FString Id;
		while (Mailbox::TakeNext(Box, InDay, Id))
		{
			if (Id.StartsWith(TEXT("Festival_")))
			{
				News.Add(FText::Format(LOCTEXT("FestivalLetter", "Letter: {0} in {1} days"),
					FText::FromString(Festivals::GetName(InDay + VillageLetters::FestivalReminderDays)), FText::AsNumber(static_cast<int32>(VillageLetters::FestivalReminderDays))));
				continue;
			}
			// "Birthday_<villager>_<day>"
			TArray<FString> Parts;
			Id.ParseIntoArray(Parts, TEXT("_"));
			if (Parts.Num() == 3) News.Add(FText::Format(LOCTEXT("BirthdayLetter", "Letter: {0} has a birthday tomorrow"), GetVillagerName(FCString::Atoi(*Parts[1]))));
		}

		if ((InDay - 1) % DaysPerWeek == 0) News.Add(LOCTEXT("NewOrders", "New orders on the village noticeboard"));
		return News;
	}
}

#undef LOCTEXT_NAMESPACE
