// How many backpack slots the farmer has and what the next upgrade costs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BackpackUpgrade.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBackpackUpgradeSpec, "ChillFarmGame.Farmer.BackpackUpgrade", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBackpackUpgradeSpec)

void FBackpackUpgradeSpec::Define()
{
	Describe("Slots", [this]()
	{
		It("adds 6 slots per level, clamped to 0..4", [this]()
		{
			TestEq(*this, TEXT("Level 0"), BackpackUpgrade::Slots(0), 12);
			TestEq(*this, TEXT("Level 2"), BackpackUpgrade::Slots(2), 24);
			TestEq(*this, TEXT("Level 4"), BackpackUpgrade::Slots(4), 36);
			TestEq(*this, TEXT("Level 9 clamps to 4"), BackpackUpgrade::Slots(9), 36);
			TestEq(*this, TEXT("Level -1 clamps to 0"), BackpackUpgrade::Slots(-1), 12);
		});
	});

	Describe("Cost", [this]()
	{
		It("is 500 * (level+1)^2, and 0 at the maximum level", [this]()
		{
			TestEq(*this, TEXT("From level 0"), BackpackUpgrade::Cost(0), 500);
			TestEq(*this, TEXT("From level 1"), BackpackUpgrade::Cost(1), 2000);
			TestEq(*this, TEXT("From level 2"), BackpackUpgrade::Cost(2), 4500);
			TestEq(*this, TEXT("From level 3"), BackpackUpgrade::Cost(3), 8000);
			TestEq(*this, TEXT("Max level has no upgrade"), BackpackUpgrade::Cost(4), 0);
		});

		It("clamps nonsense levels like the slot count does", [this]()
		{
			TestEq(*this, TEXT("Level 9 clamps to 4"), BackpackUpgrade::Cost(9), 0);
			TestEq(*this, TEXT("Level -1 clamps to 0"), BackpackUpgrade::Cost(-1), 500);
		});
	});
}

#endif
