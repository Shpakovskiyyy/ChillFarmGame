// How many loaves a bread oven batch bakes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "BreadOven.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBreadOvenSpec, "ChillFarmGame.Farming.BreadOven", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBreadOvenSpec)

void FBreadOvenSpec::Define()
{
	Describe("Loaves", [this]()
	{
		It("is limited by the smaller share of flour and wood", [this]()
		{
			TestEq(*this, TEXT("(4, 5)"), BreadOven::Loaves(4, 5), 2);
			TestEq(*this, TEXT("(10, 3)"), BreadOven::Loaves(10, 3), 3);
		});

		It("never passes the batch cap", [this]()
		{
			TestEq(*this, TEXT("(20, 20)"), BreadOven::Loaves(20, 20), BreadOven::MaxLoaves);
		});

		It("is 0 when an ingredient is short", [this]()
		{
			TestEq(*this, TEXT("(1, 9) one flour"), BreadOven::Loaves(1, 9), 0);
			TestEq(*this, TEXT("(12, 0) no wood"), BreadOven::Loaves(12, 0), 0);
			TestEq(*this, TEXT("(0, 5) no flour"), BreadOven::Loaves(0, 5), 0);
		});

		It("counts negative amounts as 0", [this]()
		{
			TestEq(*this, TEXT("(-2, 5)"), BreadOven::Loaves(-2, 5), 0);
			TestEq(*this, TEXT("(6, -1)"), BreadOven::Loaves(6, -1), 0);
			TestEq(*this, TEXT("(-2, -5)"), BreadOven::Loaves(-2, -5), 0);
		});
	});
}

#endif
