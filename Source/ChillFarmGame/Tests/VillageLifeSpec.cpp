// Village life in the game (D54): talking, gifts, orders, donations, tickets, news, the save and the seller's prices.
// The rules under it have specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmStation.h"
#include "Festivals.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "Lottery.h"
#include "ShippingSubsystem.h"
#include "ShopPrice.h"
#include "TileWorldSubsystem.h"
#include "VillageCollections.h"
#include "VillageLifeSubsystem.h"
#include "VillageSchedule.h"
#include "VillageStation.h"
#include "WeatherSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace VillageLifeSpecPrivate
{
	constexpr int32 OpenDay = 2;
	// The first festival is found, not written down.
	int32 FindFestival()
	{
		int32 Day = 1;
		while (Festivals::GetName(Day).IsEmpty() && Day < 112) ++Day;
		return Day;
	}

	FItemKey Goods(FName InId)
	{
		return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId));
	}

	FStationContext MakeVillageContext(const FFarmerTestWorld& InTest, int32 InDay, int32 InVillager = 0)
	{
		FStationContext Context;
		Context.Farmer = InTest.Farmer;
		Context.DayCycle = InTest.World->GetSubsystem<UDayCycleSubsystem>();
		Context.DayCycle->RestoreTime(InDay, 0.f);
		Context.Weather = InTest.World->GetSubsystem<UWeatherSubsystem>();
		Context.Village = InTest.World->GetSubsystem<UVillageLifeSubsystem>();
		Context.Villager = InVillager;
		return Context;
	}

	bool UseVillage(EFarmStationKind InKind, EStationVerb InVerb, const FStationContext& InContext)
	{
		const auto Options = FarmStations::GetOptions(InKind, {}, InContext);
		const auto* Option = Options.FindByPredicate([InVerb](const FStationOption& InOption) { return InOption.Verb == InVerb; });
		return Option && Option->bEnabled && FarmStations::Do(*Option, InContext);
	}

	int32 GetPoints(const FStationContext& InContext, int32 InVillager)
	{
		for (const auto& Entry : InContext.Village->GetLife().Friends.Entries) if (Entry.Villager == InVillager) return Entry.Points;
		return 0;
	}

	constexpr EFarmSeason AllSeasons[] = { EFarmSeason::Spring, EFarmSeason::Summer, EFarmSeason::Autumn, EFarmSeason::Winter };

	void CarryAll(const FFarmerTestWorld& InTest, const FVillageCollection& InCollection)
	{
		for (const auto& Part : InCollection.Parts) InTest.Farmer->AddItem(Part.Item, Part.Count);
	}

	bool HasNews(int32 InDay, const TCHAR* InText)
	{
		return VillageLife::GetNews(InDay).ContainsByPredicate([InText](const FText& InLine) { return InLine.ToString().Contains(InText); });
	}
}

BEGIN_DEFINE_SPEC(FVillageLifeSpec, "ChillFarmGame.Farming.VillageLife", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageLifeSpec)

