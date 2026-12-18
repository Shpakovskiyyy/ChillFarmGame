// How much cider one press run makes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CiderPress.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCiderPressSpec, "ChillFarmGame.Farming.CiderPress", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCiderPressSpec)

void FCiderPressSpec::Define()
{
	Describe("Bottles", [this]()
	{
		It("makes one bottle per 5 apples, capped at 8", [this]()
		{
			TestEq(*this, TEXT("4 apples"), CiderPress::Bottles(4), 0);
			TestEq(*this, TEXT("5 apples"), CiderPress::Bottles(5), 1);
			TestEq(*this, TEXT("23 apples"), CiderPress::Bottles(23), 4);
			TestEq(*this, TEXT("40 apples"), CiderPress::Bottles(40), 8);
			TestEq(*this, TEXT("100 apples"), CiderPress::Bottles(100), 8);
		});

		It("counts negative apples as none", [this]()
		{
			TestEq(*this, TEXT("-3 apples"), CiderPress::Bottles(-3), 0);
			TestEq(*this, TEXT("0 apples"), CiderPress::Bottles(0), 0);
		});
	});

	Describe("ApplesLeft", [this]()
	{
		It("returns the apples the press did not use", [this]()
		{
			TestEq(*this, TEXT("23 apples"), CiderPress::ApplesLeft(23), 3);
			TestEq(*this, TEXT("100 apples"), CiderPress::ApplesLeft(100), 60);
			TestEq(*this, TEXT("-3 apples"), CiderPress::ApplesLeft(-3), 0);
		});

		It("leaves nothing behind at the cap", [this]()
		{
			TestEq(*this, TEXT("exactly 40 apples"), CiderPress::ApplesLeft(40), 0);
			TestEq(*this, TEXT("0 apples"), CiderPress::ApplesLeft(0), 0);
		});
	});
}

#endif
