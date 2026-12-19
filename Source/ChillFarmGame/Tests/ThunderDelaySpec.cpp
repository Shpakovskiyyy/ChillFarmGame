// How long thunder takes to reach the player after a strike.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ThunderDelay.h"

using namespace TileTestUtils;

namespace ThunderDelaySpecPrivate
{
	// Float results are compared with this tolerance instead of exact equality.
	constexpr float ThunderDelayTolerance = 0.001f;

	bool ThunderDelayTestEqFloat(FAutomationTestBase& Test, const TCHAR* What, float InActual, float InExpected)
	{
		if (FMath::Abs(InActual - InExpected) <= ThunderDelayTolerance) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), What, InExpected, InActual));
		return false;
	}
}

using namespace ThunderDelaySpecPrivate;

BEGIN_DEFINE_SPEC(FThunderDelaySpec, "ChillFarmGame.Sky.ThunderDelay", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FThunderDelaySpec)

void FThunderDelaySpec::Define()
{
	Describe("Seconds", [this]()
	{
		It("is the distance over the speed of sound", [this]()
		{
			ThunderDelayTestEqFloat(*this, TEXT("0 metres"), ThunderDelay::Seconds(0.f), 0.f);
			ThunderDelayTestEqFloat(*this, TEXT("343 metres"), ThunderDelay::Seconds(343.f), 1.f);
			ThunderDelayTestEqFloat(*this, TEXT("686 metres"), ThunderDelay::Seconds(686.f), 2.f);
		});

		It("counts negative metres as 0", [this]()
		{
			ThunderDelayTestEqFloat(*this, TEXT("-10 metres"), ThunderDelay::Seconds(-10.f), 0.f);
		});
	});

	Describe("IsClose", [this]()
	{
		It("is true under 1000 metres and false at 1000", [this]()
		{
			TestEq(*this, TEXT("999 metres"), ThunderDelay::IsClose(999.f), true);
			TestEq(*this, TEXT("1000 metres"), ThunderDelay::IsClose(1000.f), false);
		});
	});
}

#endif
