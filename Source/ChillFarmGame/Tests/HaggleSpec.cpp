// What a buyer pays after haggling.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Haggle.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FHaggleSpec, "ChillFarmGame.Farming.Haggle", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHaggleSpec)

void FHaggleSpec::Define()
{
	Describe("Price", [this]()
	{
		It("takes the asking price when charm does not buy a discount", [this]()
		{
			TestEq(*this, TEXT("No charm"), Haggle::Price(100, 0), 100);
			TestEq(*this, TEXT("Negative charm"), Haggle::Price(100, -3), 100);
		});

		It("gives charm up to the clamp a discount", [this]()
		{
			TestEq(*this, TEXT("5 charm"), Haggle::Price(100, 5), 90);
			TestEq(*this, TEXT("10 charm fills the clamp"), Haggle::Price(100, 10), 80);
			TestEq(*this, TEXT("Past the clamp"), Haggle::Price(100, 50), 80);
		});

		It("rounds the discount toward zero on a small asking price", [this]()
		{
			TestEq(*this, TEXT("99 at 10 percent"), Haggle::Price(99, 5), 90);
		});

		It("counts a negative asking as 0", [this]()
		{
			TestEq(*this, TEXT("Negative asking"), Haggle::Price(-10, 5), 0);
			TestEq(*this, TEXT("Negative asking, no charm"), Haggle::Price(-10, 0), 0);
		});
	});
}

#endif
