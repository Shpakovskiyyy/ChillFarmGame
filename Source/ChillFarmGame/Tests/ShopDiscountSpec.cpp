// What friendship is worth at the shop.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ShopDiscount.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FShopDiscountSpec, "ChillFarmGame.Farming.ShopDiscount", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FShopDiscountSpec)

void FShopDiscountSpec::Define()
{
	Describe("Price", [this]()
	{
		It("takes 2 percent off per heart, clamped to 10", [this]()
		{
			TestEq(*this, TEXT("100 at 0 hearts"), ShopDiscount::Price(100, 0), 100);
			TestEq(*this, TEXT("100 at 3 hearts"), ShopDiscount::Price(100, 3), 94);
			TestEq(*this, TEXT("100 at 10 hearts"), ShopDiscount::Price(100, 10), 80);
			TestEq(*this, TEXT("100 at 15 hearts"), ShopDiscount::Price(100, 15), 80);
			TestEq(*this, TEXT("100 at -2 hearts"), ShopDiscount::Price(100, -2), 100);
		});

		It("rounds down", [this]()
		{
			// 55 at 5 hearts is 55 * 90 / 100 = 49.5, floored to 49.
			TestEq(*this, TEXT("55 at 5 hearts"), ShopDiscount::Price(55, 5), 49);
		});

		It("never gives a positive base price away for free", [this]()
		{
			// 1 at 10 hearts is 80 / 100 = 0.8 floored to 0, lifted back to 1.
			TestEq(*this, TEXT("1 at 10 hearts"), ShopDiscount::Price(1, 10), 1);
		});

		It("gives 0 for a base of 0 or less", [this]()
		{
			TestEq(*this, TEXT("0 base"), ShopDiscount::Price(0, 5), 0);
			TestEq(*this, TEXT("Negative base"), ShopDiscount::Price(-50, 0), 0);
			TestEq(*this, TEXT("Negative base with hearts"), ShopDiscount::Price(-50, 10), 0);
		});
	});
}

#endif
