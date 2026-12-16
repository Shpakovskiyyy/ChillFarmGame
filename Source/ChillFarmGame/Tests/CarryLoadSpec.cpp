// How much a carried load slows the farmer down.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CarryLoad.h"

using namespace TileTestUtils;

namespace CarryLoadSpecPrivate
{
	// Floats are compared within this tolerance.
	constexpr float SpeedTolerance = 0.001f;

	bool NearlyEqual(float InActual, float InExpected)
	{
		return FMath::Abs(InActual - InExpected) <= SpeedTolerance;
	}
}

using namespace CarryLoadSpecPrivate;

BEGIN_DEFINE_SPEC(FCarryLoadSpec, "ChillFarmGame.Farmer.CarryLoad", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCarryLoadSpec)

void FCarryLoadSpec::Define()
{
	Describe("SpeedFor", [this]()
	{
		It("gives full speed up to half the capacity", [this]()
		{
			TestTrue(TEXT("(0, 100)"), NearlyEqual(CarryLoad::SpeedFor(0.f, 100.f), 1.f));
			TestTrue(TEXT("(50, 100)"), NearlyEqual(CarryLoad::SpeedFor(50.f, 100.f), 1.f));
		});

		It("falls in a straight line from half to full", [this]()
		{
			TestTrue(TEXT("(75, 100)"), NearlyEqual(CarryLoad::SpeedFor(75.f, 100.f), 0.85f));
			TestTrue(TEXT("(100, 100)"), NearlyEqual(CarryLoad::SpeedFor(100.f, 100.f), 0.7f));
		});

		It("drops to the over-capacity speed past the capacity", [this]()
		{
			TestTrue(TEXT("(100.1, 100)"), NearlyEqual(CarryLoad::SpeedFor(100.1f, 100.f), 0.5f));
		});

		It("gives full speed when the capacity is 0 or less", [this]()
		{
			TestTrue(TEXT("(30, 0)"), NearlyEqual(CarryLoad::SpeedFor(30.f, 0.f), 1.f));
		});

		It("counts a negative load as 0", [this]()
		{
			TestTrue(TEXT("(-5, 100)"), NearlyEqual(CarryLoad::SpeedFor(-5.f, 100.f), 1.f));
		});
	});
}

#endif
