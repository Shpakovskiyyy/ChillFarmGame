// The acceptance examples for the shop counter, each with its exact numbers. No world needed:
// FShopCounter is plain state joined from pure rules, one fixture per test.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopCounter.h"
#include "ShopStock.h"
#include "Wallet.h"

using namespace TileTestUtils;

namespace ShopCounterSpecPrivate
{
	// The gold every example starts with, and the shared clock hour inside opening time.
	inline constexpr int32 AcceptanceStartGold = 1000;
	inline constexpr float AcceptanceOpenHour = 10.f;

	// The item list every example uses: Seed 100 (Spring), Melon 200 (Summer), Rare 500 (all
	// seasons, from year 2).
	TArray<FShopItem> MakeAcceptanceItems()
	{
		TArray<FShopItem> Result;

		FShopItem Seed;
		Seed.Item = FName(TEXT("Seed"));
		Seed.SeasonMask = ShopStock::SeasonBit(EFarmSeason::Spring);
		Seed.Price = 100;
		Result.Add(Seed);

		FShopItem Melon;
		Melon.Item = FName(TEXT("Melon"));
		Melon.SeasonMask = ShopStock::SeasonBit(EFarmSeason::Summer);
		Melon.Price = 200;
		Result.Add(Melon);

		FShopItem Rare;
		Rare.Item = FName(TEXT("Rare"));
		Rare.SeasonMask = 0x0F;
		Rare.Price = 500;
		Rare.FromYear = 2;
		Result.Add(Rare);

		return Result;
	}

	// One shop with the acceptance item list and the acceptance gold.
	struct FShopCounterAcceptanceShop
	{
		FShopCounter Counter;
		FWallet Wallet;

		FShopCounterAcceptanceShop()
		{
			Counter.Items = MakeAcceptanceItems();
			Wallet.Gold = AcceptanceStartGold;
		}
	};
}

BEGIN_DEFINE_SPEC(FShopCounterSpec, "ChillFarmGame.Farming.ShopCounter", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopCounterSpec)

void FShopCounterSpec::Define()
{
	using namespace ShopCounterSpecPrivate;

	Describe("Buying", [this]()
	{
		It("sells at the friendship price: 900 gold with 0 hearts, 910 with 5 hearts", [this]()
		{
			auto Plain = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("Bought"), Plain.Counter.Buy(TEXT("Seed"), 1, AcceptanceOpenHour, 0, Plain.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold after 0 hearts"), Plain.Wallet.Gold, 900);

			auto Friendly = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("Bought"), Friendly.Counter.Buy(TEXT("Seed"), 1, AcceptanceOpenHour, 5, Friendly.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold after 5 hearts"), Friendly.Wallet.Gold, 910);
		});

		It("charges the sale price on day 7: 80 with 0 hearts, 72 with 5 hearts", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			Shop.Counter.Hours.ClosedWeekday = -1;
			TestEq(*this, TEXT("Bought"), Shop.Counter.Buy(TEXT("Seed"), 7, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold on the sale day, 0 hearts"), Shop.Wallet.Gold, 920);

			auto Friendly = FShopCounterAcceptanceShop();
			Friendly.Counter.Hours.ClosedWeekday = -1;
			TestEq(*this, TEXT("Bought"), Friendly.Counter.Buy(TEXT("Seed"), 7, AcceptanceOpenHour, 5, Friendly.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold on the sale day, 5 hearts"), Friendly.Wallet.Gold, 928);
		});

		It("is closed at the default hours: day 7, hour 8 and hour 17", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("Day 7 is the closed weekday"), Shop.Counter.Buy(TEXT("Seed"), 7, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::Closed);
			TestEq(*this, TEXT("Hour 8 is before opening"), Shop.Counter.Buy(TEXT("Seed"), 1, 8.f, 0, Shop.Wallet), EShopBuyResult::Closed);
			TestEq(*this, TEXT("Hour 17 is closing time, excluded"), Shop.Counter.Buy(TEXT("Seed"), 1, 17.f, 0, Shop.Wallet), EShopBuyResult::Closed);
			TestEq(*this, TEXT("Gold untouched while closed"), Shop.Wallet.Gold, AcceptanceStartGold);
		});

		It("stocks the Melon only in Summer: NotInStock on day 1, 200 gold on day 29", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("No Melon in Spring"), Shop.Counter.Buy(TEXT("Melon"), 1, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::NotInStock);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, AcceptanceStartGold);
			TestEq(*this, TEXT("Bought"), Shop.Counter.Buy(TEXT("Melon"), 29, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold after the Melon"), Shop.Wallet.Gold, 800);
		});

		It("holds the Rare item back until year 2: NotInStock on day 1, 500 gold on day 113", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("No Rare in year 1"), Shop.Counter.Buy(TEXT("Rare"), 1, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::NotInStock);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, AcceptanceStartGold);
			TestEq(*this, TEXT("Bought"), Shop.Counter.Buy(TEXT("Rare"), 113, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold after the Rare"), Shop.Wallet.Gold, 500);
		});

		It("refuses what the wallet cannot pay: gold stays 50", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			Shop.Wallet.Gold = 50;
			TestEq(*this, TEXT("NotEnoughGold"), Shop.Counter.Buy(TEXT("Seed"), 1, AcceptanceOpenHour, 0, Shop.Wallet), EShopBuyResult::NotEnoughGold);
			TestEq(*this, TEXT("Gold unchanged"), Shop.Wallet.Gold, 50);
			TestEq(*this, TEXT("Nothing spent"), Shop.Counter.SpentOn(1), 0);
		});
	});

	Describe("Selling", [this]()
	{
		It("pays half the base price: 50 for the Seed, 100 for the Melon, even out of season", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			TestEq(*this, TEXT("Sold"), Shop.Counter.Sell(TEXT("Seed"), 1, AcceptanceOpenHour, Shop.Wallet), EShopSellResult::Sold);
			TestEq(*this, TEXT("Gold after selling the Seed"), Shop.Wallet.Gold, 1050);
			TestEq(*this, TEXT("Sold"), Shop.Counter.Sell(TEXT("Melon"), 1, AcceptanceOpenHour, Shop.Wallet), EShopSellResult::Sold);
			TestEq(*this, TEXT("Gold after selling the Melon"), Shop.Wallet.Gold, 1150);
		});
	});

	Describe("Spending", [this]()
	{
		It("keeps the day's spend, 200 on day 1 and 0 on day 2, across save and load", [this]()
		{
			auto Shop = FShopCounterAcceptanceShop();
			Shop.Counter.Buy(TEXT("Seed"), 1, AcceptanceOpenHour, 0, Shop.Wallet);
			Shop.Counter.Buy(TEXT("Seed"), 1, AcceptanceOpenHour, 0, Shop.Wallet);
			TestEq(*this, TEXT("Spent on day 1"), Shop.Counter.SpentOn(1), 200);
			TestEq(*this, TEXT("Spent on day 2"), Shop.Counter.SpentOn(2), 0);

			auto Restored = FShopCounterAcceptanceShop();
			Restored.Counter.SetSave(Shop.Counter.GetSave());
			TestEq(*this, TEXT("Spent on day 1 after load"), Restored.Counter.SpentOn(1), 200);
			TestEq(*this, TEXT("Spent on day 2 after load"), Restored.Counter.SpentOn(2), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
