// How charged a held tool is, from how long it has been held.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ToolCharge.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FToolChargeSpec, "ChillFarmGame.Farmer.ToolCharge", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FToolChargeSpec)

void FToolChargeSpec::Define()
{
	Describe("Level", [this]()
	{
		It("is 0 under 0.5 seconds", [this]()
		{
			TestEq(*this, TEXT("Negative"), ToolCharge::Level(-1.f), 0);
			TestEq(*this, TEXT("Zero"), ToolCharge::Level(0.f), 0);
			TestEq(*this, TEXT("Just under 0.5"), ToolCharge::Level(0.49f), 0);
		});

		It("is 1 from 0.5 seconds", [this]()
		{
			TestEq(*this, TEXT("0.5"), ToolCharge::Level(0.5f), 1);
			TestEq(*this, TEXT("Just under 1.2"), ToolCharge::Level(1.19f), 1);
		});

		It("is 2 from 1.2 seconds", [this]()
		{
			TestEq(*this, TEXT("1.2"), ToolCharge::Level(1.2f), 2);
			TestEq(*this, TEXT("Just under 2.0"), ToolCharge::Level(1.99f), 2);
		});

		It("is 3 from 2.0 seconds", [this]()
		{
			TestEq(*this, TEXT("2.0"), ToolCharge::Level(2.0f), 3);
			TestEq(*this, TEXT("Long hold"), ToolCharge::Level(10.f), 3);
		});
	});
}

#endif
