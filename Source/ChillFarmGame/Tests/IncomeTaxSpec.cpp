// What income tax takes from a sum of money.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "IncomeTax.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FIncomeTaxSpec, "ChillFarmGame.Farming.IncomeTax", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FIncomeTaxSpec)

void FIncomeTaxSpec::Define()
{
	Describe("TaxFor", [this]()
	{
		It("pays nothing up to the free slice", [this]()
		{
			TestEq(*this, TEXT("0"), IncomeTax::TaxFor(0), 0);
			TestEq(*this, TEXT("exactly the free slice"), IncomeTax::TaxFor(1000), 0);
			TestEq(*this, TEXT("a little past the free slice"), IncomeTax::TaxFor(1015), 1);
		});

		It("taxes each slice at its own rate", [this]()
		{
			TestEq(*this, TEXT("3000"), IncomeTax::TaxFor(3000), 200);
			TestEq(*this, TEXT("exactly the high slice"), IncomeTax::TaxFor(5000), 400);
			TestEq(*this, TEXT("7000"), IncomeTax::TaxFor(7000), 800);
			TestEq(*this, TEXT("12345"), IncomeTax::TaxFor(12345), 1869);
		});

		It("rounds each slice down on its own", [this]()
		{
			// 15 free of the free slice: 15 * 10 = 150, rounds down to 1.
			TestEq(*this, TEXT("1015"), IncomeTax::TaxFor(1015), 1);
			// 5 above the high slice: 5 * 20 = 100, but the free part is already paid in full.
			TestEq(*this, TEXT("5005"), IncomeTax::TaxFor(5005), 401);
		});

		It("pays nothing on negative income", [this]()
		{
			TestEq(*this, TEXT("-50"), IncomeTax::TaxFor(-50), 0);
			TestEq(*this, TEXT("very negative"), IncomeTax::TaxFor(-1000000), 0);
		});
	});
}

#endif
