// Climbing stamina cost.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Climb.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FClimbSpec, "ChillFarmGame.Farmer.Climb", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FClimbSpec)

void FClimbSpec::Define()
{
	Describe("Cost", [this]()
	{
		It("costs nothing for no change", [this]()
		{
			TestEq(*this, TEXT("0 -> 0"), Climb::Cost(0), 0);
		});

		It("costs 4 per level up", [this]()
		{
			TestEq(*this, TEXT("1 up"), Climb::Cost(1), 4);
			TestEq(*this, TEXT("3 up"), Climb::Cost(3), 12);
		});

		It("costs 1 per level down", [this]()
		{
			TestEq(*this, TEXT("1 down"), Climb::Cost(-1), 1);
			TestEq(*this, TEXT("3 down"), Climb::Cost(-3), 3);
		});

		It("keeps climbing on: the rate stays the same far from 0", [this]()
		{
			TestEq(*this, TEXT("10 up"), Climb::Cost(10), 40);
			TestEq(*this, TEXT("10 down"), Climb::Cost(-10), 10);
		});
	});
}

#endif
