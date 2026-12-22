// How much smoke a chimney gives off.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "ChimneySmoke.h"

using namespace TileTestUtils;

namespace ChimneySmokeSpecPrivate
{
	// Floats from the rule must land on the expected value within this tolerance.
	constexpr float ChimneySmokeTolerance = 0.001f;

	bool ChimneySmokeNear(float Actual, float Expected)
	{
		return FMath::Abs(Actual - Expected) <= ChimneySmokeTolerance;
	}
}

BEGIN_DEFINE_SPEC(FChimneySmokeSpec, "ChillFarmGame.Sky.ChimneySmoke", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FChimneySmokeSpec)

void FChimneySmokeSpec::Define()
{
	using namespace ChimneySmokeSpecPrivate;

	Describe("Amount", [this]()
	{
		It("is 0 when nobody is home", [this]()
		{
			TestTrue(TEXT("0 degrees, nobody home"), ChimneySmokeNear(ChimneySmoke::Amount(0.f, false), 0.f));
			TestTrue(TEXT("cold and nobody home is still 0"), ChimneySmokeNear(ChimneySmoke::Amount(-10.f, false), 0.f));
		});

		It("is the thin warm amount at 15 degrees or warmer", [this]()
		{
			TestTrue(TEXT("15 degrees"), ChimneySmokeNear(ChimneySmoke::Amount(15.f, true), 0.2f));
			TestTrue(TEXT("20 degrees"), ChimneySmokeNear(ChimneySmoke::Amount(20.f, true), 0.2f));
		});

		It("smokes fully at 0 degrees or colder", [this]()
		{
			TestTrue(TEXT("0 degrees"), ChimneySmokeNear(ChimneySmoke::Amount(0.f, true), 1.f));
			TestTrue(TEXT("-10 degrees"), ChimneySmokeNear(ChimneySmoke::Amount(-10.f, true), 1.f));
		});

		It("blends evenly between cold and warm", [this]()
		{
			TestTrue(TEXT("7.5 degrees is the midpoint"), ChimneySmokeNear(ChimneySmoke::Amount(7.5f, true), 0.6f));
			TestTrue(TEXT("5 degrees leans cold"), ChimneySmokeNear(ChimneySmoke::Amount(5.f, true), 1.f - 0.8f * 5.f / 15.f));
			TestTrue(TEXT("10 degrees leans warm"), ChimneySmokeNear(ChimneySmoke::Amount(10.f, true), 1.f - 0.8f * 10.f / 15.f));
		});
	});
}

#endif
