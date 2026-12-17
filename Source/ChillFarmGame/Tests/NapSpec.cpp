// How much of a nap becomes stamina.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Nap.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FNapSpec, "ChillFarmGame.Farmer.Nap", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FNapSpec)

void FNapSpec::Define()
{
	Describe("Restore", [this]()
	{
		It("gives 1 stamina per full 3 minutes", [this]()
		{
			TestEq(*this, TEXT("30 minutes"), Nap::Restore(50, 30), 60);
			TestEq(*this, TEXT("90 minutes"), Nap::Restore(50, 90), 80);
		});

		It("stops at 30 stamina gained per nap", [this]()
		{
			TestEq(*this, TEXT("300 minutes caps the gain"), Nap::Restore(50, 300), 80);
		});

		It("never goes above a full day's stamina", [this]()
		{
			TestEq(*this, TEXT("90 starting"), Nap::Restore(90, 90), 100);
		});

		It("gives nothing for less than 3 minutes or negative minutes", [this]()
		{
			TestEq(*this, TEXT("2 minutes"), Nap::Restore(50, 2), 50);
			TestEq(*this, TEXT("negative minutes"), Nap::Restore(50, -10), 50);
			TestEq(*this, TEXT("no minutes"), Nap::Restore(50, 0), 50);
		});
	});
}

#endif
