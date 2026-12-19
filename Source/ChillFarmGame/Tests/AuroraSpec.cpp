// Aurora strength: a pure rule of season, hour and sky.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Aurora.h"

using namespace TileTestUtils;

namespace AuroraSpecPrivate
{
	// Floats are compared with a tolerance, not by ==.
	constexpr float AuroraSpecTolerance = 0.001f;

	void CheckAuroraStrength(FAutomationTestBase& Test, const TCHAR* What, float InActual, float InExpected)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: expected %.3f, got %.3f"), What, InExpected, InActual),
			FMath::IsNearlyEqual(InActual, InExpected, AuroraSpecTolerance));
	}
}

using namespace AuroraSpecPrivate;

BEGIN_DEFINE_SPEC(FAuroraSpec, "ChillFarmGame.Sky.Aurora", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FAuroraSpec)

void FAuroraSpec::Define()
{
	Describe("Strength", [this]()
	{
		It("is 1 from 22:00 up to and including 2:00 in a winter clear night", [this]()
		{
			CheckAuroraStrength(*this, TEXT("(3, 23, clear)"), Aurora::Strength(3, 23.f, true), 1.f);
			CheckAuroraStrength(*this, TEXT("(3, 1, clear)"), Aurora::Strength(3, 1.f, true), 1.f);
			CheckAuroraStrength(*this, TEXT("(3, 2, clear)"), Aurora::Strength(3, 2.f, true), 1.f);
		});

		It("is 0.5 from 20:00 to before 22:00 in a winter clear night", [this]()
		{
			CheckAuroraStrength(*this, TEXT("(3, 21, clear)"), Aurora::Strength(3, 21.f, true), 0.5f);
			CheckAuroraStrength(*this, TEXT("(3, 20, clear)"), Aurora::Strength(3, 20.f, true), 0.5f);
		});

		It("is 0 outside the night hours", [this]()
		{
			CheckAuroraStrength(*this, TEXT("(3, 12, clear)"), Aurora::Strength(3, 12.f, true), 0.f);
		});

		It("needs a clear sky", [this]()
		{
			CheckAuroraStrength(*this, TEXT("(3, 23, cloudy)"), Aurora::Strength(3, 23.f, false), 0.f);
			CheckAuroraStrength(*this, TEXT("(3, 21, cloudy)"), Aurora::Strength(3, 21.f, false), 0.f);
		});

		It("needs the winter season", [this]()
		{
			CheckAuroraStrength(*this, TEXT("(1, 23, clear)"), Aurora::Strength(1, 23.f, true), 0.f);
		});
	});
}

#endif
