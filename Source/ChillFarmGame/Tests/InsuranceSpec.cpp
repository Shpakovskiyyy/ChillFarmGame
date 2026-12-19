// What a storm insurance policy pays for a loss.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Insurance.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FInsuranceSpec, "ChillFarmGame.Farming.Insurance", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FInsuranceSpec)

void FInsuranceSpec::Define()
{
	Describe("Payout", [this]()
	{
		It("pays 80 percent of an insured loss", [this]()
		{
			TestEq(*this, TEXT("1000 insured"), Insurance::Payout(1000, true), 800);
		});

		It("pays at most the cap", [this]()
		{
			TestEq(*this, TEXT("3000 insured"), Insurance::Payout(3000, true), 2000);
		});

		It("pays nothing when uninsured", [this]()
		{
			TestEq(*this, TEXT("1000 uninsured"), Insurance::Payout(1000, false), 0);
		});

		It("pays nothing for a loss of 0 or less", [this]()
		{
			TestEq(*this, TEXT("negative loss"), Insurance::Payout(-5, true), 0);
			TestEq(*this, TEXT("zero loss"), Insurance::Payout(0, true), 0);
		});

		It("rounds down, so a tiny loss pays nothing", [this]()
		{
			TestEq(*this, TEXT("1 insured"), Insurance::Payout(1, true), 0);
		});
	});
}

#endif
