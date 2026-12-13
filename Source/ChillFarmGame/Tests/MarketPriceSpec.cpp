// What a buyer pays when recent sales flood the market.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MarketPrice.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FMarketPriceSpec, "ChillFarmGame.Farming.MarketPrice", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMarketPriceSpec)

void FMarketPriceSpec::Define()
{
	Describe("GetPrice", [this]()
	{
		It("falls 5 percent per full 10 units sold, never below half", [this]()
		{
			TestEq(*this, TEXT("Nothing sold"), MarketPrice::GetPrice(100, 0), 100);
			TestEq(*this, TEXT("9 sold is under one step"), MarketPrice::GetPrice(100, 9), 100);
			TestEq(*this, TEXT("10 sold"), MarketPrice::GetPrice(100, 10), 95);
			TestEq(*this, TEXT("25 sold"), MarketPrice::GetPrice(100, 25), 90);
			TestEq(*this, TEXT("100 sold reaches the floor"), MarketPrice::GetPrice(100, 100), 50);
			TestEq(*this, TEXT("Flooding harder does not go below the floor"), MarketPrice::GetPrice(100, 1000), 50);
		});

		It("rounds halves up and keeps at least 1 for a base above 0", [this]()
		{
			TestEq(*this, TEXT("Base 10 at one step"), MarketPrice::GetPrice(10, 10), 10);
			TestEq(*this, TEXT("Base 1 stays at 1"), MarketPrice::GetPrice(1, 100), 1);
		});

		It("is 0 for a base price of 0", [this]()
		{
			TestEq(*this, TEXT("Base 0"), MarketPrice::GetPrice(0, 0), 0);
			TestEq(*this, TEXT("Base 0, flooded"), MarketPrice::GetPrice(0, 1000), 0);
		});
	});

	Describe("Recover", [this]()
	{
		It("forgets 10 sold units per day, never below 0", [this]()
		{
			TestEq(*this, TEXT("One day"), MarketPrice::Recover(35, 1), 25);
			TestEq(*this, TEXT("Many days"), MarketPrice::Recover(35, 4), 0);
			TestEq(*this, TEXT("Negative days count as 0"), MarketPrice::Recover(35, -1), 35);
			TestEq(*this, TEXT("No days"), MarketPrice::Recover(35, 0), 35);
		});
	});
}

#endif
