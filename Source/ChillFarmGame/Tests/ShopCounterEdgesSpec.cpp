// Unit spec for the shop counter edges the acceptance examples do not show: selling an unlisted
// item, selling while shut, odd half prices, items the stock rule filters out, and a day below 1.
// No world needed: FShopCounter is plain state joined from pure rules.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopCounter.h"
#include "ShopStock.h"
#include "Wallet.h"

using namespace TileTestUtils;

namespace ShopCounterEdgesSpecPrivate
{
	// The clock hour the tests buy and sell at: inside the default opening hours.
	inline constexpr float UnitOpenHour = 10.f;

	// The gold every unit test starts with.
	inline constexpr int32 UnitStartGold = 1000;

	// The unit list: Odd 150 in every season, Free at price 0, Nameless with no name, Hidden with
	// a price of 0. Only Odd can ever be bought; Free, Nameless and Hidden never are.
	TArray<FShopItem> MakeUnitItems()
	{
		TArray<FShopItem> Result;

		FShopItem Odd;
		Odd.Item = FName(TEXT("Odd"));
		Odd.SeasonMask = ShopStock::SeasonBit(EFarmSeason::Spring) | ShopStock::SeasonBit(EFarmSeason::Summer);
		Odd.Price = 150;
		Result.Add(Odd);

		FShopItem Free;
		Free.Item = FName(TEXT("Free"));
		Free.Price = 0;
		Result.Add(Free);

		FShopItem Nameless;
		Nameless.Item = NAME_None;
		Nameless.Price = 50;
		Result.Add(Nameless);

		FShopItem Hidden;
		Hidden.Item = FName(TEXT("Hidden"));
		Hidden.Price = -10;
		Result.Add(Hidden);

		return Result;
	}

	struct FShopCounterUnitShop
	{
		FShopCounter Counter;
		FWallet Wallet;

		FShopCounterUnitShop()
		{
			Counter.Items = MakeUnitItems();
			Wallet.Gold = UnitStartGold;
		}
	};
}

BEGIN_DEFINE_SPEC(FShopCounterEdgesSpec, "ChillFarmGame.Farming.ShopCounter.Edges", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopCounterEdgesSpec)

void FShopCounterEdgesSpec::Define()
{
	using namespace ShopCounterEdgesSpecPrivate;

	Describe("Selling", [this]()
	{
		It("refuses an item the shop never lists, even while open", [this]()
		{
			auto Shop = FShopCounterUnitShop();
			TestEq(*this, TEXT("NotSold"), Shop.Counter.Sell(TEXT("Ghost"), 1, UnitOpenHour, Shop.Wallet), EShopSellResult::NotSold);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, UnitStartGold);
		});

		It("is closed while shut, and answers Closed before NotSold", [this]()
		{
			auto Shop = FShopCounterUnitShop();
			TestEq(*this, TEXT("Closed"), Shop.Counter.Sell(TEXT("Odd"), 1, 8.f, Shop.Wallet), EShopSellResult::Closed);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, UnitStartGold);
			TestEq(*this, TEXT("Closed beats NotSold"), Shop.Counter.Sell(TEXT("Ghost"), 1, 8.f, Shop.Wallet), EShopSellResult::Closed);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, UnitStartGold);
		});

		It("pays half an odd price rounded down", [this]()
		{
			auto Shop = FShopCounterUnitShop();
			// 150 / 2 is 75 with integer division.
			TestEq(*this, TEXT("Sold"), Shop.Counter.Sell(TEXT("Odd"), 1, UnitOpenHour, Shop.Wallet), EShopSellResult::Sold);
			TestEq(*this, TEXT("Gold after the odd sale"), Shop.Wallet.Gold, UnitStartGold + 75);
		});
	});

	Describe("Buying", [this]()
	{
		It("never stocks a listed item with no name or a price of 0 or less", [this]()
		{
			auto Shop = FShopCounterUnitShop();
			TestEq(*this, TEXT("No Free"), Shop.Counter.Buy(TEXT("Free"), 1, UnitOpenHour, 0, Shop.Wallet), EShopBuyResult::NotInStock);
			TestEq(*this, TEXT("No Hidden"), Shop.Counter.Buy(TEXT("Hidden"), 1, UnitOpenHour, 0, Shop.Wallet), EShopBuyResult::NotInStock);
			TestEq(*this, TEXT("Gold untouched"), Shop.Wallet.Gold, UnitStartGold);
			TestEq(*this, TEXT("Nothing spent"), Shop.Counter.SpentOn(1), 0);
		});

		It("charges the full price on a day below 1: the calendar counts it as day 1", [this]()
		{
			auto Shop = FShopCounterUnitShop();
			// The calendar clamps day 0 to day 1, so there is no sale and the season is Spring.
			TestEq(*this, TEXT("Bought"), Shop.Counter.Buy(TEXT("Odd"), 0, UnitOpenHour, 0, Shop.Wallet), EShopBuyResult::Bought);
			TestEq(*this, TEXT("Gold after the day-0 buy"), Shop.Wallet.Gold, UnitStartGold - 150);
			TestEq(*this, TEXT("Spent on day 0"), Shop.Counter.SpentOn(0), 150);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
