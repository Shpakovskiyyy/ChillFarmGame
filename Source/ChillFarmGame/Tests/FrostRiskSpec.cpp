// The chance of a night frost.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FrostRisk.h"

using namespace TileTestUtils;

namespace FrostRiskSpecPrivate
{
	constexpr float FrostRiskTolerance = 0.001f;

	bool FrostRiskTestNear(FAutomationTestBase& Test, const TCHAR* What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, FrostRiskTolerance)) return true;
		Test.AddError(FString::Printf(TEXT("%s: expected %.3f, got %.3f"), What, InExpected, InActual));
		return false;
	}
}

using namespace FrostRiskSpecPrivate;

BEGIN_DEFINE_SPEC(FFrostRiskSpec, "ChillFarmGame.Sky.FrostRisk", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFrostRiskSpec)

void FFrostRiskSpec::Define()
{
	Describe("Chance", [this]()
	{
		It("is 0 at 4 degrees in a clear sky", [this]()
		{
			FrostRiskTestNear(*this, TEXT("4 degrees, clear"), FrostRisk::Chance(4.f, true), 0.f);
			FrostRiskTestNear(*this, TEXT("10 degrees, clear"), FrostRisk::Chance(10.f, true), 0.f);
			FrostRiskTestNear(*this, TEXT("10 degrees, cloudy"), FrostRisk::Chance(10.f, false), 0.f);
		});

		It("is 1 at -2 degrees in a clear sky", [this]()
		{
			FrostRiskTestNear(*this, TEXT("-2 degrees, clear"), FrostRisk::Chance(-2.f, true), 1.f);
			FrostRiskTestNear(*this, TEXT("-5 degrees, clear"), FrostRisk::Chance(-5.f, true), 1.f);
		});

		It("falls linearly between the two temperatures", [this]()
		{
			FrostRiskTestNear(*this, TEXT("1 degree, clear"), FrostRisk::Chance(1.f, true), 0.5f);
		});

		It("is halved by a cloudy sky", [this]()
		{
			FrostRiskTestNear(*this, TEXT("1 degree, cloudy"), FrostRisk::Chance(1.f, false), 0.25f);
			FrostRiskTestNear(*this, TEXT("-5 degrees, cloudy"), FrostRisk::Chance(-5.f, false), 0.5f);
		});

		It("never leaves the 0..1 range", [this]()
		{
			for (const float Temperature : { -50.f, -5.f, -2.f, -1.f, 0.f, 1.f, 2.f, 4.f, 40.f })
			{
				for (const bool bClearSky : { true, false })
				{
					const float Value = FrostRisk::Chance(Temperature, bClearSky);
					TestTrue(FString::Printf(TEXT("%.0f degrees, clear: %d"), Temperature, bClearSky),
						Value >= 0.f && Value <= 1.f);
				}
			}
		});
	});
}

#endif
