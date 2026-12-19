// How a crab pot behaves per day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CrabPot.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCrabPotSpec, "ChillFarmGame.Resources.CrabPot", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCrabPotSpec)

void FCrabPotSpec::Define()
{
	Describe("Crabs", [this]()
	{
		It("catches 1 crab per day while bait lasts", [this]()
		{
			TestEq(*this, TEXT("3 days, 10 bait"), CrabPot::Crabs(3, 10), 3);
		});

		It("fills the pot and no more", [this]()
		{
			TestEq(*this, TEXT("10 days, 10 bait"), CrabPot::Crabs(10, 10), 5);
			TestEq(*this, TEXT("10 days, 5 bait"), CrabPot::Crabs(10, 5), 5);
		});

		It("catches no more crabs than it has bait for", [this]()
		{
			TestEq(*this, TEXT("10 days, 2 bait"), CrabPot::Crabs(10, 2), 2);
		});

		It("catches nothing with no days or no bait", [this]()
		{
			TestEq(*this, TEXT("0 days"), CrabPot::Crabs(0, 5), 0);
			TestEq(*this, TEXT("5 bait, negative days"), CrabPot::Crabs(-1, 5), 0);
			TestEq(*this, TEXT("negative bait"), CrabPot::Crabs(3, -1), 0);
			TestEq(*this, TEXT("no bait"), CrabPot::Crabs(3, 0), 0);
		});
	});

	Describe("BaitLeft", [this]()
	{
		It("uses 1 bait per day", [this]()
		{
			TestEq(*this, TEXT("3 days, 10 bait"), CrabPot::BaitLeft(3, 10), 7);
		});

		It("never goes below 0", [this]()
		{
			TestEq(*this, TEXT("10 days, 2 bait"), CrabPot::BaitLeft(10, 2), 0);
			TestEq(*this, TEXT("0 days"), CrabPot::BaitLeft(0, 5), 5);
			TestEq(*this, TEXT("negative days"), CrabPot::BaitLeft(-1, 5), 5);
			TestEq(*this, TEXT("negative bait"), CrabPot::BaitLeft(3, -1), 0);
		});
	});
}

#endif
