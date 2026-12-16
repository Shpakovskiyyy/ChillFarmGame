// How many hits a resource takes before it breaks.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ChopHits.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FChopHitsSpec, "ChillFarmGame.Resources.ChopHits", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FChopHitsSpec)

void FChopHitsSpec::Define()
{
	Describe("Get", [this]()
	{
		It("divides toughness by the power, rounded up", [this]()
		{
			TestEq(*this, TEXT("(10, 0)"), ChopHits::Get(10, 0), 10);
			TestEq(*this, TEXT("(10, 1)"), ChopHits::Get(10, 1), 5);
			TestEq(*this, TEXT("(10, 2)"), ChopHits::Get(10, 2), 4);
			TestEq(*this, TEXT("(10, 3)"), ChopHits::Get(10, 3), 3);
		});

		It("never needs fewer than 1 hit for a positive toughness", [this]()
		{
			TestEq(*this, TEXT("(1, 3)"), ChopHits::Get(1, 3), 1);
		});

		It("ignores toughness that is 0 or less", [this]()
		{
			TestEq(*this, TEXT("(0, 0)"), ChopHits::Get(0, 0), 0);
			TestEq(*this, TEXT("(-5, 1)"), ChopHits::Get(-5, 1), 0);
		});

		It("counts a negative tool level as 0", [this]()
		{
			TestEq(*this, TEXT("(10, -2)"), ChopHits::Get(10, -2), 10);
			TestEq(*this, TEXT("(0, -2)"), ChopHits::Get(0, -2), 0);
		});
	});
}

#endif
