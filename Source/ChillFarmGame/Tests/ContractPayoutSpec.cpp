// What a finished contract pays.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ContractPayout.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FContractPayoutSpec, "ChillFarmGame.Farming.ContractPayout", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FContractPayoutSpec)

void FContractPayoutSpec::Define()
{
	Describe("Payout", [this]()
	{
		It("pays the whole reward when delivered at least ordered", [this]()
		{
			TestEq(*this, TEXT("Exactly ordered"), ContractPayout::Payout(200, 10, 10), 200);
			TestEq(*this, TEXT("More than ordered"), ContractPayout::Payout(200, 10, 12), 200);
		});

		It("pays the share, halved, when less is delivered", [this]()
		{
			TestEq(*this, TEXT("Half the share"), ContractPayout::Payout(200, 10, 5), 50);
			TestEq(*this, TEXT("Uneven share"), ContractPayout::Payout(200, 3, 2), 66);
		});

		It("pays nothing when nothing is delivered", [this]()
		{
			TestEq(*this, TEXT("None delivered"), ContractPayout::Payout(200, 10, 0), 0);
		});

		It("pays nothing when nothing was ordered", [this]()
		{
			TestEq(*this, TEXT("Ordered zero"), ContractPayout::Payout(200, 0, 5), 0);
		});

		It("counts a negative delivery as none", [this]()
		{
			TestEq(*this, TEXT("Negative delivered"), ContractPayout::Payout(200, 10, -1), 0);
		});
	});
}

#endif
