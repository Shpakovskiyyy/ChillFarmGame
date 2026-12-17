// How many hits break an ore.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "OreHits.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FOreHitsSpec, "ChillFarmGame.Resources.OreHits", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FOreHitsSpec)

void FOreHitsSpec::Define()
{
	Describe("Hits", [this]()
	{
		It("grows with size at tier 1", [this]()
		{
			TestEq(*this, TEXT("(1, 1)"), OreHits::Hits(1, 1), 3);
			TestEq(*this, TEXT("(2, 1)"), OreHits::Hits(2, 1), 6);
			TestEq(*this, TEXT("(3, 1)"), OreHits::Hits(3, 1), 9);
		});

		It("shrinks as the pick tier rises, never below 1", [this]()
		{
			TestEq(*this, TEXT("(1, 3)"), OreHits::Hits(1, 3), 1);
			TestEq(*this, TEXT("(2, 2)"), OreHits::Hits(2, 2), 4);
			TestEq(*this, TEXT("(3, 3)"), OreHits::Hits(3, 3), 5);
		});

		It("clamps size and tier into the 1..3 range", [this]()
		{
			TestEq(*this, TEXT("(0, 0)"), OreHits::Hits(0, 0), 3);
			TestEq(*this, TEXT("(9, 9)"), OreHits::Hits(9, 9), 5);
			TestEq(*this, TEXT("(-5, 2)"), OreHits::Hits(-5, 2), 1);
			TestEq(*this, TEXT("(2, -5)"), OreHits::Hits(2, -5), 6);
		});
	});
}

#endif
