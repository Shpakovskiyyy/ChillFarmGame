// What the festival lottery pays for a number of matches.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Lottery.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FLotterySpec, "ChillFarmGame.Farming.Lottery", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLotterySpec)

void FLotterySpec::Define()
{
	Describe("Prize", [this]()
	{
		It("pays nothing below the winning count", [this]()
		{
			TestEq(*this, TEXT("-1 matches"), Lottery::Prize(-1), 0);
			TestEq(*this, TEXT("0 matches"), Lottery::Prize(0), 0);
			TestEq(*this, TEXT("1 match"), Lottery::Prize(1), 0);
		});

		It("pays the prize for the winning counts", [this]()
		{
			TestEq(*this, TEXT("2 matches"), Lottery::Prize(2), 20);
			TestEq(*this, TEXT("3 matches"), Lottery::Prize(3), 200);
			TestEq(*this, TEXT("4 matches"), Lottery::Prize(4), 2000);
		});

		It("pays nothing beyond the table", [this]()
		{
			TestEq(*this, TEXT("5 matches"), Lottery::Prize(5), 0);
			TestEq(*this, TEXT("9 matches"), Lottery::Prize(9), 0);
		});
	});
}

#endif