void FVillageLifeSpec::Define()
{
	using namespace VillageLifeSpecPrivate;

	Describe("People", [this]()
	{
		It("are talked to first, and it counts once a day", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->AddItem(Goods(UCraftBook::HoneyId), 2);
			const auto Context = MakeVillageContext(Test, OpenDay);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Villager, {}, Context);
			if (!TestEq(*this, TEXT("Talk and one gift"), Options.Num(), 2)) return;
			TestTrue(TEXT("Talk is the tap"), Options[0].Verb == EStationVerb::Talk);

			UseVillage(EFarmStationKind::Villager, EStationVerb::Talk, Context);
			const int32 Once = GetPoints(Context, 0);
			UseVillage(EFarmStationKind::Villager, EStationVerb::Talk, Context);
			TestTrue(TEXT("Counts"), Once > 0);
			TestEq(*this, TEXT("Once"), GetPoints(Context, 0), Once);
			TestEq(*this, TEXT("Nothing given"), Test.Farmer->GetInventory().Count(Goods(UCraftBook::HoneyId)), 2);
		});

		It("take one gift a day, and like some things better", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->AddItem(Goods(UCraftBook::HoneyId), 2);
			const auto Keeper = MakeVillageContext(Test, OpenDay, 0);
			const auto Smith = MakeVillageContext(Test, OpenDay, 2);
			TestTrue(TEXT("Given"), UseVillage(EFarmStationKind::Villager, EStationVerb::Give, Keeper));
			TestFalse(TEXT("Not twice"), UseVillage(EFarmStationKind::Villager, EStationVerb::Give, Keeper));
			TestTrue(TEXT("To another"), UseVillage(EFarmStationKind::Villager, EStationVerb::Give, Smith));
			TestTrue(TEXT("Loved beats neutral"), GetPoints(Keeper, 0) > GetPoints(Smith, 2));
			TestEq(*this, TEXT("Both gone"), Test.Farmer->GetInventory().Count(Goods(UCraftBook::HoneyId)), 0);
		});

		It("are not offered seeds or things to place", [this]()
		{
			const auto* Crop = UCropBook::Get().Crops[0].Get();
			TestFalse(TEXT("Seeds"), VillageLife::CanGive(FItemKey::OfCrop(EItemKind::Seed, Crop)));
			TestFalse(TEXT("A fence"), VillageLife::CanGive(Goods(TEXT("Fence"))));
			TestTrue(TEXT("A crop"), VillageLife::CanGive(FItemKey::OfCrop(EItemKind::Produce, Crop)));
		});

		It("come out on their birthday, also in the rain", [this]()
		{
			// Day 38 is the seed seller's.
			const FShopHours Hours;
			TestTrue(TEXT("Home first"), VillageSchedule::GetPlace(1, 38, 15.9f, false, Hours) == VillageSchedule::EVillagerLocation::Home);
			TestTrue(TEXT("Then out"), VillageSchedule::GetPlace(1, 38, 16.f, true, Hours) == VillageSchedule::EVillagerLocation::Square);
			TestTrue(TEXT("Home at night"), VillageSchedule::GetPlace(1, 38, 20.f, false, Hours) == VillageSchedule::EVillagerLocation::Home);
		});

		It("sell seeds cheaper to a friend", [this]()
		{
			FFarmerTestWorld Test;
			auto Context = MakeVillageContext(Test, OpenDay);
			const UCropType* Crop = nullptr;
			for (const UCropType* Each : UCropBook::Get().Crops) if (Each->GrowsIn(EFarmSeason::Spring)) Crop = Each;
			if (!TestNotNull(TEXT("A spring crop"), Crop)) return;

			const TArray<const UCropType*> Seeds = { Crop };
			auto GetPrice = [&Seeds, &Context]() { return FarmStations::GetOptions(EFarmStationKind::SeedStall, Seeds, Context)[0].Money; };
			TestEq(*this, TEXT("A stranger"), GetPrice(), ShopPrice::Get(Crop->SeedPrice, OpenDay, 0));
			Context.SellerHearts = 10;
			TestEq(*this, TEXT("A friend"), GetPrice(), ShopPrice::Get(Crop->SeedPrice, OpenDay, 10));
			TestTrue(TEXT("Cheaper"), ShopPrice::Get(100, OpenDay, 10) < ShopPrice::Get(100, OpenDay, 0));
		});
	});

	Describe("Orders", [this]()
	{
		It("stay the same all week and can be filled in it", [this]()
		{
			for (int32 Seed = 0; Seed < 20; ++Seed)
			{
				for (int32 First = 1; First <= 112; First += VillageLife::DaysPerWeek)
				{
					const auto Orders = VillageLife::GetOrders(Seed, First, 4);
					const auto Last = VillageLife::GetOrders(Seed, First + 6, 0);
					if (!TestEq(*this, TEXT("Three at the top"), Orders.Num(), 3) || !TestEq(*this, TEXT("One at first"), Last.Num(), 1)) return;
					TestTrue(TEXT("The same first order"), Last[0].Item == Orders[0].Item && Last[0].Count == Orders[0].Count && Last[0].LastDay == First + 6);
					for (const auto& Order : Orders)
					{
						TestTrue(TEXT("Wanted and paid"), Order.Item.IsValid() && Order.Count > 0 && Order.Reward > 0);
						if (Order.Item.Crop) TestTrue(TEXT("In time"), Order.Item.Crop->GetDaysToRipe() < 7 && Order.Item.Crop->GrowsIn(FarmCalendar::GetSeason(First)));
					}
				}
			}
		});

		It("list what can be filled first", [this]()
		{
			FFarmerTestWorld Test;
			const auto Context = MakeVillageContext(Test, OpenDay);
			// The top rank has three.
			Context.Village->Change().OrderReputation = 1000;
			const auto Orders = VillageLife::GetOrders(Context.Weather->HasSeed() ? Context.Weather->GetSeed() : 0, OpenDay, 4);
			if (!TestEq(*this, TEXT("Three"), Orders.Num(), 3)) return;
			Context.Village->Change().Fill(0, OpenDay);
			Test.Farmer->AddItem(Orders[2].Item, Orders[2].Count);
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Noticeboard, {}, Context);
			TestTrue(TEXT("Ready, open, filled"), Options[0].Slot == 2 && Options[0].bEnabled && Options[1].Slot == 1 && Options[2].Slot == 0);
		});

		It("take the worst first, pay, and are filled once", [this]()
		{
			FFarmerTestWorld Test;
			const auto Context = MakeVillageContext(Test, OpenDay);
			const auto Order = VillageLife::GetOrders(Context.Weather->HasSeed() ? Context.Weather->GetSeed() : 0, OpenDay, 0)[0];
			TestFalse(TEXT("Empty hands"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::FillOrder, Context));

			const auto bCrop = Order.Item.Crop != nullptr;
			if (bCrop) Test.Farmer->AddItem(Order.Item.WithQuality(EHarvestQuality::Good), 1);
			Test.Farmer->AddItem(Order.Item, Order.Count);
			const int32 Before = Test.Farmer->GetMoney();
			TestTrue(TEXT("Filled"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::FillOrder, Context));
			TestEq(*this, TEXT("Paid"), Test.Farmer->GetMoney(), Before + Order.Reward);
			TestEq(*this, TEXT("Taken"), Test.Farmer->GetInventory().Count(Order.Item), 0);
			if (bCrop) TestEq(*this, TEXT("The good one is kept"), Test.Farmer->GetInventory().Count(Order.Item.WithQuality(EHarvestQuality::Good)), 1);
			TestEq(*this, TEXT("Reputation"), Context.Village->GetLife().GetReputation(), VillageLife::OrderReputation);

			Test.Farmer->AddItem(Order.Item, Order.Count);
			TestFalse(TEXT("Once"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::FillOrder, Context));
			TestFalse(TEXT("Open again next week"), Context.Village->GetLife().IsFilled(0, OpenDay + 7));
		});
	});

	Describe("The noticeboard", [this]()
	{
		It("takes donations, which raise the reputation", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->AddMoney(100);
			const auto Context = MakeVillageContext(Test, OpenDay);
			const int32 Before = Test.Farmer->GetMoney();
			TestTrue(TEXT("Donated"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Donate, Context));
			TestEq(*this, TEXT("Spent"), Test.Farmer->GetMoney(), Before - 100);
			TestEq(*this, TEXT("First tier"), Context.Village->GetLife().GetReputation(), VillageLife::TierReputation);
		});

		It("sells one ticket on a festival", [this]()
		{
			FFarmerTestWorld Test;
			Test.Farmer->AddMoney(100);
			const int32 Festival = FindFestival();
			TestFalse(TEXT("Not on other days"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::BuyTicket, MakeVillageContext(Test, Festival + 1)));

			const auto Context = MakeVillageContext(Test, Festival);
			const int32 Seed = Context.Weather->HasSeed() ? Context.Weather->GetSeed() : 0;
			const int32 Before = Test.Farmer->GetMoney();
			TestTrue(TEXT("Bought"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::BuyTicket, Context));
			TestEq(*this, TEXT("The price and the prize"), Test.Farmer->GetMoney(), Before - VillageLife::TicketPrice + Lottery::Prize(VillageLife::GetMatches(Seed, Festival)));
			TestFalse(TEXT("One each"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::BuyTicket, Context));
		});

		It("is worth less than the tickets cost, but does pay", [this]()
		{
			int64 Prizes = 0;
			constexpr int32 Draws = 20000;
			for (int32 Seed = 0; Seed < Draws; ++Seed) Prizes += Lottery::Prize(VillageLife::GetMatches(Seed, 14));
			const auto Average = static_cast<double>(Prizes) / Draws;
			TestTrue(FString::Printf(TEXT("Average %.2f"), Average), Average > 3.0 && Average < VillageLife::TicketPrice);
		});
	});

	Describe("The collections", [this]()
	{
		It("ask for things of their season and pay more than the market", [this]()
		{
			for (const auto Season : AllSeasons)
			{
				const auto Collection = VillageCollections::Get(Season);
				TestTrue(TEXT("Several things"), Collection.Parts.Num() >= 3 && !Collection.Name.IsEmpty());
				int32 Value = 0;
				for (const auto& Part : Collection.Parts)
				{
					TestTrue(*Part.Id.ToString(), Part.Item.IsValid() && Part.Count > 0);
					if (Part.Item.Crop) TestTrue(TEXT("Grows now"), Part.Item.Crop->GrowsIn(Season));
					// The best the farmer could sell it for.
					Value += ItemRules::GetSellPrice(Part.Item.Crop ? Part.Item.WithQuality(EHarvestQuality::Good) : Part.Item) * Part.Count;
				}
				TestTrue(TEXT("Worth it"), Collection.Reward > Value);
			}
		});

		It("take what is carried bit by bit, worst first, and pay once", [this]()
		{
			FFarmerTestWorld Test;
			const auto Context = MakeVillageContext(Test, OpenDay);
			const auto Collection = VillageCollections::Get(EFarmSeason::Spring);
			TestFalse(TEXT("Empty hands"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Collect, Context));

			// A gift the same day does not stand in the way.
			Context.Village->Change().Gift(0, EGiftTaste::Loved, OpenDay);
			const int32 Friend = GetPoints(Context, 0);
			const int32 Before = Test.Farmer->GetMoney();
			const auto& First = Collection.Parts[0];
			Test.Farmer->AddItem(First.Item, First.Count - 1);
			TestTrue(TEXT("Some"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Collect, Context));
			TestEq(*this, TEXT("Noted"), Context.Village->GetLife().GetCollected(EFarmSeason::Spring, First.Id), First.Count - 1);
			TestEq(*this, TEXT("Not paid yet"), Test.Farmer->GetMoney(), Before);

			CarryAll(Test, Collection);
			Test.Farmer->AddItem(First.Item.WithQuality(EHarvestQuality::Poor), 1);
			TestTrue(TEXT("The rest"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Collect, Context));
			TestEq(*this, TEXT("Paid"), Test.Farmer->GetMoney(), Before + Collection.Reward);
			TestEq(*this, TEXT("The poor one"), Test.Farmer->GetInventory().Count(First.Item.WithQuality(EHarvestQuality::Poor)), 0);
			TestEq(*this, TEXT("Only what was missing"), Test.Farmer->GetInventory().Count(First.Item.WithQuality(EHarvestQuality::Normal)), First.Count);
			TestEq(*this, TEXT("A friend"), GetPoints(Context, 0), Friend + VillageCollections::FriendPoints);
			TestEq(*this, TEXT("All of them"), GetPoints(Context, 2), VillageCollections::FriendPoints);
			TestTrue(TEXT("The gift still counts"), Context.Village->GetLife().HasGiven(0, OpenDay) && !Context.Village->GetLife().HasGiven(1, OpenDay));

			CarryAll(Test, Collection);
			TestFalse(TEXT("Once"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Collect, Context));
			TestFalse(TEXT("Not next year either"), UseVillage(EFarmStationKind::Noticeboard, EStationVerb::Collect, MakeVillageContext(Test, OpenDay + FarmCalendar::DaysPerYear)));
		});

		It("are never what a tap does, and keep to their season", [this]()
		{
			FFarmerTestWorld Test;
			auto Context = MakeVillageContext(Test, OpenDay);
			CarryAll(Test, VillageCollections::Get(EFarmSeason::Spring));
			const auto Options = FarmStations::GetOptions(EFarmStationKind::Noticeboard, {}, Context);
			TestTrue(TEXT("The order first"), Options[0].Verb == EStationVerb::FillOrder);
			const auto* Spring = Options.FindByPredicate([](const FStationOption& InOption) { return InOption.Verb == EStationVerb::Collect; });
			if (!TestTrue(TEXT("Offered"), Spring && Spring->bEnabled)) return;
			Context = MakeVillageContext(Test, OpenDay + FarmCalendar::DaysPerSeason);
			TestFalse(TEXT("The wheel was open too long"), FarmStations::Do(*Spring, Context));
		});
	});

	Describe("News", [this]()
	{
		It("brings the letters, the festivals and the new week", [this]()
		{
			const int32 Festival = FindFestival();
			TestTrue(TEXT("Three days before"), HasNews(Festival - 3, TEXT("in 3 days")));
			TestTrue(TEXT("On the day"), HasNews(Festival, TEXT("tickets")));
			TestTrue(TEXT("The eve of a birthday"), HasNews(37, TEXT("Seed seller has a birthday tomorrow")));
			TestTrue(TEXT("The birthday"), HasNews(38, TEXT("Seed seller: birthday today")));
			TestTrue(TEXT("Orders on day 8"), HasNews(8, TEXT("New orders")));
			TestFalse(TEXT("Not on day 9"), HasNews(9, TEXT("New orders")));
		});
	});

	Describe("Shipping every day", [this]()
	{
		It("adds a bonus that is shown before it is paid, until a day is missed", [this]()
		{
			auto* Crop = NewObject<UCropType>();
			Crop->SellPrice = 1000;
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, Crop, 1);
			TestEq(*this, TEXT("No bonus at first"), Shipping->SellAll().StreakBonus, 0);
			Shipping->RecoverMarket();
			Shipping->Ship(EItemKind::Produce, Crop, 1);
			TestEq(*this, TEXT("Shown"), Shipping->GetBinValue(), 1020);
			TestEq(*this, TEXT("Paid"), Shipping->SellAll().Total, 1020);
			TestEq(*this, TEXT("Two days"), Shipping->GetStreak(), 2);
			Shipping->SellAll();
			TestEq(*this, TEXT("Missed"), Shipping->GetStreak(), 0);
		});
	});

	Describe("A save", [this]()
	{
		It("keeps the village and the streak, and an empty one clears them", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			auto* Village = Test.World->GetSubsystem<UVillageLifeSubsystem>();
			auto* Shipping = Test.World->GetSubsystem<UShippingSubsystem>();
			Village->Change().Gift(1, EGiftTaste::Loved, 3);
			Village->Change().Fill(0, 3);
			Village->Change().Donated = 600;
			Village->Change().TicketDay = 3;
			Village->Change().AddCollected(EFarmSeason::Autumn, TEXT("Cabbage"), 2);
			Village->Change().CompleteCollection(EFarmSeason::Spring);
			Shipping->Restore({}, {}, 4);

			auto* Save = NewObject<UFarmSaveGame>();
			Test.World->GetSubsystem<UFarmSaveSubsystem>()->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;

			FFarmerTestWorld Fresh;
			Fresh.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			TestTrue(TEXT("Applied"), Fresh.World->GetSubsystem<UFarmSaveSubsystem>()->Apply(*Loaded));
			const auto& Life = Fresh.World->GetSubsystem<UVillageLifeSubsystem>()->GetLife();
			TestTrue(TEXT("The gift"), Life.HasGiven(1, 3) && !Life.HasGiven(0, 3));
			TestTrue(TEXT("The order"), Life.IsFilled(0, 3));
			TestEq(*this, TEXT("Reputation"), Life.GetReputation(), VillageLife::OrderReputation + 2 * VillageLife::TierReputation);
			TestEq(*this, TEXT("Ticket"), Life.TicketDay, 3);
			TestEq(*this, TEXT("The collection"), Life.GetCollected(EFarmSeason::Autumn, TEXT("Cabbage")), 2);
			TestEq(*this, TEXT("Of that season"), Life.GetCollected(EFarmSeason::Spring, TEXT("Cabbage")), 0);
			TestTrue(TEXT("Done"), Life.IsCollectionDone(EFarmSeason::Spring) && !Life.IsCollectionDone(EFarmSeason::Autumn));
			TestEq(*this, TEXT("Streak"), Fresh.World->GetSubsystem<UShippingSubsystem>()->GetStreak(), 4);

			auto* Older = NewObject<UFarmSaveGame>();
			Test.World->GetSubsystem<UFarmSaveSubsystem>()->Capture(*Older);
			Older->Village = FVillageLife();
			TestTrue(TEXT("Older applied"), Fresh.World->GetSubsystem<UFarmSaveSubsystem>()->Apply(*Older));
			TestEq(*this, TEXT("Strangers again"), Life.GetReputation(), 0);
		});
	});
}

#endif
