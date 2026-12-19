// A sold batch priced unit by unit, and a shop price with both discounts.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MarketPrice.h"
#include "ShopPrice.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FEconomyPricesSpec, "ChillFarmGame.Farming.EconomyPrices", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FEconomyPricesSpec)

void FEconomyPricesSpec::Define()
{
	Describe("GetBatchValue", [this]()
	{
		It("prices 30 units at 25 as 10 full, 10 at one step, 10 at two steps", [this]()
		{
			TestEq(*this, TEXT("25 base, 30 units"), MarketPrice::GetBatchValue(25, 0, 30), 720);
		});

		It("gives the same gold however the batch is split", [this]()
		{
			const auto Whole = MarketPrice::GetBatchValue(25, 0, 10) + MarketPrice::GetBatchValue(25, 10, 20);
			TestEq(*this, TEXT("Split sale"), Whole, 720);
		});

		It("counts a negative recently sold as 0", [this]()
		{
			TestEq(*this, TEXT("Negative memory"), MarketPrice::GetBatchValue(25, -5, 3), 75);
		});

		It("holds at the floor once the discount bottoms out", [this]()
		{
			TestEq(*this, TEXT("Memory at the floor"), MarketPrice::GetBatchValue(25, 95, 10), 135);
		});

		It("is 0 for no units or no base price", [this]()
		{
			TestEq(*this, TEXT("No units"), MarketPrice::GetBatchValue(25, 0, 0), 0);
			TestEq(*this, TEXT("No base"), MarketPrice::GetBatchValue(0, 0, 10), 0);
		});

		It("clamps the sum to the wallet cap", [this]()
		{
			TestEq(*this, TEXT("Huge batch"), MarketPrice::GetBatchValue(10000, 0, 200000), 999999999);
		});
	});

	Describe("ShopPrice::Get", [this]()
	{
		It("takes the sale off first, then the hearts", [this]()
		{
			TestEq(*this, TEXT("Sale day with hearts"), ShopPrice::Get(10, 7, 5), 7);
			TestEq(*this, TEXT("Sale day, no hearts"), ShopPrice::Get(10, 7, 0), 8);
			TestEq(*this, TEXT("Plain day with hearts"), ShopPrice::Get(10, 6, 5), 9);
		});

		It("stacks both discounts on a larger price", [this]()
		{
			TestEq(*this, TEXT("100 at full hearts"), ShopPrice::Get(100, 14, 10), 64);
			TestEq(*this, TEXT("15 with a few hearts"), ShopPrice::Get(15, 7, 3), 11);
		});

		It("never gives away a positive base price, and 0 stays 0", [this]()
		{
			TestEq(*this, TEXT("Base 1"), ShopPrice::Get(1, 7, 10), 1);
			TestEq(*this, TEXT("Base 0"), ShopPrice::Get(0, 7, 5), 0);
		});
	});
}

#endif
