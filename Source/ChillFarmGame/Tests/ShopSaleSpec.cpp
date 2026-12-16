// Which days carry a shop sale and what a sale day does to a price.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopSale.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FShopSaleSpec, "ChillFarmGame.Farming.ShopSale", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopSaleSpec)

void FShopSaleSpec::Define()
{
	Describe("DiscountPercent", [this]()
	{
		It("is 20 on every 7th day", [this]()
		{
			TestEq(*this, TEXT("Day 7"), ShopSale::DiscountPercent(7), 20);
			TestEq(*this, TEXT("Day 14"), ShopSale::DiscountPercent(14), 20);
			TestEq(*this, TEXT("Day 84"), ShopSale::DiscountPercent(84), 20);
		});

		It("is 0 on other and invalid days", [this]()
		{
			TestEq(*this, TEXT("Day 6"), ShopSale::DiscountPercent(6), 0);
			TestEq(*this, TEXT("Day 0"), ShopSale::DiscountPercent(0), 0);
			TestEq(*this, TEXT("Day -7"), ShopSale::DiscountPercent(-7), 0);
		});
	});

	Describe("Apply", [this]()
	{
		It("takes the sale off a sale day, rounding down but never below 1", [this]()
		{
			TestEq(*this, TEXT("100 on day 7"), ShopSale::Apply(100, 7), 80);
			TestEq(*this, TEXT("55 on day 14"), ShopSale::Apply(55, 14), 44);
			TestEq(*this, TEXT("1 on day 7"), ShopSale::Apply(1, 7), 1);
		});

		It("leaves a price alone on a normal day", [this]()
		{
			TestEq(*this, TEXT("100 on day 8"), ShopSale::Apply(100, 8), 100);
		});

		It("gives 0 for a price of 0 or less", [this]()
		{
			TestEq(*this, TEXT("0 on day 7"), ShopSale::Apply(0, 7), 0);
			TestEq(*this, TEXT("-5 on day 7"), ShopSale::Apply(-5, 7), 0);
		});
	});
}

#endif
