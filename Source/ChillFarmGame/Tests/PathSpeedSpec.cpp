// Walking speed on paths.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PathSpeed.h"

using namespace TileTestUtils;

namespace PathSpeedSpecPrivate
{
	constexpr float SpeedTolerance = 0.001f;

	// Float equality within SpeedTolerance, printable on failure.
	bool TestSpeedEq(FAutomationTestBase& Test, const FString& What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, SpeedTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, InExpected, InActual));
		return false;
	}
}

using namespace PathSpeedSpecPrivate;

BEGIN_DEFINE_SPEC(FPathSpeedSpec, "ChillFarmGame.Farmer.PathSpeed", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPathSpeedSpec)

void FPathSpeedSpec::Define()
{
	Describe("Multiplier", [this]()
	{
		It("starts at 1.0", [this]()
		{
			TestSpeedEq(*this, TEXT("off a path, no boots"), PathSpeed::Multiplier(false, false), 1.0f);
		});

		It("adds 0.25 on a path", [this]()
		{
			TestSpeedEq(*this, TEXT("on a path, no boots"), PathSpeed::Multiplier(true, false), 1.25f);
		});

		It("adds 0.15 with boots", [this]()
		{
			TestSpeedEq(*this, TEXT("off a path, boots"), PathSpeed::Multiplier(false, true), 1.15f);
		});

		It("adds both on a path with boots", [this]()
		{
			TestSpeedEq(*this, TEXT("on a path, boots"), PathSpeed::Multiplier(true, true), 1.4f);
		});
	});
}

#endif
